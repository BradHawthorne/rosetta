#!/usr/bin/env python3
"""Attribute loaded-image divergence between two canonical Apple IIgs OMFs.

Unlike a raw byte count, this reports alignment shifts and recognizes the
65816 branch encodings most commonly responsible for cascading address diffs:
short conditional branches, inverse-condition + BRL expansion scaffolds, and
BRA/BRL substitutions.  Output is deterministic and optionally JSON so an
agent can distinguish a layout change from unrelated data corruption.
"""

from __future__ import annotations

import argparse
import difflib
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "scripts"))
from omf_image_diff import parse_omf_segments  # noqa: E402


COND_OPS = {0x10, 0x30, 0x50, 0x70, 0x90, 0xB0, 0xD0, 0xF0}


def classify(a: bytes, b: bytes) -> str:
    if len(a) == 2 and len(b) == 5 and a[0] in COND_OPS:
        if b[0] == (a[0] ^ 0x20) and b[1:3] == b"\x03\x82":
            return "short_conditional_vs_inverse_brl"
    if len(a) == 5 and len(b) == 2 and b[0] in COND_OPS:
        if a[0] == (b[0] ^ 0x20) and a[1:3] == b"\x03\x82":
            return "inverse_brl_vs_short_conditional"
    if len(a) == 2 and len(b) == 3 and a[0] == 0x80 and b[0] == 0x82:
        return "bra_vs_brl"
    if len(a) == 3 and len(b) == 2 and a[0] == 0x82 and b[0] == 0x80:
        return "brl_vs_bra"
    if len(a) == len(b):
        return "same_width_replacement"
    return "other_width_change"


def select_load_segment(segments: list[tuple[int, bytes]], label: str):
    """Select the unique largest load segment and expose the decision.

    GS/OS ExpressLoad files normally contain a small loader segment followed
    by the materially interesting program segment.  Refuse an equal-size tie
    because choosing one by file order would hide an ambiguous comparison.
    """
    if not segments:
        raise SystemExit(f"no non-empty canonical OMF segment found in {label}")
    largest = max(len(body) for _org, body in segments)
    choices = [i for i, (_org, body) in enumerate(segments)
               if len(body) == largest]
    if len(choices) != 1:
        raise SystemExit(
            f"ambiguous largest load segment in {label}: "
            f"indexes={choices}, bytes={largest}")
    index = choices[0]
    org, body = segments[index]
    inventory = [
        {"index": i, "org": seg_org, "image_bytes": len(seg_body)}
        for i, (seg_org, seg_body) in enumerate(segments)
    ]
    return body, {"selected_index": index, "selected_org": org,
                  "segments": inventory}


def parse_link_map(path: str | None):
    """Read linkiigs' Section Summary for source-side attribution."""
    if not path:
        return []
    sections = []
    line_re = re.compile(
        r"^(\S+)\s+\$[0-9A-Fa-f]+\s+\$([0-9A-Fa-f]{8})\s+"
        r"\$([0-9A-Fa-f]{8})\s+(\d+)\s+")
    for line in pathlib.Path(path).read_text(errors="replace").splitlines():
        m = line_re.match(line)
        if not m:
            continue
        name, start_hex, end_hex, size_text = m.groups()
        start = int(start_hex, 16)
        size = int(size_text)
        sections.append({"name": name, "start": start,
                         "end": start + size, "size": size})
    if not sections:
        raise SystemExit(f"no Section Summary entries found in map: {path}")
    return sections


def section_at(sections, offset: int):
    for section in sections:
        if section["start"] <= offset < section["end"]:
            return section["name"]
        if section["size"] == 0 and offset == section["start"]:
            return section["name"]
    return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("current")
    ap.add_argument("reference")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--min-match", type=int, default=32)
    ap.add_argument("--current-map",
                    help="linkiigs text map; annotates current offsets by section")
    ap.add_argument("--show-spans", action="store_true",
                    help="print every unequal span with offsets, section, and bytes")
    ap.add_argument("--raw-reloc-sites", action="store_true",
                    help="compare stored patch bytes instead of materialized relocation values")
    args = ap.parse_args()

    materialize = not args.raw_reloc_sites
    # Ledger TST-02: parse_omf_segments now also returns the number of trailing
    # bytes it could not read, so the identity comparator can refuse a partial
    # parse.  This tool reports differences rather than gating, so it keeps the
    # segments and ignores the remainder -- but it must unpack the pair.
    current_segments, _cur_left = parse_omf_segments(
        args.current, materialize_reloc_values=materialize)
    reference_segments, _ref_left = parse_omf_segments(
        args.reference, materialize_reloc_values=materialize)
    current, current_selection = select_load_segment(current_segments, "current")
    reference, reference_selection = select_load_segment(reference_segments, "reference")
    matcher = difflib.SequenceMatcher(None, current, reference, autojunk=False)
    current_sections = parse_link_map(args.current_map)

    classes: dict[str, int] = {}
    width_changes = []
    unequal_spans = []
    for tag, a0, a1, b0, b1 in matcher.get_opcodes():
        if tag == "equal":
            continue
        kind = classify(current[a0:a1], reference[b0:b1])
        classes[kind] = classes.get(kind, 0) + 1
        unequal = {
            "kind": kind,
            "current_offset": a0,
            "reference_offset": b0,
            "current_bytes": a1 - a0,
            "reference_bytes": b1 - b0,
        }
        if current_sections:
            unequal["current_section"] = section_at(current_sections, a0)
        unequal_spans.append(unequal)
        if (a1 - a0) != (b1 - b0):
            item = {
                "kind": kind,
                "current_offset": a0,
                "reference_offset": b0,
                "current_hex": current[a0:a1].hex(),
                "reference_hex": reference[b0:b1].hex(),
                "delta_change": (b1 - b0) - (a1 - a0),
            }
            if current_sections:
                item["current_section"] = section_at(current_sections, a0)
            width_changes.append(item)

    long_matches = [
        {"current_offset": m.a, "reference_offset": m.b,
         "length": m.size, "offset_delta": m.b - m.a}
        for m in matcher.get_matching_blocks() if m.size >= args.min_match
    ]
    section_width_changes = {}
    section_net_deltas = {}
    for item in width_changes:
        section = item.get("current_section") or "<unmapped>"
        section_width_changes[section] = section_width_changes.get(section, 0) + 1
        section_net_deltas[section] = (section_net_deltas.get(section, 0) +
                                       item["delta_change"])
    section_unequal_spans = {}
    section_unequal_current_bytes = {}
    section_unequal_reference_bytes = {}
    for item in unequal_spans:
        section = item.get("current_section") or "<unmapped>"
        section_unequal_spans[section] = section_unequal_spans.get(section, 0) + 1
        section_unequal_current_bytes[section] = (
            section_unequal_current_bytes.get(section, 0) + item["current_bytes"])
        section_unequal_reference_bytes[section] = (
            section_unequal_reference_bytes.get(section, 0) + item["reference_bytes"])
    report = {
        "schema": "rosetta-omf-image-attribution-v1",
        "relocation_sites": "raw" if args.raw_reloc_sites else "materialized",
        "current": str(pathlib.Path(args.current).resolve()),
        "reference": str(pathlib.Path(args.reference).resolve()),
        "current_selection": current_selection,
        "reference_selection": reference_selection,
        "current_image_bytes": len(current),
        "reference_image_bytes": len(reference),
        "similarity_ratio": matcher.ratio(),
        "class_counts": dict(sorted(classes.items())),
        "current_sections": current_sections,
        "section_width_change_counts": dict(sorted(section_width_changes.items())),
        "section_net_reference_minus_current": dict(sorted(section_net_deltas.items())),
        "section_unequal_span_counts": dict(sorted(section_unequal_spans.items())),
        "section_unequal_current_bytes": dict(sorted(section_unequal_current_bytes.items())),
        "section_unequal_reference_bytes": dict(sorted(section_unequal_reference_bytes.items())),
        "net_reference_minus_current_alignment": (
            long_matches[-1]["offset_delta"] if long_matches else None
        ),
        "width_changes": width_changes,
        "long_matching_blocks": long_matches,
    }
    if args.json:
        print(json.dumps(report, indent=2, sort_keys=True))
    else:
        print(f"similarity: {report['similarity_ratio']:.6f}")
        print("classified unequal spans:")
        for name, count in report["class_counts"].items():
            print(f"  {name}: {count}")
        print("width-changing spans:", len(width_changes))
        if current_sections:
            print("all unequal spans by current section:")
            for name, count in sorted(section_unequal_spans.items(),
                                      key=lambda item: (-item[1], item[0])):
                print(f"  {name}: {count} spans, "
                      f"current {section_unequal_current_bytes[name]} bytes, "
                      f"reference {section_unequal_reference_bytes[name]} bytes")
            print("width-changing spans by current section:")
            for name, count in sorted(section_width_changes.items(),
                                      key=lambda item: (-item[1], item[0])):
                delta = section_net_deltas[name]
                print(f"  {name}: {count} spans, net ref-current {delta:+d}")
        if args.show_spans:
            print("unequal span detail:")
            for item in unequal_spans:
                a0 = item["current_offset"]
                b0 = item["reference_offset"]
                alen = item["current_bytes"]
                blen = item["reference_bytes"]
                section = item.get("current_section") or "<unmapped>"
                print(f"  {section} current ${a0:06X}+{alen} "
                      f"reference ${b0:06X}+{blen} {item['kind']}: "
                      f"{current[a0:a0 + alen].hex()} -> "
                      f"{reference[b0:b0 + blen].hex()}")
        print("final aligned-tail delta:",
              report["net_reference_minus_current_alignment"])
        if long_matches:
            tail = max(long_matches, key=lambda m: m["length"])
            print("longest identical aligned block:",
                  f"{tail['length']} bytes, delta {tail['offset_delta']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
