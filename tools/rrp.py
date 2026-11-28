"""rrp.py - read/write Rata baked path files (.rrp), the binary form of core/rt_path.h's RtPath.
Layout: docs/FORMAT.md. Shared by routebake.py (write) and plotroute.py (read). Stdlib only.
"""
import struct

MAGIC = b"RTRP"
VERSION = 3                 # must equal RT_PATH_VERSION in core/rt_path.h (2 = T12: optional VTRK + VTPT; 3 = T15: LANE)
READ_VERSIONS = (1, 2, 3)

# RtSpeedClass order
SPEED_CLASSES = ["EMU", "LOCO", "VEN", "F160", "F200", "F225", "F250", "TS9"]

# RtObjType order (core/rt_path.h)
OBJ_TYPES = ["NONE", "SIG_MAIN", "SIG_DISTANT", "SIG_COMBINED", "SIG_BLOCK", "SIG_SHUNT", "BALISE_GROUP",
             "SPEED_SIGN", "SPEED_ADV", "JKV_SPEED_SIGN", "STATION_START", "STATION_END", "PLATFORM_ADV",
             "PLATFORM", "STOP_MARK", "SWITCH", "LEVEL_CROSSING", "TUNNEL", "BRIDGE", "KM_POST",
             "NEUTRAL_SECTION", "WIRE_END", "JKV_START", "JKV_END", "WARNING_SIGN", "BUFFER_STOP",
             "STOP_BOARD", "ROUTE_END", "GROUP_ISOLATOR"]    # last three added 2026-11-25 (T3)
OBJ = dict((n, i) for i, n in enumerate(OBJ_TYPES))

F_LEFT = 0x0001
F_BACKSIDE = 0x0002
F_DIVERGING = 0x0004
F_GENERATED = 0x0008
F_GANTRY = 0x0010
F_ASPECTS_OSM = 0x0020
F_OTHER_TRACK = 0x0040
F_FORMATION = 0x0080        # T15: STOP_MARK is a commuter formation mark (T-273..T-275), aux = units

ASP_SEIS = 0x01
ASP_AJA35 = 0x02
ASP_AJA = 0x04
ASP_ODOTA_SEIS = 0x10
ASP_ODOTA_AJA35 = 0x20
ASP_ODOTA_AJA = 0x40

_SECT_ORDER = ["PATH", "SPED", "GRAD", "CURV", "OBJS", "STAT", "GEOP", "VTRK", "VTPT", "LANE", "STRS", "META"]

# RtVisTrack kinds and flags (core/rt_path.h, T12)
VT_KINDS = ["main", "side", "yard"]


def _pad4(b):
    return b + b"\0" * ((4 - len(b) % 4) % 4)


def write(path, p):
    """p: dict with length_mm, origin_e, origin_n, speed [(s, [8 kmh])], grade [(s, pm_x10, z_mm)],
    curve [(s, radius_m)], obj [dict s,type,aspects,flags,aux,aux2,lateral_mm,name], station
    [(name_idx, code_idx, s_ref)], geo [(s, x, y, z)], strings [str], meta str; optional (T12) vtrack
    [(first_pt, n_pt, kind, electrified, flags)] + vpt [(x, y, z)] (both or neither); optional (T15) lane
    [(s_mm, lateral_mm, dz_mm)]."""
    sects = {}
    sects["PATH"] = (struct.pack("<iiiI", p["length_mm"], p["origin_e"], p["origin_n"], 0), 1)
    sects["SPED"] = (b"".join(struct.pack("<i8B", s, *k) for s, k in p["speed"]), len(p["speed"]))
    sects["GRAD"] = (b"".join(struct.pack("<ihhi", s, g, 0, z) for s, g, z in p["grade"]), len(p["grade"]))
    sects["CURV"] = (b"".join(struct.pack("<ii", s, r) for s, r in p["curve"]), len(p["curve"]))
    sects["OBJS"] = (b"".join(struct.pack("<iBBHiiihh", o["s"], o["type"], o["aspects"], o["flags"], o["aux"],
                                          o["aux2"], o["lateral_mm"], o["name"], 0) for o in p["obj"]), len(p["obj"]))
    sects["STAT"] = (b"".join(struct.pack("<hhi", n, c, s) for n, c, s in p["station"]), len(p["station"]))
    sects["GEOP"] = (b"".join(struct.pack("<ifff", s, x, y, z) for s, x, y, z in p["geo"]), len(p["geo"]))
    if p.get("vtrack"):
        sects["VTRK"] = (b"".join(struct.pack("<IIBBH", a, n, k, e, f) for a, n, k, e, f in p["vtrack"]),
                         len(p["vtrack"]))
        sects["VTPT"] = (b"".join(struct.pack("<fff", x, y, z) for x, y, z in p["vpt"]), len(p["vpt"]))
    if p.get("lane"):
        sects["LANE"] = (b"".join(struct.pack("<iii", s, l, z) for s, l, z in p["lane"]), len(p["lane"]))
    strs = [s.encode("utf-8") + b"\0" for s in p["strings"]]
    off = 4 * len(strs)
    offs = []
    for s in strs:
        offs.append(off)
        off += len(s)
    sects["STRS"] = (struct.pack("<%dI" % len(strs), *offs) + b"".join(strs), len(strs))
    sects["META"] = (p.get("meta", "").encode("utf-8"), 0)

    order = [sid for sid in _SECT_ORDER if sid in sects]
    n = len(order)
    head = 16 + 16 * n
    body = b""
    table = b""
    for sid in order:
        data, count = sects[sid]
        table += struct.pack("<4sIII", sid.encode("ascii"), head + len(body), len(data), count)
        body += _pad4(data)
    total = head + len(body)
    out = MAGIC + struct.pack("<III", VERSION, total, n) + table + body
    assert len(out) == total
    with open(path, "wb") as f:
        f.write(out)
    return total


def read(path):
    with open(path, "rb") as f:
        b = f.read()
    if b[:4] != MAGIC:
        raise ValueError("not an rrp file")
    ver, total, n = struct.unpack_from("<III", b, 4)
    if ver not in READ_VERSIONS or total != len(b):
        raise ValueError("version/size mismatch")
    sec = {}
    for i in range(n):
        sid, off, nbytes, count = struct.unpack_from("<4sIII", b, 16 + 16 * i)
        sec[sid.decode("ascii")] = (off, nbytes, count)
    p = {}
    off, nb, c = sec["PATH"]
    p["length_mm"], p["origin_e"], p["origin_n"], _ = struct.unpack_from("<iiiI", b, off)

    def rows(sid, fmt):
        off, nb, c = sec[sid]
        sz = struct.calcsize(fmt)
        return [struct.unpack_from(fmt, b, off + i * sz) for i in range(c)]
    p["speed"] = [(r[0], list(r[1:])) for r in rows("SPED", "<i8B")]
    p["grade"] = [(r[0], r[1], r[3]) for r in rows("GRAD", "<ihhi")]
    p["curve"] = rows("CURV", "<ii")
    p["obj"] = [dict(s=r[0], type=r[1], aspects=r[2], flags=r[3], aux=r[4], aux2=r[5], lateral_mm=r[6], name=r[7])
                for r in rows("OBJS", "<iBBHiiihh")]
    p["station"] = rows("STAT", "<hhi")
    p["geo"] = rows("GEOP", "<ifff")
    off, nb, c = sec["STRS"]
    strs = []
    for i in range(c):
        so = struct.unpack_from("<I", b, off + 4 * i)[0]
        e = b.index(b"\0", off + so)
        strs.append(b[off + so:e].decode("utf-8"))
    p["strings"] = strs
    p["version"] = ver
    p["vtrack"] = []
    p["vpt"] = []
    if "VTRK" in sec and "VTPT" in sec:
        p["vtrack"] = rows("VTRK", "<IIBBH")
        p["vpt"] = rows("VTPT", "<fff")
    p["lane"] = rows("LANE", "<iii") if "LANE" in sec else []
    if "META" in sec:
        off, nb, c = sec["META"]
        p["meta"] = b[off:off + nb].decode("utf-8")
    return p
