"""sndlib.py - tiny deterministic DSP kit for Rata's sound generators (stdlib only: math, random, wave, struct, zlib).

Signals are Python lists of floats (about -1..1) at SR = 22050 Hz. Everything is seeded: the same script gives
byte-identical WAVs on every run. Used by gen_sounds.py (the WAVs), spectro.py (PNG spectrograms) and
preview_mix.py (Mac-side mix previews).
"""
import math
import random
import struct
import wave
import zlib

SR = 22050
TAU = 2.0 * math.pi


def rng(seed):
    return random.Random(seed)


def n_of(sec):
    return int(round(sec * SR))


def zeros(n):
    return [0.0] * n


def noise(n, r):
    g = r.random
    return [g() * 2.0 - 1.0 for _ in range(n)]


def add(a, b, gain=1.0, at=0):
    """a += gain * b starting at sample 'at' (in place, a grows if needed); returns a"""
    need = at + len(b)
    if need > len(a):
        a.extend([0.0] * (need - len(a)))
    for i, v in enumerate(b):
        a[at + i] += gain * v
    return a


def mul(a, b):
    return [x * y for x, y in zip(a, b)]


def scale(a, g):
    return [x * g for x in a]


# ---------------------------------------------------------------- filters
def lp1(x, fc):
    a = 1.0 - math.exp(-TAU * fc / SR)
    y = []
    s = 0.0
    for v in x:
        s += a * (v - s)
        y.append(s)
    return y


def hp1(x, fc):
    lo = lp1(x, fc)
    return [v - l for v, l in zip(x, lo)]


def biquad(x, kind, f0, q=0.707, gain_db=0.0):
    """RBJ cookbook biquad: kind = lp, hp, bp (constant 0 dB peak), peak"""
    w = TAU * f0 / SR
    cw, sw = math.cos(w), math.sin(w)
    al = sw / (2.0 * q)
    if kind == "lp":
        b0, b1, b2 = (1 - cw) / 2, 1 - cw, (1 - cw) / 2
        a0, a1, a2 = 1 + al, -2 * cw, 1 - al
    elif kind == "hp":
        b0, b1, b2 = (1 + cw) / 2, -(1 + cw), (1 + cw) / 2
        a0, a1, a2 = 1 + al, -2 * cw, 1 - al
    elif kind == "bp":
        b0, b1, b2 = al, 0.0, -al
        a0, a1, a2 = 1 + al, -2 * cw, 1 - al
    elif kind == "peak":
        A = 10 ** (gain_db / 40.0)
        b0, b1, b2 = 1 + al * A, -2 * cw, 1 - al * A
        a0, a1, a2 = 1 + al / A, -2 * cw, 1 - al / A
    else:
        raise ValueError(kind)
    b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
    y = []
    x1 = x2 = y1 = y2 = 0.0
    for v in x:
        o = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1 = x1, v
        y2, y1 = y1, o
        y.append(o)
    return y


def comb(x, delay_s, fb):
    d = max(1, n_of(delay_s))
    y = list(x)
    for i in range(d, len(y)):
        y[i] += fb * y[i - d]
    return y


# ---------------------------------------------------------------- sources
def tone(n, f, amp=1.0, phase=0.0):
    w = TAU * f / SR
    return [amp * math.sin(phase + w * i) for i in range(n)]


def partials(n, parts, phase_seed=1):
    """parts = [(freq, amp), ...]; deterministic start phases"""
    r = rng(phase_seed)
    out = zeros(n)
    for f, a in parts:
        if f <= 0 or f >= SR * 0.48 or a == 0.0:
            continue
        w = TAU * f / SR
        ph = r.random() * TAU
        for i in range(n):
            out[i] += a * math.sin(ph + w * i)
    return out


def glide(n, f_of_t, amp_of_t, harm=((1, 1.0),)):
    """tone whose frequency/amplitude follow functions of time (phase integrated); harm = [(k, amp)]"""
    out = zeros(n)
    ph = 0.0
    for i in range(n):
        t = i / SR
        f = f_of_t(t)
        ph += TAU * f / SR
        a = amp_of_t(t)
        s = 0.0
        for k, ak in harm:
            if f * k < SR * 0.48:
                s += ak * math.sin(ph * k)
        out[i] = a * s
    return out


def decay_tone(sec, f, tau, amp=1.0, phase=0.0):
    n = n_of(sec)
    w = TAU * f / SR
    return [amp * math.exp(-i / (tau * SR)) * math.sin(phase + w * i) for i in range(n)]


def burst(sec, r, tau, lp=None, hp=None):
    n = n_of(sec)
    x = [(r.random() * 2 - 1) * math.exp(-i / (tau * SR)) for i in range(n)]
    if lp:
        x = biquad(x, "lp", lp, 0.7)
    if hp:
        x = biquad(x, "hp", hp, 0.7)
    return x


# ---------------------------------------------------------------- envelopes / shaping
def env_adsr(n, a, d, s_level, r_start, r):
    """a, d, r in seconds; r_start = time where the release begins"""
    out = []
    for i in range(n):
        t = i / SR
        if t < a:
            e = t / a if a > 0 else 1.0
        elif t < a + d:
            e = 1.0 - (1.0 - s_level) * (t - a) / d
        else:
            e = s_level
        if t >= r_start:
            e *= max(0.0, 1.0 - (t - r_start) / r) if r > 0 else 0.0
        out.append(e)
    return out


def fade(x, fin=0.004, fout=0.004):
    n = len(x)
    a, b = n_of(fin), n_of(fout)
    y = list(x)
    for i in range(min(a, n)):
        y[i] *= i / a
    for i in range(min(b, n)):
        y[n - 1 - i] *= i / b
    return y


def loopify(x, n, xf_sec=0.25):
    """x has >= n + xf samples; returns n samples that loop seamlessly (equal-power crossfade of the tail
    x[n:n+xf] into the head)"""
    xf = n_of(xf_sec)
    assert len(x) >= n + xf
    y = list(x[:n])
    for i in range(xf):
        w = i / xf
        y[i] = x[i] * math.sqrt(w) + x[n + i] * math.sqrt(1.0 - w)
    return y


def rotate_quiet(x):
    """rotate a seamless loop so it starts where the waveform is closest to zero (and not moving fast): a voice
    started at volume > 0 then begins without a click; the loop stays seamless"""
    n = len(x)
    best, bi = 1e9, 0
    for i in range(n):
        c = abs(x[i]) + abs(x[(i + 1) % n] - x[i]) * 0.5
        if c < best:
            best, bi = c, i
    return x[bi:] + x[:bi]


def rms(x):
    return math.sqrt(sum(v * v for v in x) / max(1, len(x)))


def peak(x):
    return max(abs(v) for v in x) if x else 0.0


def norm_peak(x, p=0.9):
    m = peak(x)
    return scale(x, p / m) if m > 0 else x


def norm_loop(x, target_rms=0.22, max_peak=0.95):
    r = rms(x)
    g = target_rms / r if r > 0 else 1.0
    m = peak(x) * g
    if m > max_peak:
        g *= max_peak / m
    return scale(x, g)


def soft_clip(x, drive=1.0):
    return [math.tanh(v * drive) for v in x]


# ---------------------------------------------------------------- files
def decimate(x, k, circular):
    """keep every k-th sample after a 4th-order low-pass at 0.42 x the new rate; circular = the input is a seamless
    loop (filtered as three copies end to end, the middle one kept, so the result loops seamlessly too)"""
    n = len(x)
    if circular:
        assert n % k == 0
        y = x + x + x
    else:
        y = list(x)
    fc = 0.42 * SR / k
    y = biquad(biquad(y, "lp", fc, 0.54), "lp", fc, 1.31)
    if circular:
        y = y[n:2 * n]
    return y[::k]


def write_wav(path, x, rate=SR):
    frames = bytearray()
    for v in x:
        s = int(round(max(-1.0, min(1.0, v)) * 32767.0))
        frames += struct.pack("<h", s)
    w = wave.open(path, "wb")
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(rate)
    w.writeframes(bytes(frames))
    w.close()


def read_wav(path):
    w = wave.open(path, "rb")
    assert w.getsampwidth() == 2 and w.getnchannels() == 1
    n = w.getnframes()
    raw = w.readframes(n)
    sr = w.getframerate()
    w.close()
    return [v / 32768.0 for v in struct.unpack("<%dh" % n, raw)], sr


def write_wav_stereo(path, left, right):
    frames = bytearray()
    for a, b in zip(left, right):
        frames += struct.pack("<hh", int(round(max(-1.0, min(1.0, a)) * 32767.0)),
                              int(round(max(-1.0, min(1.0, b)) * 32767.0)))
    w = wave.open(path, "wb")
    w.setnchannels(2)
    w.setsampwidth(2)
    w.setframerate(SR)
    w.writeframes(bytes(frames))
    w.close()


def write_png(path, w, h, rgb_rows):
    """rgb_rows: list of h bytearrays of 3*w bytes"""
    raw = b"".join(b"\0" + bytes(row) for row in rgb_rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)
