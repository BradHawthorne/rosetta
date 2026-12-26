#!/usr/bin/env python3
"""
DOS 3.3 Disk Image Extractor (all files).

Writes extracted files to an output directory using NAPS-style names:
  NAME#TTAAAA
where TT is a ProDOS type code and AAAA is aux (load address for binaries).
"""

from __future__ import annotations

import argparse
from pathlib import Path
from typing import Dict, List, Tuple


TRACK_SIZE = 16 * 256
SECTOR_SIZE = 256
VTOC_TRACK = 17
VTOC_SECTOR = 0
CATALOG_TRACK = 17
CATALOG_SECTOR_START = 15

FILE_TYPES = {
    0x00: "T",
    0x01: "I",
    0x02: "A",
    0x04: "B",
    0x08: "S",
    0x10: "R",
    0x20: "a",
    0x40: "b",
}

DOS33_TO_PRODOS = {
    "T": 0x04,   # TXT
    "I": 0xFA,   # INT
    "A": 0xFC,   # BAS
    "B": 0x06,   # BIN
    "S": 0xFF,   # SYS (best effort)
    "R": 0xFE,   # REL
}


def read_sector(data: bytes, track: int, sector: int) -> bytes:
    offset = track * TRACK_SIZE + sector * SECTOR_SIZE
    return data[offset:offset + SECTOR_SIZE]


def decode_filename(raw: bytes) -> str:
    return "".join(chr(b & 0x7F) for b in raw).strip()


def list_catalog(data: bytes) -> List[Dict[str, object]]:
    files = []
    vtoc = read_sector(data, VTOC_TRACK, VTOC_SECTOR)
    cat_track = vtoc[1]
    cat_sector = vtoc[2]

    while cat_track != 0:
        sector_data = read_sector(data, cat_track, cat_sector)
        cat_track = sector_data[1]
        cat_sector = sector_data[2]

        for i in range(7):
            entry_offset = 11 + i * 35
            entry = sector_data[entry_offset:entry_offset + 35]
            if entry[0] in (0x00, 0xFF):
                continue

            ts_list_track = entry[0]
            ts_list_sector = entry[1]
            file_type_byte = entry[2]
            filename = decode_filename(entry[3:33])
            sector_count = entry[33] | (entry[34] << 8)

            locked = bool(file_type_byte & 0x80)
            file_type = file_type_byte & 0x7F
            type_char = FILE_TYPES.get(file_type, "?")

            files.append(
                {
                    "name": filename,
                    "type": type_char,
                    "type_byte": file_type,
                    "locked": locked,
                    "sectors": sector_count,
                    "ts_track": ts_list_track,
                    "ts_sector": ts_list_sector,
                }
            )

    return files


def extract_file(data: bytes, file_info: dict) -> Tuple[int | None, int | None, bytes]:
    ts_track = file_info["ts_track"]
    ts_sector = file_info["ts_sector"]
    file_data = bytearray()
    load_addr = None
    length = None
    first_data_sector = True

    while ts_track != 0:
        ts_list = read_sector(data, ts_track, ts_sector)
        ts_track = ts_list[1]
        ts_sector = ts_list[2]

        for i in range(122):
            pair_offset = 12 + i * 2
            data_track = ts_list[pair_offset]
            data_sector = ts_list[pair_offset + 1]
            if data_track == 0:
                break

            sector = read_sector(data, data_track, data_sector)
            if first_data_sector and file_info["type"] == "B":
                load_addr = sector[0] | (sector[1] << 8)
                length = sector[2] | (sector[3] << 8)
                file_data.extend(sector[4:])
                first_data_sector = False
            else:
                file_data.extend(sector)

    if length is not None and len(file_data) > length:
        file_data = file_data[:length]

    return load_addr, length, bytes(file_data)


def build_naps_name(name: str, type_char: str, load_addr: int | None) -> str:
    prodos_type = DOS33_TO_PRODOS.get(type_char, 0x00)
    aux = load_addr or 0
    return f"{name}#{prodos_type:02X}{aux:04X}"


def extract_all(disk_path: Path, output_dir: Path) -> List[Path]:
    data = disk_path.read_bytes()
    files = list_catalog(data)
    extracted = []
    for f in files:
        load_addr, length, binary = extract_file(data, f)
        out_name = build_naps_name(f["name"], f["type"], load_addr)
        out_path = output_dir / out_name
        out_path.write_bytes(binary)
        extracted.append(out_path)
    return extracted


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("disk")
    parser.add_argument("--output", "-o", required=True)
    args = parser.parse_args()

    disk_path = Path(args.disk)
    output_dir = Path(args.output)
    output_dir.mkdir(parents=True, exist_ok=True)

    extracted = extract_all(disk_path, output_dir)
    print(f"Extracted {len(extracted)} files")
    for path in extracted:
        print(path.name)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
