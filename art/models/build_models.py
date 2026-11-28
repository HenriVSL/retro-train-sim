"""build_models.py - runs Rata's model generators (A3) into data/mesh/ + data/tex/m_*.bmp, validates them with
assetkit (budget classes rs_lo rs_hi obj_lo obj_hi tree_lo tree_hi, see assetkit/validate.py), writes previews
into art/preview/models/ and prints a summary table (also art/models/summary.txt).

    /usr/bin/python3 art/models/build_models.py                 # everything
    /usr/bin/python3 art/models/build_models.py trains          # some generators (gen_<name>.py)
    /usr/bin/python3 art/models/build_models.py --check         # rebuild into a temp dir, compare md5, write nothing
    /usr/bin/python3 art/models/build_models.py --no-previews
"""
import os
import sys
import shutil
import hashlib
import tempfile
import importlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from assetkit import build as B, validate as VA, export as E   # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
DATA = os.path.join(ROOT, "data")
PREVIEW = os.path.join(ROOT, "art", "preview", "models")
GENS = ["trains", "freight", "lineside", "station", "trees"]


def md5(p):
    with open(p, "rb") as f:
        return hashlib.md5(f.read()).hexdigest()


def main(argv):
    check = "--check" in argv
    previews = "--no-previews" not in argv and not check
    only = [a for a in argv if not a.startswith("-")]
    gens = [g for g in GENS if not only or g in only]
    rows = []
    nerr = 0
    for name in gens:
        path = os.path.join(HERE, "gen_%s.py" % name)
        if not os.path.exists(path):
            print("skip %s (no file)" % name)
            continue
        mod = importlib.import_module("gen_%s" % name)
        tmp = tempfile.mkdtemp(prefix="rata_models_")
        kit = B.Kit(name, ROOT, tmp, DATA, PREVIEW if not check else os.path.join(tmp, "_prev"), check, previews)
        mod.build(tmp, kit)
        classes = {}
        files = []
        for a in mod.ASSETS:
            rel = a["file"] if isinstance(a, dict) else a
            files.append(rel)
            if isinstance(a, dict) and "class" in a:
                classes[os.path.join(tmp, rel)] = a["class"]
        probs = []
        for rel in files:
            p = os.path.join(tmp, rel)
            if not os.path.exists(p):
                print("  [%s] MISSING %s" % (name, rel))
                nerr += 1
                continue
            probs += VA.check_paths([p], classes={p: classes[p]} if p in classes else None,
                                    tex_dirs=[os.path.join(tmp, "tex"), os.path.join(DATA, "tex")])
        for pr in probs:
            if pr.level == "error":
                nerr += 1
            print("  [%s] %s: %s [%s] %s" % (name, os.path.relpath(pr.path, tmp), pr.level, pr.code, pr.msg))
        same = diff = written = 0
        for rel in files:
            src = os.path.join(tmp, rel)
            dst = os.path.join(DATA, rel)
            if not os.path.exists(src):
                continue
            if rel.endswith(".msh"):
                m = E.read_msh(src)
                rows.append((name, os.path.basename(rel), m.tri_counts(), [round(l[0]) for l in m.lods],
                             round(m.radius, 2), classes.get(src, "")))
            if os.path.exists(dst) and md5(dst) == md5(src):
                same += 1
                continue
            if check:
                diff += 1
                print("  [%s] DIFF %s" % (name, rel))
                continue
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copyfile(src, dst)
            written += 1
        print("%-9s %d files: %s" % (name, len(files),
                                     ("%d identical, %d DIFF" % (same, diff)) if check else
                                     ("%d written, %d unchanged" % (written, same))))
        shutil.rmtree(tmp, ignore_errors=True)
    lines = ["| mesh | tris per LOD | LOD max dist (m) | radius m | class |", "|---|---|---|---|---|"]
    for g, f, tc, ld, r, cl in rows:
        ld_s = " / ".join("inf" if d >= 99999 else str(d) for d in ld)
        lines.append("| %s | %s | %s | %s | %s |" % (f, " / ".join(str(x) for x in tc), ld_s, r, cl))
    txt = "\n".join(lines) + "\n"
    if not check and not only:
        with open(os.path.join(HERE, "summary.txt"), "w") as fo:
            fo.write(txt)
    print(txt)
    print("errors: %d" % nerr)
    return 1 if nerr else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
