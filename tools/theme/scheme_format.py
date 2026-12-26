"""
PVSC v2 — the `.scheme` container (a resource-fork analog). See SCHEME_FORMAT.md.

One file = header + resource map (type+id addressed) + data blobs. Resources:
  'parm' id0  — colors[20] u32 + metrics[15] s16 + fontHandle[3] u16
  'pxm ' id=role — w,h,fmt,insets(4) + pixels (fmt 0 = RGBA8888)
  'idnm' id0  — diagnostic id string (u8 len + Mac-Roman)

This module is the SINGLE SOURCE OF TRUTH for the byte layout; the on-target reader mirrors it.
Pure stdlib (no PIL) — pack/read only. MIT (c) 2026 Brad Hawthorne <brad@aii.gs> (code).
"""
import os, json, struct

MAGIC = b"PVSC"
VERSION = 2

# Widget-role vocabulary = the full unified Appearance/Kaleidoscope map (195 slots, from
# SchemeFactory STR#128/NUM#128) in catalog/roles.json. The 'pxm ' id == role id. GS/OS renders
# a subset today; the rest are carried for future GS/OS 7 apps (no pieces dropped).
#   ROLES           slug   -> role id
#   ROLE_NAMES      role id-> slug
#   ROLE_TITLE      role id-> human name
#   ROLE_GROUP      role id-> group
#   KS_CICN_TO_ROLE Kaleidoscope cicn id -> role id (import crosswalk)
_ROLES_JSON = os.path.join(os.path.dirname(os.path.abspath(__file__)), "catalog", "roles.json")
try:
    _rt = json.load(open(_ROLES_JSON, encoding="utf-8"))["roles"]
    ROLES = {r["slug"]: r["id"] for r in _rt}
    ROLE_NAMES = {r["id"]: r["slug"] for r in _rt}
    ROLE_TITLE = {r["id"]: r["name"] for r in _rt}
    ROLE_GROUP = {r["id"]: r["group"] for r in _rt}
    KS_CICN_TO_ROLE = {int(r["ks_cicn"]): r["id"] for r in _rt if r.get("ks_cicn")}
except Exception:                                   # minimal fallback if roles.json is absent
    ROLES = {"documentWindow": 1, "enabledPushButton": 39, "pressedPushButton": 40}
    ROLE_NAMES = {v: k for k, v in ROLES.items()}
    ROLE_TITLE = dict(ROLE_NAMES); ROLE_GROUP = {}; KS_CICN_TO_ROLE = {}


def pack_parm(colors, metrics, fonts):
    b = struct.pack("<20I", *[(int(c) & 0xFFFFFF) for c in colors])
    b += struct.pack("<15h", *[max(-32768, min(32767, int(m))) for m in metrics])
    f = (list(fonts) + [0, 0, 0])[:3]
    b += struct.pack("<3H", *[int(x) & 0xFFFF for x in f])
    return b


def pack_pxm(w, h, fmt, insets, pixels):
    il, it, ir, ib = (list(insets) + [0, 0, 0, 0])[:4]
    return struct.pack("<HHBBBBBB", w, h, fmt, il, it, ir, ib, 0) + bytes(pixels)


def pack_scheme(colors, metrics, fonts, pixmaps=(), scheme_id=""):
    """pixmaps: iterable of {role_id, w, h, fmt?, insets?, pixels(bytes)}."""
    resources = [(b"parm", 0, pack_parm(colors, metrics, fonts))]
    for p in pixmaps:
        resources.append((b"pxm ", int(p["role_id"]),
                          pack_pxm(p["w"], p["h"], p.get("fmt", 0),
                                   p.get("insets", (0, 0, 0, 0)), p["pixels"])))
    if scheme_id:
        idb = scheme_id.encode("mac_roman", "replace")[:255]
        resources.append((b"idnm", 0, struct.pack("<B", len(idb)) + idb))
    n = len(resources)
    cur = 16 + n * 16                       # data starts after header + map
    entries, blobs = b"", b""
    for typ, rid, blob in resources:
        entries += struct.pack("<4sHHII", typ, rid, 0, cur, len(blob))
        blobs += blob
        cur += len(blob)
    header = MAGIC + struct.pack("<HHIHH", VERSION, 0, 16, n, 0)
    return header + entries + blobs


def read_scheme(d):
    """Return {version, entries:[{type,id,off,len,data}], params, pixmaps:[...], id}."""
    if d[:4] != MAGIC:
        raise ValueError("not a PVSC scheme")
    ver, flags, mapOff, mapCnt, _ = struct.unpack_from("<HHIHH", d, 4)
    out = {"version": ver, "entries": [], "params": None, "pixmaps": [], "id": ""}
    for i in range(mapCnt):
        typ, rid, fl, off, ln = struct.unpack_from("<4sHHII", d, mapOff + i * 16)
        t = typ.decode("ascii", "replace")
        e = {"type": t, "id": rid, "off": off, "len": ln, "data": d[off:off + ln]}
        out["entries"].append(e)
        if t == "parm" and ln >= 116:
            b = e["data"]
            out["params"] = {
                "colors":  list(struct.unpack_from("<20I", b, 0)),
                "metrics": list(struct.unpack_from("<15h", b, 80)),
                "fonts":   list(struct.unpack_from("<3H", b, 110)),
            }
        elif t.rstrip() == "pxm" and ln >= 10:
            b = e["data"]
            w, h, fmt, il, it, ir, ib, _ = struct.unpack_from("<HHBBBBBB", b, 0)
            out["pixmaps"].append({"role_id": rid, "role": ROLE_NAMES.get(rid, f"#{rid}"),
                                   "w": w, "h": h, "fmt": fmt, "insets": (il, it, ir, ib),
                                   "pixels": b[10:]})
        elif t == "idnm" and ln >= 1:
            b = e["data"]
            out["id"] = b[1:1 + b[0]].decode("mac_roman", "replace")
    return out
