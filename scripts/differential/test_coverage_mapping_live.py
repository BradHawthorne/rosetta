#!/usr/bin/env python3
"""Assemble/link -> independently load segments -> observed coverage -> CIDAR.

Owned CPU fixture driven through CTRL; this is not a GS/OS boot acceptance test.
Pass --work to retain source, plans, artifacts and command/identity evidence.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from emulator import CtrlSession, EmulatorConfigError, GssquaredDriver, require_gssquared

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
from coverage_plan import inspect
sys.path.insert(0, str(ROOT / "apps/deasmiigs/tests"))
from test_coverage_mapping import read_plan, seal

MAIN = """ MACHINE 65816
 LONGA ON
 LONGI OFF
Main PROC
 IMPORT helper
 LDA #helper
 STA $60
 SEP #$20
 LONGA OFF
 LDA #^helper
 STA $62
 JML [$0060]
 ENDP
"""
HELPER = """ MACHINE 65816
 LONGA OFF
 LONGI OFF
HelperSeg PROC
 DS 16
 EXPORT helper
helper ANOP
 LDA #${value:02X}
 STA $0400
 STP
 DS 40
 ENDP
"""


def main():
    ap = argparse.ArgumentParser()
    for tool in ("asmiigs", "linkiigs", "deasmiigs", "diskiigs"):
        ap.add_argument("--" + tool, type=Path, required=True)
    ap.add_argument("--emulator", type=Path)
    ap.add_argument("--work", type=Path)
    args = ap.parse_args()
    if args.emulator:
        os.environ["ROSETTA_EMULATOR_GSSQUARED"] = str(args.emulator.resolve())
    try:
        emulator = GssquaredDriver.detect()
    except EmulatorConfigError as error:
        ap.exit(1, f"FAIL: emulator configuration: {error}\n")
    if not emulator:
        code = 1 if require_gssquared() else 77
        ap.exit(code, "No GSSquared executable detected; set ROSETTA_EMULATOR_GSSQUARED "
                     "to run the relocated coverage gate.\n")
    tools = {name: str(getattr(args, name).resolve()) for name in
             ("asmiigs", "linkiigs", "deasmiigs", "diskiigs")}
    tools["emulator"] = str(Path(emulator).resolve())
    work = (args.work or Path(tempfile.mkdtemp(prefix="covmap-live-"))).resolve()
    work.mkdir(parents=True, exist_ok=True)
    evidence = {"schema": "rosetta-bound-coverage-live-v1", "commands": [],
                "emulator": GssquaredDriver._oracle_identity(Path(tools["emulator"])),
                "claim": "native IIgs CPU execution with two independently relocated segments"}

    def run(tool, *argv, ok=True):
        r = subprocess.run([tools[tool], *map(str, argv)], cwd=work, capture_output=True,
                           text=True, timeout=60)
        assert (r.returncode == 0) == ok, (argv, r.returncode, r.stderr)
        return r

    def build(value):
        tag = f"image-{value:02x}"
        (work / "main.s").write_text(MAIN)
        (work / "helper.s").write_text(HELPER.format(value=value))
        run("asmiigs", "main.s", "-o", "main.omf")
        run("asmiigs", "helper.s", "-o", "helper.omf")
        image, plan = work / (tag + ".omf"), work / (tag + ".map")
        run("linkiigs", "--load-file", "-lseg", "FIRST", "main.omf", "-lseg", "SECOND",
            "helper.omf", "-o", image)
        run("deasmiigs", image, "--coverage-plan", plan,
            "--runtime-segments", "1@028000,2@05A000")
        _, _, digest, maps = read_plan(plan)
        assert digest == hashlib.sha256(image.read_bytes()).digest()
        assert [m[:2] for m in maps] == [(1, 0x028000), (2, 0x05A000)]
        assert maps[0][2] == bytes.fromhex("a910a08560e220a9058562dc6000"), maps
        assert maps[1][2][16:22] == bytes([0xA9, value, 0x8D, 0, 4, 0xDB])
        return image, plan, maps

    old, old_plan, maps = build(0x42)
    new, new_plan, new_maps = build(0x43)
    # An owned formatted ProDOS volume; CTRL pauses before OS boot. 800K (1600
    # blocks), not 140K: since gssquared-fork's 2026-09-16 upstream port, the
    # slot-7 SmartPort device (BazFast) refuses a 140K image as 5.25" media
    # ("not a 512-byte block image") and the emulator exits 2 before CTRL starts.
    boot = work / "ctrl-only.po"
    run("diskiigs", "create", boot, "1600", "COVTEST")
    for key in list(os.environ):
        if key.startswith("A2GSPU_") and key != "A2GSPU_UCRT_BIN":
            os.environ.pop(key)
    os.environ["ROSETTA_EMULATOR_GSSQUARED"] = tools["emulator"]
    actual, overlay = work / "actual.cov", work / "overlay.cov"
    with CtrlSession(GssquaredDriver(), boot, timeout_seconds=60) as session:
        def cmd(text, ok=True):
            reply = session.send(text)
            evidence["commands"].append({"command": text, "reply": reply.text})
            print(text, "->", reply.text, flush=True)
            assert reply.ok == ok, reply.text
            return reply
        for row in inspect(old_plan, work / "loaded")["segments"]:
            cmd(row["load_command"])
        cmd("setreg e 0");cmd("setreg p 14");cmd("setreg d 0")
        assert "DBR=00" in cmd("cpu").text
        cmd("setreg pc 028000")
        cmd("cov map " + old_plan.as_posix())
        reply = cmd("step 8")
        assert "PC=05:A015" in reply.text and "stepped=8" in reply.text, reply.text
        cmd("assert peek:000400==$42")
        cmd("poke 05A030 99")  # Ordinary mapped data mutates but is not executed.
        assert "19/76 bytes" in cmd("cov write " + actual.as_posix()).text
        cmd("poke 05A011 43")  # Actual overlay changes an executed operand.
        cmd("setreg pc 028000");cmd("setreg p 14");cmd("step 8")
        failure = cmd("cov write " + (work / "stale.cov").as_posix(), ok=False)
        assert "executed byte mismatch" in failure.text
        cmd("cov map " + new_plan.as_posix())
        cmd("setreg pc 028000");cmd("setreg p 14");cmd("step 8")
        cmd("assert peek:000400==$43")
        cmd("cov write " + overlay.as_posix())

    def verify_artifact(path, plan, expected_maps):
        blob = path.read_bytes()
        assert blob[:8] == b"A2COV2\0\0"
        length, reserved, run_id, generation = struct.unpack_from("<IIQQ", blob, 8)
        assert reserved == 0 and run_id and generation
        assert blob[32:32 + length] == plan.read_bytes()
        p = 32 + length
        proof, starts = [], []
        for _, _, data in expected_maps:
            n = len(data);nb = (n + 7) // 8
            proof.append({i for i in range(n) if blob[p + i // 8] & (1 << (i % 8))})
            starts.append({i: m for i, m in enumerate(blob[p + nb:p + nb + n]) if m})
            p += nb + n
        assert p == len(blob)-8 and blob == seal(blob[:-8])
        assert proof == [set(range(14)), set(range(16, 21))], proof
        assert starts == [{0: 0x92, 3: 0x92, 5: 0x92, 7: 0x90, 9: 0x90, 11: 0x90},
                          {16: 0x90, 18: 0x90}], starts
        return {"run": run_id, "generation": generation,
                "sha256": hashlib.sha256(blob).hexdigest(), "proven_bytes": 19}

    evidence["original"] = verify_artifact(actual, old_plan, maps)
    evidence["overlay"] = verify_artifact(overlay, new_plan, new_maps)
    assert sum(s["proven_bytes"] for s in inspect(actual)["segments"]) == 19
    assert evidence["overlay"]["generation"] > evidence["original"]["generation"]
    for image, cov in ((old, actual), (new, overlay)):
        recovered = work / (image.stem + ".s")
        r = run("deasmiigs", image, "--coverage", cov, "-o", recovered)
        assert "19 bytes in image" in r.stderr and "2 segment map(s)" in r.stderr, r.stderr
        text = recovered.read_text().lower()
        assert "longa on" in text and "sta  $60" in text, text
        obj = work / (image.stem + "-recovered.omf")
        linked = work / (image.stem + "-relinked.omf")
        remap = work / (image.stem + "-relinked.map")
        run("asmiigs", recovered, "-o", obj)
        run("linkiigs", "--load-file", "-lseg", "FIRST", str(obj) + "(FIRST)",
            "-lseg", "SECOND", str(obj) + "(SECOND)", "-o", linked)
        run("deasmiigs", linked, "--coverage-plan", remap,
            "--runtime-segments", "1@028000,2@05A000")
        assert read_plan(remap)[3] == read_plan(old_plan if image == old else new_plan)[3]
    for image, cov in ((old, overlay), (new, actual)):
        r = run("deasmiigs", image, "--coverage", cov, "-o", work / "rejected.s", ok=False)
        assert "source identity mismatch" in r.stderr, r.stderr
    evidence["assertions"] = {"independent_segment_relocation": True, "actual_guest_values": [0x42, 0x43],
        "mutable_data_allowed": True, "stale_executed_code_refused": True,
        "overlay_generation_separate": True, "mismatched_source_refused": True,
        "exact_byte_and_instruction_start_coverage": True,
        "recovered_relinked_runtime_bytes_identical": True}
    (work / "evidence.json").write_text(json.dumps(evidence, indent=2) + "\n")
    print("PASS: real linked segments relocate independently; source-bound coverage and overlay negative controls verified")


if __name__ == "__main__":
    main()
