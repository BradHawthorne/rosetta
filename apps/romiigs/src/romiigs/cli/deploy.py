#!/usr/bin/env python3
"""
deploy.py - Deploy an Apple IIGS ROM image to per-chip flash images (Phase 2, step 2).

A "deploy" takes a finished, contiguous IIgs ROM image (FC/FD/FE/FF byte order)
and turns it into the artifacts you actually burn onto a modern socketable ROM
replacement (Garrett's Workshop GW28R8128 class, one 39SF010 = 0x20000 / 128KB
per physical chip):

  1. (256KB ROM 03/04 only, opt-in) recompute + insert the IIgs ROM self-test
     checksum word BEFORE splitting,
  2. split via slice_rom.split_to_chips(),
  3. self-assert each chip (length, $FF fill, valid reset vector on the $FF chip),
  4. write per-chip ``<stem>.chipN.bin`` + a small JSON manifest.

------------------------------------------------------------------------------
The IIGS ROM self-test checksum (algorithm, stated explicitly)
------------------------------------------------------------------------------
The Apple IIGS Power-On Self-Test runs ROM_CHECKSUM (Karl Grabe, Feb 1986; see
the disassembled DIAG.TESTS source under
``docs/rom/bank_ff/components/Diagnostics/``). It is a **16-bit additive
checksum of every little-endian 16-bit word across the whole image**, computed
with 65816 ``ADC`` (native LONGA-on), processed high address -> low per 64KB
bank in bank order $FC,$FD,$FE,$FF, with the carry flag threaded across bank
boundaries. The firmware compares the result against a fixed sentinel (the
documented value is ``$1234``) and a manufacturing pass adjusts a reserved
"checksum word" so the total lands on that sentinel.

We implement that algorithm faithfully in :func:`compute_self_test_checksum`
(carry threaded across banks, exactly as the silicon does) and *not* the
``iieromcsum.exe`` helper found in the gssquared build dir -- that tool is the
**//e** slot-ROM byte checksum (it sums $C100-$DFFF of a 0x2000 //e ROM), a
different algorithm for a different machine.

CAVEAT (load-bearing, why checksum insertion is OPT-IN and defaults OFF):
``resources/rom_definitions/rom03.json`` records ``"checksum_offset": "0x3FFFE"``,
but image offset 0x3FFFE is bank $FF ``$FFFE`` = the **IRQ/BRK emulation CPU
vector** (rom_constraints.BANK_FF_REGIONS marks it required), NOT free padding.
On the genuine Asimov ROM 03 / Tenspeed / ROM 04 dumps that word holds a live
vector ($C074 on ROM 03) and the naive/faithful whole-image sum does **not**
equal $1234 -- i.e. production silicon does not place its adjustment word at the
IRQ vector. So :func:`deploy_rom` does NOT touch the checksum unless explicitly
asked (``insert_checksum=True``), and even then writes to a configurable
``checksum_offset`` (defaulting to the rom03.json value) while loudly warning
when that offset overlaps a CPU vector. The always-on deploy gate is the
*structural* set of asserts; checksum patching is a guarded extra.
"""

import argparse
import json
import sys
from pathlib import Path

from .slice_rom import (
    BANK_SIZE,
    CHIP_SIZE,
    ROM_128K,
    ROM_256K,
    chip_bank_layout,
    split_to_chips,
)

# Documented IIGS ROM_CHECKSUM sentinel (DIAG.TESTS ROM_CHECKSUM: CMP #$1234).
DEFAULT_CHECKSUM_TARGET = 0x1234

# rom03.json records this; it is ALSO the bank $FF IRQ/BRK emulation vector
# ($FFFE). Insertion here is destructive to that vector -- guarded + warned.
DEFAULT_CHECKSUM_OFFSET = 0x3FFFE

# Reset vector ($FFFC) within the bank that carries it; valid IIgs reset
# vectors land in the firmware code area $FA00-$FFFF.
RESET_VECTOR_BANK_OFFSET = 0xFFFC


class DeployError(Exception):
    """A deploy self-assert failed; the image is not safe to burn as-is."""


# --- the IIGS ROM self-test checksum ----------------------------------------

def compute_self_test_checksum(rom_data) -> int:
    """Faithful IIgs ROM_CHECKSUM: 16-bit additive word sum, carry threaded.

    Mirrors the 65816 ``CAL_CHECKSUM``/``CAL_CHECKSUM2`` loop: for each 64KB
    bank (file order $FC,$FD,$FE,$FF) sum the little-endian 16-bit words from
    the top of the bank down to offset 0 with ``ADC``; the carry flag is cleared
    only once (before the first bank) and otherwise threads across the whole
    image, including across bank boundaries. Returns the final 16-bit
    accumulator (0..0xFFFF).

    Works for any whole number of 64KB banks (128KB and 256KB images); raises
    for a size that is not a multiple of 64KB.
    """
    data = bytes(rom_data)
    n = len(data)
    if n == 0 or n % BANK_SIZE != 0:
        raise ValueError(
            f"ROM size {n} (0x{n:X}) is not a whole number of {BANK_SIZE:#x}-byte banks")

    acc = 0
    carry = 0
    nbanks = n // BANK_SIZE
    for b in range(nbanks):
        base = b * BANK_SIZE
        # CAL_CHECKSUM (first bank only): A = 0, CLC. Subsequent banks keep the
        # running accumulator AND the live carry flag (CAL_CHECKSUM2).
        if b == 0:
            acc = 0
            carry = 0
        for off in range(BANK_SIZE - 2, -1, -2):
            word = data[base + off] | (data[base + off + 1] << 8)
            total = acc + word + carry
            acc = total & 0xFFFF
            carry = (total >> 16) & 1
    return acc


def _checksum_with_word(rom_data, offset: int, word: int) -> int:
    """Checksum of ``rom_data`` with the 2-byte slot at ``offset`` set to ``word``."""
    work = bytearray(rom_data)
    work[offset] = word & 0xFF
    work[offset + 1] = (word >> 8) & 0xFF
    return compute_self_test_checksum(work)


def solve_checksum_word(rom_data, offset: int, target: int = DEFAULT_CHECKSUM_TARGET) -> int:
    """Return the 16-bit LE word to store at ``offset`` so the whole-image
    self-test checksum equals ``target``.

    A first guess of ``(target - base)`` (with the slot zeroed) is exact for the
    plain mod-0x10000 word sum, but the *faithful* checksum threads carry across
    banks: when the slot word changes its own ADC carry-out -- which happens when
    the slot is not the final word processed -- the running sum shifts by an
    extra +/-1 that the linear guess misses. We therefore Newton-correct: apply
    the guess, measure the actual checksum, and nudge the word by the residual.
    Each correction moves the carry by at most 1, so this converges in a couple
    of iterations across the whole 0..0xFFFF range. Raises DeployError if it
    fails to converge (should never happen for an aligned in-range offset).
    """
    if offset % 2 != 0:
        raise ValueError(f"checksum offset 0x{offset:X} must be 2-byte aligned")
    if offset + 2 > len(rom_data):
        raise ValueError(f"checksum offset 0x{offset:X} out of range for {len(rom_data)}-byte image")

    base = _checksum_with_word(rom_data, offset, 0)
    word = (target - base) & 0xFFFF
    for _ in range(8):
        actual = _checksum_with_word(rom_data, offset, word)
        if actual == target:
            return word
        word = (word + (target - actual)) & 0xFFFF
    raise DeployError(
        f"could not solve checksum word at 0x{offset:X} for target 0x{target:04X}")


def insert_self_test_checksum(rom_data, offset: int = DEFAULT_CHECKSUM_OFFSET,
                              target: int = DEFAULT_CHECKSUM_TARGET) -> bytes:
    """Return a copy of ``rom_data`` with the checksum word at ``offset`` set so
    the self-test checksum equals ``target``. Post-condition (verified):
    ``compute_self_test_checksum(result) == target``.
    """
    word = solve_checksum_word(rom_data, offset, target)
    out = bytearray(rom_data)
    out[offset] = word & 0xFF
    out[offset + 1] = (word >> 8) & 0xFF
    result = bytes(out)
    actual = compute_self_test_checksum(result)
    if actual != target:
        # Self-test of the solver; should never fire after convergence.
        raise DeployError(
            f"checksum insertion failed: got 0x{actual:04X}, wanted 0x{target:04X}")
    return result


# --- structural deploy gate -------------------------------------------------

def _is_valid_reset_vector(vec: int) -> bool:
    """IIgs reset vectors point into the firmware code area $FA00-$FFFF.

    Mirrors RomFile._detect_bank_order's inner check so the deploy gate and the
    loader agree on what "valid" means.
    """
    return 0xFA00 <= vec <= 0xFFFF


def _reset_chip_index(rom_size: int, chip_order: str) -> int:
    """Which chip in the split carries the bank-$FF reset vector.

    128KB -> the single chip (bank $FF is the second half, but reset still lives
    in it). 256KB -> chip 2 (index 1): "native" puts $FF as the FIRST half (reset
    at 0x0FFFC), "canonical" puts $FF as the SECOND half (reset at 0x1FFFC).
    """
    if rom_size == ROM_128K:
        return 0
    return 1


def _reset_offset_in_chip(rom_size: int, chip_order: str) -> int:
    """Offset of the reset vector within its chip, per layout."""
    if rom_size == ROM_128K:
        # 128KB chip = FE then FF -> bank $FF at 0x10000, reset at 0x1FFFC.
        return 0x10000 + RESET_VECTOR_BANK_OFFSET
    if chip_order == "native":
        # chip2 = FF (first half) then FE -> reset at 0x0FFFC.
        return RESET_VECTOR_BANK_OFFSET
    # canonical: chip2 = FE then FF -> reset at 0x1FFFC.
    return 0x10000 + RESET_VECTOR_BANK_OFFSET


def assert_chip(chip: bytes, *, is_reset_chip: bool, reset_offset: int,
                empty_regions=None, label: str = "chip") -> None:
    """Self-assert a single per-chip image. Raises DeployError on any failure.

    * length == CHIP_SIZE (0x20000),
    * the reset-bearing chip has a valid reset vector at ``reset_offset``,
    * each (start, end) range in ``empty_regions`` is all 0xFF (erased flash).
    """
    if len(chip) != CHIP_SIZE:
        raise DeployError(
            f"{label}: length 0x{len(chip):X} != chip size 0x{CHIP_SIZE:X}")

    if is_reset_chip:
        if reset_offset + 2 > len(chip):
            raise DeployError(f"{label}: reset offset 0x{reset_offset:X} out of range")
        vec = chip[reset_offset] | (chip[reset_offset + 1] << 8)
        if not _is_valid_reset_vector(vec):
            raise DeployError(
                f"{label}: invalid reset vector ${vec:04X} at chip offset "
                f"0x{reset_offset:X} (expected $FA00-$FFFF)")

    for start, end in (empty_regions or []):
        if not all(b == 0xFF for b in chip[start:end]):
            raise DeployError(
                f"{label}: region 0x{start:X}-0x{end:X} expected all 0xFF "
                f"(erased flash) but found non-0xFF bytes")


# --- top-level deploy -------------------------------------------------------

def deploy_rom(rom_data, *, chip_order: str = "native", insert_checksum: bool = False,
               checksum_offset: int = DEFAULT_CHECKSUM_OFFSET,
               checksum_target: int = DEFAULT_CHECKSUM_TARGET,
               empty_regions=None):
    """Run the full deploy pipeline on an in-memory image.

    Returns ``(chips, manifest, warnings)`` where:
      * ``chips``    = list[bytes], one per physical chip (each 0x20000),
      * ``manifest`` = dict ready to ``json.dump`` (image + per-chip metadata),
      * ``warnings`` = list[str] (non-fatal advisories, e.g. checksum-overlaps-vector).

    Raises DeployError if any per-chip self-assert fails. Raises ValueError for a
    non-deployable image size.
    """
    data = bytes(rom_data)
    rom_size = len(data)
    warnings: list[str] = []

    if rom_size not in (ROM_128K, ROM_256K) and rom_size % CHIP_SIZE != 0:
        raise ValueError(
            f"ROM size {rom_size} (0x{rom_size:X}) is not deployable "
            f"(need 128KB, 256KB, or a multiple of {CHIP_SIZE:#x})")

    # (a) ROM 03/04 checksum: recompute + insert BEFORE splitting (opt-in).
    checksum_applied = None
    if insert_checksum:
        if rom_size != ROM_256K:
            warnings.append(
                f"insert_checksum requested but image is {rom_size // 1024}KB; "
                "the self-test checksum step targets 256KB ROM 03/04 -- applying anyway")
        # Overlap-with-CPU-vector guard: 0x3FFFE == bank $FF $FFFE (IRQ/BRK).
        bank_rel = checksum_offset & 0xFFFF
        if bank_rel in (0xFFFA, 0xFFFC, 0xFFFE):
            warnings.append(
                f"checksum_offset 0x{checksum_offset:X} overlaps a CPU vector "
                f"(bank-relative ${bank_rel:04X}); writing the checksum word here "
                "WILL overwrite that vector. Pass a reserved padding offset instead.")
        data = insert_self_test_checksum(data, checksum_offset, checksum_target)
        checksum_applied = {
            "offset": f"0x{checksum_offset:05X}",
            "target": f"0x{checksum_target:04X}",
            "word": f"0x{(data[checksum_offset] | (data[checksum_offset + 1] << 8)):04X}",
        }

    # (b) split.
    chips = split_to_chips(data, chip_order)
    layout = chip_bank_layout(rom_size, chip_order) or [["?"] for _ in chips]

    # (c) per-chip self-assert.
    reset_chip = _reset_chip_index(rom_size, chip_order)
    reset_off = _reset_offset_in_chip(rom_size, chip_order)
    for idx, chip in enumerate(chips):
        assert_chip(
            chip,
            is_reset_chip=(idx == reset_chip),
            reset_offset=reset_off,
            empty_regions=empty_regions,
            label=f"chip{idx + 1}",
        )

    # final whole-image checksum (informational; reflects any inserted word).
    try:
        final_csum = compute_self_test_checksum(data)
    except ValueError:
        final_csum = None

    manifest = {
        "image_size": rom_size,
        "chip_order": chip_order,
        "chip_size": CHIP_SIZE,
        "chip_count": len(chips),
        "self_test_checksum": (f"0x{final_csum:04X}" if final_csum is not None else None),
        "checksum_inserted": checksum_applied,
        "reset_chip_index": reset_chip,
        "reset_offset_in_chip": f"0x{reset_off:05X}",
        "chips": [
            {
                "index": idx,
                "banks": layout[idx] if idx < len(layout) else ["?"],
                "size": len(chip),
                "is_reset_chip": (idx == reset_chip),
            }
            for idx, chip in enumerate(chips)
        ],
    }
    return chips, manifest, warnings


def write_deploy(rom_data, out_dir, *, stem: str = "rom", **kwargs):
    """Deploy ``rom_data`` and write artifacts under ``out_dir``.

    Writes ``<stem>.chip1.bin`` .. ``<stem>.chipN.bin`` and ``<stem>.manifest.json``
    (the manifest gains a "files" list of the chip filenames). Returns
    ``(chip_paths, manifest_path, manifest, warnings)``.
    """
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    chips, manifest, warnings = deploy_rom(rom_data, **kwargs)

    chip_paths = []
    for idx, chip in enumerate(chips):
        name = f"{stem}.chip{idx + 1}.bin"
        path = out_dir / name
        path.write_bytes(chip)
        chip_paths.append(path)
        manifest["chips"][idx]["file"] = name

    manifest["files"] = [p.name for p in chip_paths]
    manifest_path = out_dir / f"{stem}.manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return chip_paths, manifest_path, manifest, warnings


def _parse_int(text: str) -> int:
    raw = text.strip().replace("_", "")
    if raw.startswith("$"):
        return int(raw[1:], 16)
    if raw.lower().startswith("0x"):
        return int(raw, 16)
    return int(raw, 0)


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog="romiigs-deploy",
        description=(
            "Split a finished IIgs ROM image into per-chip flash binaries for a "
            "socketable modern ROM replacement, with deploy self-asserts and a "
            "JSON manifest. Exit 0 = deployed, 1 = self-assert failed, 2 = error."
        ),
    )
    parser.add_argument("rom_file", help="Input contiguous ROM image (FC/FD/FE/FF order)")
    parser.add_argument("--output-dir", "-o", default=".", help="Where to write chip .bin + manifest")
    parser.add_argument("--stem", help="Filename stem for outputs (default: input file stem)")
    parser.add_argument("--chip-order", choices=("native", "canonical"), default="native",
                        help="256KB chip2 byte order (default: native = historical 341-0748)")
    parser.add_argument("--insert-checksum", action="store_true",
                        help="(256KB) recompute + insert the self-test checksum word BEFORE splitting")
    parser.add_argument("--checksum-offset", type=_parse_int, default=DEFAULT_CHECKSUM_OFFSET,
                        help="Image offset for the checksum word (default 0x3FFFE; WARNING: that is the IRQ vector)")
    parser.add_argument("--checksum-target", type=_parse_int, default=DEFAULT_CHECKSUM_TARGET,
                        help="Target self-test checksum value (default 0x1234)")

    args = parser.parse_args(argv)

    rom_path = Path(args.rom_file)
    if not rom_path.exists():
        print(f"Error: ROM file not found: {rom_path}", file=sys.stderr)
        return 2

    rom_data = rom_path.read_bytes()
    stem = args.stem or rom_path.stem

    try:
        chip_paths, manifest_path, manifest, warnings = write_deploy(
            rom_data,
            args.output_dir,
            stem=stem,
            chip_order=args.chip_order,
            insert_checksum=args.insert_checksum,
            checksum_offset=args.checksum_offset,
            checksum_target=args.checksum_target,
        )
    except DeployError as exc:
        print(f"DEPLOY FAILED: {exc}", file=sys.stderr)
        return 1
    except (ValueError, OSError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2

    print(f"Deployed: {rom_path.name} ({manifest['image_size'] // 1024}KB) "
          f"-> {manifest['chip_count']} chip(s) [{args.chip_order}]")
    for warning in warnings:
        print(f"  WARNING: {warning}")
    for idx, path in enumerate(chip_paths):
        banks = "+".join(manifest["chips"][idx]["banks"])
        print(f"  chip{idx + 1} ({banks}): {path.name} ({len(path.read_bytes())} bytes)")
    print(f"  manifest: {manifest_path.name}")
    if manifest["checksum_inserted"]:
        ci = manifest["checksum_inserted"]
        print(f"  checksum: wrote word {ci['word']} at {ci['offset']} "
              f"(self-test -> {ci['target']})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
