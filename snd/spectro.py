"""spectro.py - spectrogram PNGs of the sound files (a 'listening proxy' for reviews without speakers).

    /usr/bin/python3 -I snd/spectro.py                 every data/snd/*.wav + snd/preview/*.wav -> snd/preview/spec/
    /usr/bin/python3 -I snd/spectro.py FILE.wav ...    only these

Each PNG: time left to right, frequency bottom to top on a log axis 40 Hz .. Nyquist (grey lines at 100 Hz, 1 kHz,
10 kHz), level in dB (black -80 dB .. white 0 dB) relative to the file's loudest bin. Above the spectrogram a strip
with the RMS envelope (a dot per column). Stdlib only (own radix-2 FFT).
"""
import cmath
import glob
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import sndlib as S  # noqa: E402

N = 512
H = 200          # spectrogram rows
ENV_H = 40
MAX_W = 1400


def fft(a):
    n = len(a)
    j = 0
    for i in range(1, n):                                   # bit reversal
        bit = n >> 1
        while j & bit:
            j ^= bit
            bit >>= 1
        j |= bit
        if i < j:
            a[i], a[j] = a[j], a[i]
    m = 2
    while m <= n:
        w = cmath.exp(-2j * math.pi / m)
        for k in range(0, n, m):
            wk = 1.0
            for t in range(m // 2):
                u = a[k + t]
                v = a[k + t + m // 2] * wk
                a[k + t] = u + v
                a[k + t + m // 2] = u - v
                wk *= w
        m <<= 1
    return a


def color(t):
    """0..1 -> black, blue, red, yellow, white"""
    stops = [(0.0, (0, 0, 0)), (0.3, (30, 20, 120)), (0.55, (190, 30, 40)), (0.8, (250, 200, 40)), (1.0, (255, 255, 255))]
    for (a, ca), (b, cb) in zip(stops, stops[1:]):
        if t <= b:
            f = (t - a) / (b - a)
            return tuple(int(ca[i] + (cb[i] - ca[i]) * f) for i in range(3))
    return stops[-1][1]


def spectro(path, out):
    x, sr = S.read_wav(path)
    if len(x) < N:
        x = x + [0.0] * (N - len(x))
    hop = max(N // 4, (len(x) - N) // MAX_W + 1)
    win = [0.5 - 0.5 * math.cos(2 * math.pi * i / (N - 1)) for i in range(N)]
    cols, env = [], []
    for st in range(0, len(x) - N + 1, hop):
        fr = x[st:st + N]
        env.append(math.sqrt(sum(v * v for v in fr) / N))
        spec = fft([complex(fr[i] * win[i], 0.0) for i in range(N)])
        cols.append([abs(c) for c in spec[:N // 2]])
    fmin, fmax = 40.0, sr / 2.0
    rows = []
    for r in range(H):                                       # top row = fmax
        f = fmin * (fmax / fmin) ** ((H - 1 - r) / (H - 1.0))
        rows.append(min(N // 2 - 1, max(1, int(round(f * N / sr)))))
    peak = max(max(c) for c in cols) or 1.0
    W = len(cols)
    img = []
    emax = max(env) or 1.0
    for r in range(ENV_H):
        row = bytearray(3 * W)
        for c in range(W):
            lvl = int((ENV_H - 1) * (1.0 - env[c] / emax))
            v = (90, 200, 90) if r == lvl else ((25, 35, 25) if r > lvl else (8, 8, 8))
            row[3 * c:3 * c + 3] = bytes(v)
        img.append(row)
    grid = set()
    for gf in (100.0, 1000.0, 10000.0):
        if fmin < gf < fmax:
            grid.add(int(round((H - 1) * (1.0 - math.log(gf / fmin) / math.log(fmax / fmin)))))
    for r in range(H):
        row = bytearray(3 * W)
        b = rows[r]
        for c in range(W):
            m = cols[c][b]
            db = 20.0 * math.log10(m / peak + 1e-9)
            t = max(0.0, min(1.0, (db + 80.0) / 80.0))
            col = color(t)
            if r in grid and t < 0.3:
                col = (70, 70, 70)
            row[3 * c:3 * c + 3] = bytes(col)
        img.append(row)
    S.write_png(out, W, ENV_H + H, img)
    return W, len(x) / float(sr)


def main():
    outdir = os.path.join(HERE, "preview", "spec")
    if not os.path.isdir(outdir):
        os.makedirs(outdir)
    files = sys.argv[1:] or (sorted(glob.glob(os.path.join(ROOT, "data", "snd", "*.wav"))) +
                             sorted(glob.glob(os.path.join(HERE, "preview", "*.wav"))))
    for f in files:
        out = os.path.join(outdir, os.path.basename(f)[:-4] + ".png")
        w, sec = spectro(f, out)
        print("%-34s %6.2f s -> %s (%d px)" % (os.path.basename(f), sec, os.path.relpath(out, ROOT), w))


if __name__ == "__main__":
    main()
