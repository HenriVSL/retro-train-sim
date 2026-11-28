#!/usr/bin/env python3
"""infra_fetch.py - fetch and cache the open data a Rata route bake needs.

Sources (all CC BY 4.0, "Source: Fintraffic / digitraffic.fi, license CC 4.0 BY"):
  * Digitraffic Infra-API 0.8, pinned revision + time instant, bbox tiles along a corridor
  * Digitraffic rail API v1: trains of a date (timetables) and compositions of chosen trains
  * OpenStreetMap Overpass (ODbL): signal tags for the corridor. LOOKUP ONLY: routebake uses the
    aspect-state tags to set aspect bits; no OSM geometry or tags are shipped in data files.

Usage (run from anywhere; Python 3.9+, stdlib only; always run with -I):
  python3 -I tools/infra_fetch.py infra [CORR]     # Infra-API tiles for a corridor (default hki_ri; ke_lh = T21)
  python3 -I tools/infra_fetch.py rail DATE        # rail API: whole-day trains list for DATE
  python3 -I tools/infra_fetch.py comp DATE [N...] # compositions of trains N... (or the whole day) on DATE
  python3 -I tools/infra_fetch.py osm [CORR]       # Overpass signal lookup for a corridor (default hki_ri)
  python3 -I tools/infra_fetch.py all DATE N...    # everything

Everything lands in tools/cache/ and is never re-downloaded when the file exists (delete to refresh).
tools/cache/SOURCES.txt is rewritten after each run from the cache index (URL, file, bytes, fetch date).
Politeness: one request at a time, a pause between requests, retry with backoff, small tiles.
"""
import gzip
import json
import math
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, "cache")
USER = "rata-routebaker/0.1 (hobby train sim)"

INFRA_VERSION = "0.8"
INFRA_REVISION = "16606"                       # observed /latest/ target on 2026-11-25
INFRA_TIME = "2026-11-22T22:00:00Z/2026-11-22T22:00:00Z"
INFRA_BASE = "https://rata.digitraffic.fi/infra-api/%s/%s/" % (INFRA_VERSION, INFRA_REVISION)
RAIL_BASE = "https://rata.digitraffic.fi/api/v1/"
OVERPASS = "https://overpass-api.de/api/interpreter"

# Element types we need from /elementit (one request per tile).
ELEMENT_TYPES = ["opastin", "baliisi", "vaihde", "puskin", "liikennepaikanraja", "sahkoistyspaattyy",
                 "erotusjakso", "ryhmityseristin", "seislevy"]
TILE_LAYERS = ["raiteet", "elementit", "laiturit", "tasoristeykset", "tunnelit", "sillat",
               "kilometrimerkit"]
# Small layers fetched once for the whole corridor bbox.
CORRIDOR_LAYERS = ["rautatieliikennepaikat", "liikennepaikanosat"]

# Corridor Helsinki - Riihimaki (line 003): station (part) official positions, EPSG:3067, taken from
# the Infra-API liikennepaikanosat / rautatieliikennepaikat of the pinned revision. Tiles cover this
# polyline with a buffer.
CORRIDORS = {
    "hki_ri": {
        "tile_m": 4000,
        "buffer_m": 1500,
        "points": [
            (385785, 6671500), (385785, 6672275), (385441, 6675332), (386209, 6677702), (387438, 6678648),
            (388901, 6680076), (389939, 6681097), (391007, 6682429), (391416, 6683800), (391876, 6685553),
            (392201, 6686758), (392848, 6688992), (393369, 6690045), (393972, 6692080), (395133, 6695390),
            (395660, 6697938), (395947, 6700308), (395610, 6703461), (395045, 6705688), (393703, 6707245),
            (392903, 6708720), (388715, 6714694), (385354, 6720224), (382793, 6723626), (381914, 6725761),
            (380910, 6731031), (379614, 6734223), (379018, 6735435), (378600, 6737000),
        ],
    },
    # T21 (2026-11-28): Kerava - Lahti oikorata (line 006 via the Kytomaa junction), rail API station positions
    # (KE KYT HAA KSU MLA SIP HNN HLT LH) plus points past Lahti for the yard throat. Services on the Lahti line
    # load hki_ri + ke_lh (routebake CORRIDOR_SETS); the hki_ri services keep loading hki_ri only.
    "ke_lh": {
        "tile_m": 4000,
        "buffer_m": 1500,
        "points": [
            (395659, 6697937), (395947, 6700307), (397481, 6708133), (402375, 6717629), (407452, 6724689),
            (413794, 6731648), (418059, 6741353), (419409, 6755350), (423500, 6759500), (427334, 6760910),
            (429500, 6761500),
        ],
    },
}

_index = None
_last_req = [0.0]


def log(msg):
    sys.stdout.write(msg + "\n")
    sys.stdout.flush()


def index_path():
    return os.path.join(CACHE, "index.json")


def load_index():
    global _index
    if _index is None:
        try:
            with open(index_path(), "r") as f:
                _index = json.load(f)
        except (IOError, ValueError):
            _index = {}
    return _index


def save_index():
    idx = load_index()
    with open(index_path(), "w") as f:
        json.dump(idx, f, indent=1, sort_keys=True)
    write_sources()


def http_get(url, data=None, pause=1.0, tries=5):
    """GET (or POST form data) with gzip, the Digitraffic-User header and retry/backoff."""
    wait = time.time() - _last_req[0]
    if wait < pause:
        time.sleep(pause - wait)
    headers = {"Accept-Encoding": "gzip", "Digitraffic-User": USER, "User-Agent": USER}
    body = None
    if data is not None:
        body = urllib.parse.urlencode(data).encode("utf-8")
        headers["Content-Type"] = "application/x-www-form-urlencoded"
    delay = 5.0
    for attempt in range(tries):
        try:
            req = urllib.request.Request(url, data=body, headers=headers)
            with urllib.request.urlopen(req, timeout=180) as r:
                raw = r.read()
                if r.headers.get("Content-Encoding", "") == "gzip" or raw[:2] == b"\x1f\x8b":
                    raw = gzip.decompress(raw)
                _last_req[0] = time.time()
                return raw
        except (urllib.error.URLError, IOError) as e:
            code = getattr(e, "code", None)
            _last_req[0] = time.time()
            if code is not None and code in (400, 401, 403, 404):
                raise
            log("  retry %d after error %s (wait %.0f s)" % (attempt + 1, e, delay))
            time.sleep(delay)
            delay *= 2
    raise IOError("giving up on " + url)


def cached(relpath, url, data=None, pause=1.0):
    """Return parsed JSON for url, downloading to tools/cache/<relpath> only if missing."""
    path = os.path.join(CACHE, relpath)
    if os.path.exists(path):
        with open(path, "rb") as f:
            return json.loads(f.read().decode("utf-8"))
    d = os.path.dirname(path)
    if not os.path.isdir(d):
        os.makedirs(d)
    log("GET " + url + ("  [POST]" if data else ""))
    raw = http_get(url, data=data, pause=pause)
    obj = json.loads(raw.decode("utf-8"))        # validate before saving
    tmp = path + ".part"
    with open(tmp, "wb") as f:
        f.write(raw)
    os.rename(tmp, path)
    idx = load_index()
    idx[relpath] = {"url": url, "bytes": len(raw), "fetched": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())}
    if data:
        idx[relpath]["post"] = data
    save_index()
    return obj


# ---- corridor tiles -------------------------------------------------------------------------------
def corridor_tiles(name):
    c = CORRIDORS[name]
    t = c["tile_m"]
    buf = c["buffer_m"]
    pts = c["points"]
    tiles = set()
    for i in range(len(pts) - 1):
        (x0, y0), (x1, y1) = pts[i], pts[i + 1]
        L = math.hypot(x1 - x0, y1 - y0)
        n = max(1, int(L / 100.0))
        for k in range(n + 1):
            x = x0 + (x1 - x0) * k / n
            y = y0 + (y1 - y0) * k / n
            for dx in (-buf, 0, buf):
                for dy in (-buf, 0, buf):
                    tiles.add((int(math.floor((x + dx) / t)), int(math.floor((y + dy) / t))))
    out = []
    for (i, j) in sorted(tiles):
        out.append((i * t, j * t, (i + 1) * t, (j + 1) * t))
    return out


def corridor_bbox(name):
    xs = [p[0] for p in CORRIDORS[name]["points"]]
    ys = [p[1] for p in CORRIDORS[name]["points"]]
    b = CORRIDORS[name]["buffer_m"]
    return (int(min(xs) - b), int(min(ys) - b), int(max(xs) + b), int(max(ys) + b))


def infra_url(layer, bbox, extra=None):
    q = [("bbox", "%d,%d,%d,%d" % bbox), ("srsName", "epsg:3067"), ("time", INFRA_TIME)]
    if extra:
        q = extra + q
    # keep ':' and ',' and '/' readable in the URL
    return INFRA_BASE + layer + ".json?" + urllib.parse.urlencode(q, safe=":,/")


def fetch_infra(name="hki_ri"):
    tiles = corridor_tiles(name)
    log("corridor %s: %d tiles of %d m" % (name, len(tiles), CORRIDORS[name]["tile_m"]))
    bb = corridor_bbox(name)
    for layer in CORRIDOR_LAYERS:
        cached("infra/%s/%s_%s.json" % (INFRA_REVISION, layer, name), infra_url(layer, bb))
    for tb in tiles:
        tag = "%d_%d" % (tb[0] // 1000, tb[1] // 1000)
        for layer in TILE_LAYERS:
            extra = None
            if layer == "elementit":
                extra = [("typeNames", ",".join(ELEMENT_TYPES))]
            cached("infra/%s/tiles/%s_%s.json" % (INFRA_REVISION, layer, tag), infra_url(layer, tb, extra))
    tl = os.path.join(CACHE, "infra", INFRA_REVISION, "tiles_%s.json" % name)
    with open(tl, "w") as f:
        json.dump({"corridor": name, "tiles": tiles, "bbox": bb, "revision": INFRA_REVISION,
                   "time": INFRA_TIME, "layers": TILE_LAYERS, "element_types": ELEMENT_TYPES}, f, indent=1)


# ---- rail API -------------------------------------------------------------------------------------
def fetch_rail_day(date):
    return cached("rail/%s/trains.json" % date, RAIL_BASE + "trains/" + date, pause=2.0)


def fetch_compositions(date, numbers):
    if not numbers:                     # whole day in one request (cheaper than many)
        cached("rail/%s/compositions.json" % date, RAIL_BASE + "compositions/" + date, pause=2.0)
        return
    for n in numbers:
        cached("rail/%s/comp_%s.json" % (date, n), RAIL_BASE + "compositions/%s/%s" % (date, n))


def fetch_rail_meta():
    cached("rail/stations.json", RAIL_BASE + "metadata/stations")


# ---- OSM Overpass (lookup only) -------------------------------------------------------------------
def tm35_to_wgs84(e, n):
    """Inverse ETRS-TM35FIN (EPSG:3067) -> lat, lon (deg). Standard TM series, GRS80."""
    a = 6378137.0
    f = 1 / 298.257222101
    k0 = 0.9996
    lon0 = math.radians(27.0)
    e2 = f * (2 - f)
    ep2 = e2 / (1 - e2)
    x = e - 500000.0
    m = n / k0
    mu = m / (a * (1 - e2 / 4 - 3 * e2 * e2 / 64 - 5 * e2 ** 3 / 256))
    e1 = (1 - math.sqrt(1 - e2)) / (1 + math.sqrt(1 - e2))
    phi1 = (mu + (3 * e1 / 2 - 27 * e1 ** 3 / 32) * math.sin(2 * mu)
            + (21 * e1 ** 2 / 16 - 55 * e1 ** 4 / 32) * math.sin(4 * mu)
            + (151 * e1 ** 3 / 96) * math.sin(6 * mu) + (1097 * e1 ** 4 / 512) * math.sin(8 * mu))
    c1 = ep2 * math.cos(phi1) ** 2
    t1 = math.tan(phi1) ** 2
    n1 = a / math.sqrt(1 - e2 * math.sin(phi1) ** 2)
    r1 = a * (1 - e2) / (1 - e2 * math.sin(phi1) ** 2) ** 1.5
    d = x / (n1 * k0)
    lat = phi1 - (n1 * math.tan(phi1) / r1) * (d * d / 2 - (5 + 3 * t1 + 10 * c1 - 4 * c1 * c1 - 9 * ep2) * d ** 4 / 24
                                               + (61 + 90 * t1 + 298 * c1 + 45 * t1 * t1 - 252 * ep2 - 3 * c1 * c1) * d ** 6 / 720)
    lon = lon0 + (d - (1 + 2 * t1 + c1) * d ** 3 / 6 + (5 - 2 * c1 + 28 * t1 - 3 * c1 * c1 + 8 * ep2 + 24 * t1 * t1) * d ** 5 / 120) / math.cos(phi1)
    return math.degrees(lat), math.degrees(lon)


def fetch_osm(name="hki_ri"):
    bb = corridor_bbox(name)
    s, w = tm35_to_wgs84(bb[0], bb[1])
    nn, e = tm35_to_wgs84(bb[2], bb[3])
    s2, w2 = tm35_to_wgs84(bb[0], bb[3])
    n2, e2 = tm35_to_wgs84(bb[2], bb[1])
    south, west, north, east = min(s, n2), min(w, w2), max(nn, s2), max(e, e2)
    q = ('[out:json][timeout:120];node["railway"="signal"](%.4f,%.4f,%.4f,%.4f);out body;'
         % (south, west, north, east))
    cached("osm/signals_%s.json" % name, OVERPASS, data={"data": q}, pause=2.0)


def write_sources():
    idx = load_index()
    lines = [
        "Rata route-baker cache: raw downloads (untrusted data, parsed by tools/routebake.py only).",
        "Infra-API %s revision %s, time instant %s." % (INFRA_VERSION, INFRA_REVISION, INFRA_TIME),
        "Licences: Fintraffic Infra-API and rail API: CC BY 4.0, 'Source: Fintraffic / digitraffic.fi, license CC 4.0 BY'.",
        "          osm/*: OpenStreetMap contributors, ODbL 1.0. LOOKUP ONLY (signal aspect states); not shipped in data/.",
        "Columns: file | bytes | fetched (UTC) | URL",
        "",
    ]
    for k in sorted(idx):
        v = idx[k]
        extra = ""
        if "post" in v:
            extra = "  POST " + json.dumps(v["post"])
        lines.append("%s | %d | %s | %s%s" % (k, v["bytes"], v["fetched"], v["url"], extra))
    with open(os.path.join(CACHE, "SOURCES.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")


def main(argv):
    if not os.path.isdir(CACHE):
        os.makedirs(CACHE)
    if len(argv) < 2:
        log(__doc__)
        return 1
    cmd = argv[1]
    corr = argv[2] if cmd in ("infra", "osm") and len(argv) > 2 else "hki_ri"
    if cmd in ("infra", "all"):
        fetch_infra(corr)
    if cmd in ("rail", "all"):
        fetch_rail_meta()
        fetch_rail_day(argv[2])
    if cmd in ("comp", "all"):
        fetch_compositions(argv[2], argv[3:])
    if cmd in ("osm", "all"):
        fetch_osm(corr)
    write_sources()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
