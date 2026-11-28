#!/usr/bin/env python3
"""mshtags.py - T20: check the rolling-stock .msh files (data/mesh/<name>_lo|_hi.msh) the way the front end reads them.
Per mesh: counts, box, LODs (maxDist, verts, parts, biggest part's vertex range), tags, and problems:
  - missing coupler_f / coupler_r / bogie_f / bogie_r, coupler_f.z vs box.hi.z, bogies outside 0..L, lo vs hi tag
    differences (> 2 cm), tags beyond the loader's 24 (e_mesh.h tags[24]: dropped), parts > MD_MAXPART 16 (model
    dropped), part vertex range >= BATCH_V 6000 or > 12000 indices (part skipped), y of bogies/couplers.
Usage: python3 tools/mshtags.py [data/mesh] [-v]"""
import os, struct, sys

VEH = ["sr2", "sr3", "dr16", "ed", "edo", "sm5_end", "sm5_mid", "sm5_midp", "sm5_bogie", "sm4", "sm4p", "sm3_end",
       "sm3_mid", "sm3_midp", "wagon_box", "wagon_tank", "wagon_log", "wagon_open"]
TAGS_MAX, MAXPART, BATCH_V = 24, 16, 6000


def load(path):
    f = open(path, "rb").read()
    assert f[:4] == b"RMSH", path
    nv, ni, nm, np_, nl, nt = struct.unpack_from("<6I", f, 8)
    box = struct.unpack_from("<6f", f, 32)
    p = 60
    mats = []
    for i in range(nm):
        mats.append(f[p:p + 32].split(b"\0")[0].decode()); p += 68
    parts = []
    for i in range(np_):
        parts.append(struct.unpack_from("<3I", f, p)); p += 12
    lods = []
    for i in range(nl):
        lods.append(struct.unpack_from("<f4I", f, p)); p += 20
    tags = []
    for i in range(nt):
        name = f[p:p + 16].split(b"\0")[0].decode()
        tags.append((name, struct.unpack_from("<3f", f, p + 16), struct.unpack_from("<3f", f, p + 28))); p += 40
    verts = [struct.unpack_from("<3f", f, p + 24 * i) for i in range(nv)]
    p += nv * 24 + nv * 12
    idx = struct.unpack_from("<%dH" % ni, f, p)
    return dict(nv=nv, ni=ni, mats=mats, parts=parts, lods=lods, tags=tags, box=box, verts=verts, idx=idx)


def main():
    d = "data/mesh"
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    verbose = "-v" in sys.argv
    if args: d = args[0]
    nprob = 0
    for name in VEH:
        sets = {}
        for q in ("lo", "hi"):
            path = os.path.join(d, "%s_%s.msh" % (name, q))
            if not os.path.exists(path):
                print("%-12s %s: MISSING FILE" % (name, q)); nprob += 1; continue
            sets[q] = load(path)
        for q, m in sets.items():
            probs = []
            tg = {}
            for k, (tn, pos, dr) in enumerate(m["tags"]):
                if k >= TAGS_MAX: probs.append("tag %s beyond %d (dropped by the loader)" % (tn, TAGS_MAX))
                else: tg.setdefault(tn, pos)
            L = tg["coupler_f"][2] if "coupler_f" in tg else None
            need = [] if name == "sm5_bogie" else ["coupler_f", "coupler_r", "bogie_f", "bogie_r"]   # the Jacobs bogie: origin = centre
            for t in need:
                if t not in tg: probs.append("missing %s" % t)
            if L is not None and abs(L - m["box"][5]) > 0.65:
                probs.append("coupler_f.z %.2f vs box.hi.z %.2f" % (L, m["box"][5]))
            for t in ("bogie_f", "bogie_r"):
                if t in tg:
                    x, y, z = tg[t]
                    if abs(x) > 0.01 or abs(y) > 0.05: probs.append("%s off the rail top/centre (%.2f %.2f %.2f)" % (t, x, y, z))
                    if L is not None and not (-0.01 <= z <= L + 0.01): probs.append("%s z %.2f outside 0..%.2f" % (t, z, L))
            if "bogie_f" in tg and "bogie_r" in tg and tg["bogie_f"][2] <= tg["bogie_r"][2]:
                probs.append("bogie_f.z <= bogie_r.z")
            if len(m["parts"]) > MAXPART: probs.append("%d parts > MD_MAXPART %d: model not loaded" % (len(m["parts"]), MAXPART))
            # per LOD: part vertex ranges, vertex y range (floating / sunk geometry), z range
            lodinfo = []
            for li, (md, fp, npart, fv, nvl) in enumerate(m["lods"]):
                big = 0
                ymin = 1e9; zmin = 1e9; zmax = -1e9; xmax = 0.0
                for k in range(fp, fp + npart):
                    mat, fi, nidx = m["parts"][k]
                    ii = m["idx"][fi:fi + nidx]
                    if not ii: continue
                    lo, hi = min(ii), max(ii)
                    big = max(big, hi - lo + 1)
                    if hi - lo + 1 >= BATCH_V: probs.append("LOD%d part %d: %d verts >= BATCH_V (skipped)" % (li, k, hi - lo + 1))
                    if nidx > BATCH_V * 2: probs.append("LOD%d part %d: %d indices > %d" % (li, k, nidx, BATCH_V * 2))
                    for v in ii:
                        x, y, z = m["verts"][fv + v]
                        ymin = min(ymin, y); zmin = min(zmin, z); zmax = max(zmax, z); xmax = max(xmax, abs(x))
                lodinfo.append("L%d<%g v%d p%d big%d y>=%.2f z%.2f..%.2f |x|<=%.2f" % (li, md, nvl, npart, big, ymin, zmin, zmax, xmax))
                if L is not None and (zmin < -1.0 or zmax > L + 1.0):
                    probs.append("LOD%d z range %.2f..%.2f vs L %.2f" % (li, zmin, zmax, L))
                if nvl > 50 and (ymin < -0.3 or ymin > 0.6):   # (<= 50 verts: the far body box, no bogies)
                    probs.append("LOD%d lowest vertex y %.2f" % (li, ymin))
            s = "%-12s %s L=%s tags=%d %s" % (name, q, "%.2f" % L if L is not None else "?", len(m["tags"]),
                                              " ".join("%s=%.2f" % (t, tg[t][2]) for t in ("bogie_r", "bogie_f") if t in tg))
            print(s)
            if verbose:
                for li in lodinfo: print("    " + li)
            for pr in probs: print("    PROBLEM: " + pr)
            nprob += len(probs)
        if "lo" in sets and "hi" in sets:
            a = dict((t[0], t[1]) for t in sets["lo"]["tags"])
            b = dict((t[0], t[1]) for t in sets["hi"]["tags"])
            for t in sorted(set(a) | set(b)):
                if t not in a or t not in b:
                    if t.startswith(("coupler", "bogie")): print("    PROBLEM: tag %s only in %s" % (t, "lo" if t in a else "hi")); nprob += 1
                    elif verbose: print("    note: tag %s only in %s" % (t, "lo" if t in a else "hi"))
                    continue
                dd = max(abs(a[t][i] - b[t][i]) for i in range(3))
                if t.startswith(("coupler", "bogie")) and dd > 0.02:
                    print("    PROBLEM: %s lo %s vs hi %s" % (t, a[t], b[t])); nprob += 1
    print("problems: %d" % nprob)
    return 1 if nprob else 0


if __name__ == "__main__":
    sys.exit(main())
