"""Code detector for ROM regions.

Uses recursive descent disassembly from known entry points to identify
executable code regions, with M/X/E flag tracking for correct 65816
instruction sizing.
"""

from ..region_map import Region, RegionMap, RegionType, RegionSource
from ..disasm import Disassembler, OPCODES, get_operand_size
from .base import BaseDetector


# Opcodes that terminate a basic block (unconditional transfer)
_TERMINATOR_MNEMONICS = {"RTS", "RTL", "RTI", "BRA", "BRL", "JMP", "JML", "STP"}

# Branch opcodes (conditional — both paths must be followed)
_BRANCH_MNEMONICS = {"BCC", "BCS", "BEQ", "BNE", "BPL", "BMI", "BVS", "BVC"}

# Call opcodes (target is a subroutine entry, control returns to next instruction)
_CALL_MNEMONICS = {"JSR", "JSL"}


class CodeDetector(BaseDetector):
    """Detects code regions using recursive descent disassembly.

    Starting from known entry points (CPU vectors, component entries,
    listing labels), traces code flow by following branches, jumps,
    and calls. Maintains visited set to avoid infinite loops.
    """

    def __init__(self, max_instructions: int = 500000):
        self.max_instructions = max_instructions

    @property
    def name(self) -> str:
        return "code"

    @property
    def priority(self) -> int:
        return 40  # After fill and strings

    def detect(self, data: bytes, base_address: int,
               region_map: RegionMap, **kwargs) -> list[Region]:
        entry_points = kwargs.get("entry_points", [])
        data_len = len(data)
        if data_len == 0:
            return []

        end_address = base_address + data_len

        # Collect bytes that are code.
        #
        # Processor M/X/E flags affect instruction sizes (immediate-mode
        # operand is 8- or 16-bit depending on the flag state at the
        # point of execution).  A single Disassembler instance cannot be
        # shared across all BFS paths: any path that hits REP/SEP/XCE
        # would corrupt the state seen by every later address.  Carry the
        # flags in the work queue so each branch descends with its own
        # context.  Entry: assume native, 16-bit A/X (M=0, X=0, E=0) —
        # this matches what ROM code typically sets up shortly after
        # reset; if a path starts in 8-bit mode we'll converge at the
        # first SEP/REP.
        code_bytes: set[int] = set()

        # visited is keyed by (addr, m, x, e) — the same address reached
        # with different flags genuinely needs re-analysis for correct
        # operand sizes.  For cycle prevention within a single flag
        # context we still skip.
        visited: set[tuple[int, bool, bool, bool]] = set()
        default_flags = (False, False, False)  # M=0, X=0, E=0
        work_queue: list[tuple[int, bool, bool, bool]] = [
            (addr, *default_flags) for addr in entry_points
        ]

        # Add CPU vectors if they fall within our data range.
        # Emulation mode vectors at top of bank — the CPU enters at these
        # in emulation mode, so the flags start as (M=1, X=1, E=1).
        #
        # The bare vector slots ($FFFC etc.) are bank-relative, but the
        # 65816 CPU reset/NMI/IRQ vectors physically live ONLY in the top
        # bank of the ROM image (bank $FF for a IIgs ROM), at $FFFFFA /
        # $FFFFFC / $FFFFFE.  romiigs analyzes ROMs one bank at a time
        # (bases $FC/$FD/$FE/$FF0000); a lower bank's top page ($FCFFFC,
        # $FEFFFC, …) holds ordinary ROM bytes, NOT CPU vectors.  Seeding
        # there would misread arbitrary bytes as vector pointers and inject
        # false code sources, so seed ONLY when the analyzed range actually
        # reaches the top bank of the image — i.e. bank $FF's vector page
        # lies inside [base_address, end_address).  Place the 16-bit vector
        # targets into that same top bank.
        vector_offsets = {
            0xFFFC: "RESET",
            0xFFFA: "NMI",
            0xFFFE: "IRQ/BRK",
        }
        emulation_flags = (True, True, True)
        # Top bank of the analyzed image.  CPU vectors exist only when this
        # is bank $FF; a non-$FF top bank (e.g. a $FE-only analysis) has no
        # CPU vectors and must NOT be seeded.
        image_top_bank = (end_address - 1) & 0xFF0000
        if image_top_bank == 0xFF0000:
            for vec_offset, vec_name in vector_offsets.items():
                vec_addr = image_top_bank | vec_offset
                if base_address <= vec_addr < end_address:
                    offset = vec_addr - base_address
                    if offset + 2 <= data_len:
                        target = image_top_bank | (data[offset] | (data[offset + 1] << 8))
                        if base_address <= target < end_address:
                            work_queue.append((target, *emulation_flags))

        instructions_processed = 0
        disasm = Disassembler()

        while work_queue and instructions_processed < self.max_instructions:
            addr, m_flag, x_flag, e_flag = work_queue.pop()

            state = (addr, m_flag, x_flag, e_flag)
            if state in visited:
                continue
            if addr < base_address or addr >= end_address:
                continue
            # Skip if already classified as non-code by a higher-priority detector
            existing = region_map.get_region_at(addr)
            if existing is not None and existing.region_type != RegionType.CODE:
                continue

            visited.add(state)
            offset = addr - base_address

            if offset >= data_len:
                continue

            opcode_byte = data[offset]
            opcode = OPCODES.get(opcode_byte)
            if opcode is None:
                continue

            # Get instruction size using THIS branch's flag context.
            operand_size = get_operand_size(opcode.mode, m_flag, x_flag)
            instr_size = 1 + operand_size

            if offset + instr_size > data_len:
                continue

            # Mark these bytes as code
            for b in range(addr, addr + instr_size):
                code_bytes.add(b)

            instructions_processed += 1

            # Update processor flags — push them into a temporary
            # Disassembler so _update_flags can do its work, then read
            # them back.  Flags-aware BFS: the updated flags propagate to
            # follow-up addresses enqueued below, but do not bleed back
            # into sibling branches popped on later iterations.
            operand_bytes = data[offset + 1:offset + instr_size]
            disasm.m_flag, disasm.x_flag, disasm.e_flag = m_flag, x_flag, e_flag
            disasm._update_flags(opcode_byte, operand_bytes)
            new_m, new_x, new_e = disasm.m_flag, disasm.x_flag, disasm.e_flag

            mnemonic = opcode.mnemonic

            # Determine control flow
            if mnemonic in _TERMINATOR_MNEMONICS:
                # Get branch/jump target if applicable
                target = self._get_branch_target(
                    mnemonic, opcode, operand_bytes, addr, data, base_address, data_len)
                if target is not None and base_address <= target < end_address:
                    work_queue.append((target, new_m, new_x, new_e))
                # Don't follow to next instruction (unconditional transfer)
                continue

            if mnemonic in _BRANCH_MNEMONICS:
                # Follow both paths: branch target and fall-through
                target = self._get_branch_target(
                    mnemonic, opcode, operand_bytes, addr, data, base_address, data_len)
                if target is not None and base_address <= target < end_address:
                    work_queue.append((target, new_m, new_x, new_e))
                # Fall through to next instruction
                work_queue.append((addr + instr_size, new_m, new_x, new_e))
                continue

            if mnemonic in _CALL_MNEMONICS:
                # Follow call target (it will return) and fall-through.
                # The callee may mutate flags, but we don't model that
                # across the call boundary — assume caller-preserved.
                target = self._get_call_target(opcode, operand_bytes, addr)
                if target is not None and base_address <= target < end_address:
                    work_queue.append((target, new_m, new_x, new_e))
                # Continue to next instruction after call returns
                work_queue.append((addr + instr_size, new_m, new_x, new_e))
                continue

            # Normal instruction — fall through to next
            work_queue.append((addr + instr_size, new_m, new_x, new_e))

        # Convert code_bytes set into contiguous regions
        return self._bytes_to_regions(code_bytes, base_address, end_address)

    def _get_branch_target(self, mnemonic: str, opcode, operand: bytes,
                           addr: int, data: bytes, base_address: int,
                           data_len: int) -> int | None:
        """Calculate branch/jump target address."""
        from ..disasm import AddressMode

        mode = opcode.mode

        if mode == AddressMode.RELATIVE_8 and len(operand) >= 1:
            offset = operand[0]
            if offset & 0x80:
                offset -= 256
            return addr + 2 + offset

        if mode == AddressMode.RELATIVE_16 and len(operand) >= 2:
            offset = operand[0] | (operand[1] << 8)
            if offset & 0x8000:
                offset -= 65536
            return addr + 3 + offset

        if mode == AddressMode.ABSOLUTE and len(operand) >= 2:
            # Absolute JMP/JSR stay in the current program bank; the
            # operand is only the low 16 bits, so carry addr's bank.
            return (addr & 0xFF0000) | (operand[0] | (operand[1] << 8))

        if mode == AddressMode.ABSOLUTE_LONG and len(operand) >= 3:
            return operand[0] | (operand[1] << 8) | (operand[2] << 16)

        # Indirect jumps — can't resolve without runtime data
        return None

    def _get_call_target(self, opcode, operand: bytes, addr: int) -> int | None:
        """Calculate call target address."""
        from ..disasm import AddressMode

        mode = opcode.mode

        if mode == AddressMode.ABSOLUTE and len(operand) >= 2:
            # Absolute JSR stays in the current program bank; the operand
            # is only the low 16 bits, so carry addr's bank.
            return (addr & 0xFF0000) | (operand[0] | (operand[1] << 8))

        if mode == AddressMode.ABSOLUTE_LONG and len(operand) >= 3:
            return operand[0] | (operand[1] << 8) | (operand[2] << 16)

        return None

    def _bytes_to_regions(self, code_bytes: set[int],
                          base_address: int,
                          end_address: int) -> list[Region]:
        """Convert a set of code byte addresses into contiguous regions."""
        if not code_bytes:
            return []

        sorted_addrs = sorted(code_bytes)
        regions = []
        run_start = sorted_addrs[0]
        run_end = sorted_addrs[0] + 1

        for addr in sorted_addrs[1:]:
            if addr == run_end:
                run_end = addr + 1
            else:
                regions.append(Region(
                    start=run_start,
                    end=run_end,
                    region_type=RegionType.CODE,
                    source=RegionSource.AUTO_DETECTED,
                ))
                run_start = addr
                run_end = addr + 1

        # Final region
        regions.append(Region(
            start=run_start,
            end=run_end,
            region_type=RegionType.CODE,
            source=RegionSource.AUTO_DETECTED,
        ))

        return regions
