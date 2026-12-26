"""
.theme loader — TOML with inheritance + provenance.

Part of the Rosetta theme tool.  MIT (c) 2026 Brad Hawthorne <brad@aii.gs>.

A `.theme` is declarative TOML keyed to the widget catalog (WIDGET_COVERAGE_MATRIX).
Themes may `inherit` a base theme; the child is deep-merged over the resolved base, so
flat-System-7 / Charcoal / Platinum / imported-Kaleidoscope are thin overrides on a
shared spine.  Each theme carries a [provenance] block (origin/author/source) — the tool
asserts ownership only of its own code, never of imported/derived themes.
"""
from __future__ import annotations
import os, copy, tomllib   # tomllib: Python 3.11+


def _deep_merge(base: dict, over: dict) -> dict:
    out = copy.deepcopy(base)
    for k, v in over.items():
        if isinstance(v, dict) and isinstance(out.get(k), dict):
            out[k] = _deep_merge(out[k], v)
        else:
            out[k] = copy.deepcopy(v)
    return out


def load_theme(path: str, _seen=None) -> "Theme":
    _seen = _seen or set()
    ap = os.path.abspath(path)
    if ap in _seen:
        raise ValueError(f"theme inheritance cycle at {path}")
    _seen.add(ap)
    with open(path, "rb") as f:
        data = tomllib.load(f)
    inh = data.get("theme", {}).get("inherits")
    if inh:
        base_name = inh if inh.endswith(".theme") else inh + ".theme"
        base_path = os.path.join(os.path.dirname(path), base_name)
        base = load_theme(base_path, _seen).data
        merged = _deep_merge(base, data)
        merged.setdefault("theme", {})["inherits"] = inh
        data = merged
    return Theme(data, path)


class Theme:
    """Resolved theme.  Accessors return catalog-keyed colors/metrics/fonts."""
    def __init__(self, data: dict, path: str):
        self.data, self.path = data, path

    @property
    def id(self) -> str:
        return self.data.get("theme", {}).get("id") or \
            os.path.splitext(os.path.basename(self.path))[0]

    @property
    def name(self) -> str:
        return self.data.get("theme", {}).get("name", self.id)

    def provenance(self) -> dict:
        return self.data.get("provenance", {})

    # --- catalog accessors (keyed to the Appearance taxonomy) ---
    def brush(self, key: str, default="#DDDDDD") -> str:
        return self.data.get("colors", {}).get("brush", {}).get(key, default)

    def text_color(self, key: str, default="#000000") -> str:
        return self.data.get("colors", {}).get("text", {}).get(key, default)

    def state(self, key: str, default=None):
        """[normal, pressed, disabled] colour triad for a widget surface."""
        v = self.data.get("colors", {}).get("state", {}).get(key)
        return list(v) if v else (default or ["#EEEEEE", "#777777", "#CCCCCC"])

    def metric(self, key: str, default=0) -> int:
        return int(self.data.get("metrics", {}).get(key, default))

    def font(self, role: str, default="Geneva-9") -> str:
        return self.data.get("fonts", {}).get(role, default)


def set_theme_color(path: str, section: str, key: str, value) -> None:
    """Write `key = value` into [section] of a .theme FILE, preserving the rest.

    `value` is a hex string ("#RRGGBB"), an int (a metric), or a list of hex strings (a state
    triad) — rendered unquoted for ints, quoted for strings, as an array for lists.  Creates the
    section/key if absent — i.e. writes an *override* into the child theme (inherited values
    that aren't in the file yet get materialized here, which is the intended edit behavior).
    """
    import re
    if isinstance(value, bool):
        rendered = "true" if value else "false"
    elif isinstance(value, int):
        rendered = str(value)                        # metrics: unquoted int
    elif isinstance(value, str):
        rendered = f'"{value}"'                       # color / font: quoted
    else:
        rendered = "[" + ", ".join(f'"{v}"' for v in value) + "]"   # state triad
    line = f"{key} = {rendered}"
    with open(path, encoding="utf-8") as f:
        lines = f.read().split("\n")
    hdr = f"[{section}]"
    si = next((i for i, l in enumerate(lines) if l.strip() == hdr), None)
    if si is None:                                   # append a fresh section
        if lines and lines[-1].strip() != "":
            lines.append("")
        lines += [hdr, line]
    else:
        ki = None
        for i in range(si + 1, len(lines)):
            s = lines[i].strip()
            if s.startswith("["):
                break
            if re.match(rf"^{re.escape(key)}\s*=", s):
                ki = i
                break
        if ki is None:
            lines.insert(si + 1, line)
        else:
            lines[ki] = line
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


if __name__ == "__main__":
    import sys, json
    t = load_theme(sys.argv[1])
    print(f"{t.name} ({t.id})  provenance={t.provenance()}")
    print(json.dumps(t.data, indent=2))
