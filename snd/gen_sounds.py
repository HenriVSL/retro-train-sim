"""gen_sounds.py - generate every Rata sound (data/snd/*.wav): mono 16-bit PCM, deterministic. Everything is made
at 22050 Hz; low-band sounds are stored at 11025 or 7350 Hz (see SOUNDS) - DirectSound resamples per voice.

    /usr/bin/python3 -I snd/gen_sounds.py          (from the project root; stdlib only, ~1 min)
    /usr/bin/python3 -I snd/gen_sounds.py horn_hi  (only the named sounds)

Loops ('L') are seamless: tonal layers use whole cycles per loop (integer Hz over 1 s, or multiples of 1/len),
noise layers are crossfaded tail-into-head (sndlib.loopify), then rotated to start at a quiet zero crossing. Loops are normalised by RMS (0.22, peak <= 0.95),
one-shots by peak (0.9); the mix levels live in win98/snd.cpp (docs/SOUND.md). Pitch 1.0 of a loop is the
reference point snd.cpp's curves are written against (e.g. trac_motor 1.0 = 100 km/h).
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import sndlib as S  # noqa: E402

SR = S.SR
TAU = S.TAU
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "data", "snd")


def am(n, terms, base=1.0):
    """amplitude modulation curve: base + sum(depth * sin(2 pi f t + ph))"""
    out = []
    for i in range(n):
        t = i / SR
        v = base
        for f, d, ph in terms:
            v += d * math.sin(TAU * f * t + ph)
        out.append(v)
    return out


# ================================================================ traction / electrical
def trac_motor():
    """motor magnetic + gear-mesh whine of the Sr2 at 100 km/h (pitch 1): 78 Hz electrical, 780 Hz gear mesh"""
    n = SR + S.n_of(0.25)
    parts = [(78, 0.18), (156, 0.30), (234, 0.10), (312, 0.08), (760, 0.22), (780, 1.0), (800, 0.22),
             (1560, 0.42), (1580, 0.10), (2340, 0.22), (3120, 0.08), (3900, 0.04)]
    x = S.partials(n, parts, 11)
    x = S.mul(x, am(n, [(3, 0.08, 0.0), (7, 0.04, 1.0)]))
    nz = S.biquad(S.noise(n, S.rng(12)), "bp", 1000, 1.2)
    x = S.add(x, nz, 0.35)
    return S.norm_loop(S.loopify(x, SR)), "L"


def trac_inv():
    """inverter (GTO PWM) carrier: 450 Hz with motor sidebands; snd.cpp steps its pitch at low speed"""
    n = SR + S.n_of(0.25)
    parts = [(450, 1.0), (410, 0.35), (490, 0.35), (370, 0.10), (530, 0.10), (900, 0.50), (860, 0.20), (940, 0.20),
             (1350, 0.26), (1310, 0.08), (1390, 0.08), (1800, 0.12), (2250, 0.07), (2700, 0.05)]
    x = S.partials(n, parts, 21)
    x = S.mul(x, am(n, [(100, 0.22, 0.0)]))
    x = S.soft_clip(S.scale(x, 0.35), 1.6)
    x = S.biquad(x, "lp", 3200, 0.7)
    x = S.add(x, S.biquad(S.noise(n, S.rng(22)), "bp", 700, 1.5), 0.05)
    return S.norm_loop(S.loopify(x, SR)), "L"


def aux_hum():
    """25 kV / 50 Hz main transformer: 100 Hz magnetostriction + harmonics"""
    n = SR + S.n_of(0.25)
    x = S.partials(n, [(50, 0.12), (100, 1.0), (200, 0.45), (300, 0.28), (400, 0.12), (500, 0.05), (600, 0.06)], 31)
    x = S.add(x, S.lp1(S.noise(n, S.rng(32)), 250), 0.25)
    return S.norm_loop(S.loopify(x, SR)), "L"


def aux_blow():
    """traction motor / transformer oil-cooler blowers: broadband air + blade pass"""
    n = 2 * SR + S.n_of(0.3)
    w = S.noise(n, S.rng(41))
    x = S.biquad(w, "lp", 900, 0.7)
    x = S.add(x, S.biquad(w, "bp", 230, 2.0), 0.9)
    x = S.add(x, S.partials(n, [(147, 0.05), (294, 0.03), (441, 0.015)], 42))
    return S.norm_loop(S.loopify(x, 2 * SR, 0.3)), "L"


# ================================================================ running gear
def roll_lo():
    """rolling rumble (body + bogie resonances); pitch/volume by speed"""
    n = 3 * SR + S.n_of(0.4)
    w = S.noise(n, S.rng(51))
    x = S.biquad(S.biquad(w, "lp", 280, 0.7), "lp", 400, 0.7)
    x = S.add(x, S.biquad(w, "bp", 90, 2.5), 1.4)
    x = S.add(x, S.biquad(w, "bp", 45, 2.0), 1.0)
    x = S.add(x, S.biquad(w, "bp", 520, 3.0), 0.12)
    x = S.mul(x, am(n, [(2.0 / 3.0, 0.12, 0.0), (4.0 / 3.0, 0.08, 2.0)]))
    return S.norm_loop(S.loopify(x, 3 * SR, 0.4)), "L"


def roll_hi():
    """wheel/rail roar (high band), comes in above ~50 km/h"""
    n = 3 * SR + S.n_of(0.4)
    n = 2 * SR + S.n_of(0.4)
    w = S.noise(n, S.rng(61))
    x = S.biquad(w, "bp", 1400, 0.8)
    x = S.add(x, S.biquad(w, "bp", 700, 1.0), 0.6)
    x = S.add(x, S.biquad(w, "bp", 2900, 1.5), 0.25)
    x = S.biquad(x, "hp", 300, 0.7)
    x = S.mul(x, am(n, [(0.5, 0.10, 1.0), (1.5, 0.06, 0.0)]))
    return S.norm_loop(S.loopify(x, 2 * SR, 0.4)), "L"


def wind():
    """wind on the cab front / pantograph, slow gusts"""
    n = 4 * SR + S.n_of(0.5)
    w = S.noise(n, S.rng(71))
    x = S.biquad(S.biquad(w, "lp", 700, 0.7), "hp", 60, 0.7)
    x = S.add(x, S.biquad(w, "bp", 1800, 2.0), 0.06)
    x = S.mul(x, am(n, [(0.5, 0.22, 0.0), (1.25, 0.10, 1.0)], 0.78))
    return S.norm_loop(S.loopify(x, 4 * SR, 0.5)), "L"


def squeal():
    """flange squeal in tight curves (wobbling high tone)"""
    n = SR + S.n_of(0.3)
    a1 = lambda t: 0.6 + 0.25 * math.sin(TAU * 1 * t) + 0.15 * math.sin(TAU * 5 * t + 1.0)  # noqa: E731
    x = S.glide(n, lambda t: 3150 + 25 * math.sin(TAU * 7 * t), a1)
    y = S.glide(n, lambda t: 4720 + 40 * math.sin(TAU * 5 * t + 0.5),
                lambda t: 0.35 * (0.5 + 0.5 * math.sin(TAU * 2 * t + 2.0)))
    x = S.add(x, y)
    x = S.add(x, S.biquad(S.noise(n, S.rng(81)), "bp", 3150, 4.0), 0.3)
    return S.norm_loop(S.loopify(x, SR, 0.3), 0.18), "L"


def clack():
    """one wheelset over an insulated rail joint: thump + click"""
    r = S.rng(91)
    x = S.decay_tone(0.14, 68, 0.026, 1.0)
    x = S.add(x, S.burst(0.14, r, 0.011, lp=900), 1.6)
    x = S.add(x, S.burst(0.05, r, 0.002, hp=2500), 0.5)
    x = S.add(x, S.decay_tone(0.12, 1900, 0.014, 0.18))
    x = S.add(x, S.decay_tone(0.12, 1240, 0.020, 0.10))
    return S.norm_peak(S.fade(x[:S.n_of(0.14)], 0.0005, 0.02)), "S"


def clack_sw():
    """wheelset over a switch frog / bridge expansion joint: heavier, more metallic"""
    r = S.rng(101)
    x = S.decay_tone(0.28, 82, 0.035, 1.0)
    x = S.add(x, S.burst(0.28, r, 0.018, lp=1400), 1.8)
    x = S.add(x, S.burst(0.06, r, 0.003, hp=2000), 0.7)
    x = S.add(x, S.decay_tone(0.25, 2380, 0.030, 0.22))
    x = S.add(x, S.decay_tone(0.25, 3710, 0.020, 0.12))
    x = S.add(x, S.decay_tone(0.25, 1530, 0.040, 0.10))
    # second, smaller impact 9 ms later (wing rail -> frog nose)
    y = S.scale(S.burst(0.1, r, 0.006, lp=1800), 0.6)
    x = S.add(x, y, 1.0, S.n_of(0.009))
    return S.norm_peak(S.fade(x[:S.n_of(0.20)], 0.0005, 0.04)), "S"


# ================================================================ air / brakes
def air_hiss():
    """compressed-air exhaust (driver's valve, BC release, sander, pantograph cylinder: pitch varies)"""
    n = SR + S.n_of(0.3)
    w = S.noise(n, S.rng(111))
    x = S.biquad(S.biquad(w, "hp", 1200, 0.7), "bp", 3800, 0.5)
    x = S.add(x, S.biquad(w, "lp", 8000, 0.7), 0.25)
    x = S.mul(x, am(n, [(3, 0.05, 0.0), (11, 0.03, 0.5)]))
    return S.norm_loop(S.loopify(x, SR, 0.3)), "L"


def brk_grind():
    """friction brake rumble (discs/shoes under the coaches)"""
    n = 2 * SR + S.n_of(0.3)
    w = S.noise(n, S.rng(121))
    x = S.biquad(w, "bp", 380, 1.2)
    x = S.add(x, S.biquad(w, "bp", 1150, 6.0), 0.5)
    x = S.add(x, S.biquad(w, "bp", 2300, 8.0), 0.18)
    x = S.mul(x, am(n, [(13, 0.25, 0.0), (3, 0.12, 1.0)]))
    return S.norm_loop(S.loopify(x, 2 * SR, 0.3)), "L"


def emerg():
    """emergency brake: brake pipe vented at full bore"""
    r = S.rng(131)
    n = S.n_of(2.6)
    w = S.noise(n, r)
    x = S.biquad(w, "bp", 2300, 0.45)
    x = S.add(x, S.biquad(w, "lp", 600, 0.7), 0.5)
    e = []
    for i in range(n):
        t = i / SR
        a = min(1.0, t / 0.015)
        d = 1.0 if t < 0.35 else math.exp(-(t - 0.35) / 0.8)
        e.append(a * d)
    x = S.mul(x, e)
    x = S.add(x, S.decay_tone(0.25, 55, 0.05, 1.0), 0.8)        # valve slam
    x = S.add(x, S.burst(0.1, r, 0.01, lp=500), 0.8)
    return S.norm_peak(S.fade(x, 0.0005, 0.2)), "S"


# ================================================================ compressor
COMP_PARTS = [(1, 0.40), (2, 0.80), (3, 0.50), (4, 0.30), (6, 0.20), (8, 0.08)]


def comp_loop():
    """main compressor running (motor 48 Hz + screw/piston pulsing at 16 Hz + air)"""
    n = SR + S.n_of(0.25)
    x = S.partials(n, [(48 * k, a) for k, a in COMP_PARTS] + [(1180, 0.10), (2360, 0.04)], 141)
    pulse = [1.0 + 0.45 * max(0.0, math.sin(TAU * 16 * i / SR)) ** 3 for i in range(n)]
    x = S.mul(x, pulse)
    x = S.add(x, S.biquad(S.noise(n, S.rng(142)), "bp", 1500, 1.0), 0.18)
    return S.norm_loop(S.loopify(x, SR)), "L"


def comp_stop():
    n = S.n_of(1.6)
    f = lambda t: 48.0 * max(0.15, 1.0 - t / 1.2)  # noqa: E731
    a = lambda t: max(0.0, 1.0 - t / 1.25) ** 1.5  # noqa: E731
    x = S.glide(n, f, a, COMP_PARTS)
    w = S.noise(n, S.rng(161))
    blow = S.biquad(w, "hp", 1500, 0.7)
    env = [0.0 if i < S.n_of(0.05) else 0.9 * math.exp(-(i - S.n_of(0.05)) / (0.22 * SR)) for i in range(n)]
    x = S.add(x, S.mul(blow, env))                                    # unloader valve
    return S.norm_peak(S.fade(x, 0.001, 0.1), 0.8), "S"


# ================================================================ horn
def _horn(f1, f2, seed):
    n = SR + S.n_of(0.25)

    def formant(f):
        return 1.0 + 1.6 * math.exp(-((f - 1300.0) / 520.0) ** 2) + 0.8 * math.exp(-((f - 2900.0) / 700.0) ** 2)
    parts = []
    for f0, g in ((f1, 1.0), (f2, 0.8)):
        for k in range(1, 22):
            f = f0 * k
            if f < 9800:
                parts.append((f, g * formant(f) / k ** 0.9))
    x = S.partials(n, parts, seed)
    x = S.soft_clip(S.scale(x, 0.25), 1.4)
    x = S.add(x, S.biquad(S.noise(n, S.rng(seed + 1)), "bp", 1500, 1.0), 0.04)
    return S.norm_loop(S.loopify(x, SR), 0.25), "L"


def horn_hi():
    """Sr2 two-tone horn, high tone (the 'juna tulee' warning); two reeds 466/468 Hz"""
    return _horn(466, 468, 171)


def horn_lo():
    """low tone 370/371 Hz (a major third below)"""
    return _horn(370, 371, 181)


# ================================================================ cab alerts
def _beep(sec, f, amp=1.0, ramp=0.008):
    x = S.partials(S.n_of(sec), [(f, 1.0), (2 * f, 0.12), (3 * f, 0.06)], int(f))
    x = [v * amp for v in x]
    return S.fade(x, ramp, ramp)


def jkv_beep():
    """JKV short warning beep (the core holds jkv_beep = SHORT for 0.5 s)"""
    return S.norm_peak(_beep(0.5, 1650)), "S"


def jkv_alarm():
    """JKV continuous alarm: two-tone pulses, 4 per second"""
    x = S.zeros(SR)
    for k in range(4):
        b = _beep(0.15, 1650 if k % 2 == 0 else 1390, 1.0, 0.006)
        S.add(x, b, 1.0, S.n_of(0.25 * k))
    return S.norm_loop(x[:SR], 0.3), "L"


def jkv_brake():
    """JKV intervention gong (service / emergency brake by the JKV)"""
    a = S.mul(S.partials(S.n_of(0.6), [(1100, 1.0), (3300, 0.3)], 191),
              [math.exp(-i / (0.25 * SR)) for i in range(S.n_of(0.6))])
    b = S.mul(S.partials(S.n_of(0.8), [(825, 1.0), (2475, 0.3)], 192),
              [math.exp(-i / (0.35 * SR)) for i in range(S.n_of(0.8))])
    x = S.add(S.fade(a, 0.004, 0.02), S.fade(b, 0.004, 0.05), 1.0, S.n_of(0.25))
    return S.norm_peak(x), "S"


def vig_buzz():
    """vigilance (turvalaite) buzzer: raspy 150 Hz"""
    n = SR + S.n_of(0.25)
    r = S.rng(201)
    parts = [(150 * k, (1.0 / k) * (0.7 + 0.6 * r.random())) for k in range(1, 30)]
    x = S.partials(n, parts, 202)
    x = S.add(S.scale(x, 0.6), S.biquad(x, "bp", 1100, 1.5), 1.0)
    x = S.biquad(x, "lp", 4000, 0.7)
    return S.norm_loop(S.loopify(x, SR), 0.24), "L"


def click():
    """cab control click (lever notch, brake valve, reverser: pitch varies)"""
    r = S.rng(211)
    x = S.burst(0.07, r, 0.0015, hp=2000)
    x = S.add(x, S.decay_tone(0.07, 2600, 0.006, 0.5))
    x = S.add(x, S.decay_tone(0.07, 720, 0.010, 0.5))
    return S.norm_peak(S.fade(x, 0.0003, 0.01)), "S"


def chime():
    """'ding-dong' cab chime: the conductor's ready-to-depart signal"""
    def bell(f, sec, tau):
        n = S.n_of(sec)
        x = S.partials(n, [(f, 1.0), (2 * f, 0.25), (3 * f, 0.08), (4.2 * f, 0.05)], int(f))
        return S.fade(S.mul(x, [math.exp(-i / (tau * SR)) for i in range(n)]), 0.003, 0.05)
    x = bell(659, 1.0, 0.45)
    S.add(x, bell(523, 1.2, 0.55), 0.9, S.n_of(0.42))
    return S.norm_peak(x, 0.85), "S"


# ================================================================ electrical one-shots
def mb_close():
    """main (vacuum) breaker closing: heavy clunk + transformer inrush"""
    r = S.rng(221)
    x = S.decay_tone(0.6, 55, 0.06, 1.0)
    x = S.add(x, S.burst(0.2, r, 0.01, lp=1200), 1.2)
    x = S.add(x, S.decay_tone(0.3, 940, 0.03, 0.25))
    x = S.add(x, S.decay_tone(0.3, 1730, 0.02, 0.15))
    x = S.add(x, S.scale(S.burst(0.1, r, 0.008, lp=1500), 0.5), 1.0, S.n_of(0.055))   # bounce
    n = S.n_of(0.6)
    hum = S.partials(n, [(100, 1.0), (200, 0.6), (300, 0.3)], 222)
    x = S.add(x, S.mul(hum, [0.35 * min(1.0, i / 200.0) * math.exp(-i / (0.18 * SR)) for i in range(n)]))
    return S.norm_peak(S.fade(x, 0.0005, 0.05)), "S"


def panto():
    """pantograph head touching the wire (thunk + a little arcing); pitched down for 'fully lowered'"""
    r = S.rng(241)
    x = S.decay_tone(0.6, 92, 0.03, 1.0)
    x = S.add(x, S.burst(0.15, r, 0.01, lp=1500), 0.8)
    n = S.n_of(0.6)
    crack = S.zeros(n)
    for _ in range(14):
        at = int(r.random() * 0.06 * SR)
        S.add(crack, S.burst(0.006, r, 0.0008, hp=3000), 0.3 + 0.5 * r.random(), at)
    x = S.add(x, crack)
    x = S.add(x, S.decay_tone(0.6, 233, 0.14, 0.12))                 # spring
    return S.norm_peak(S.fade(x[:n], 0.0005, 0.05)), "S"


# ================================================================ doors / stop
def door_beep():
    """door closing warning beeps from the coaches (heard muffled from the cab)"""
    x = S.zeros(S.n_of(2.5))
    for k in range(5):
        S.add(x, _beep(0.2, 1180, 1.0, 0.01), 1.0, S.n_of(0.5 * k))
    x = S.biquad(x, "lp", 2400, 0.7)
    return S.norm_peak(x, 0.8), "S"


def door_close():
    """doors along the train shutting (staggered pneumatic thuds)"""
    r = S.rng(251)
    x = S.zeros(S.n_of(1.4))
    hiss = S.biquad(S.noise(S.n_of(0.5), r), "hp", 1500, 0.7)
    S.add(x, S.mul(hiss, [0.15 * math.sin(math.pi * i / len(hiss)) for i in range(len(hiss))]))
    for at, g in ((0.30, 1.0), (0.42, 0.7), (0.51, 0.55), (0.66, 0.45), (0.78, 0.35)):
        th = S.add(S.decay_tone(0.3, 70 + 10 * r.random(), 0.04, 1.0), S.burst(0.2, r, 0.012, lp=700), 1.0)
        S.add(x, th, g, S.n_of(at))
    x = S.biquad(x, "lp", 2500, 0.7)
    return S.norm_peak(S.fade(x[:S.n_of(1.4)], 0.002, 0.1), 0.85), "S"


# ================================================================ surroundings
def tunnel():
    """tunnel roar: low rumble with wall reflections (comb filters)"""
    n = 2 * SR + S.n_of(0.5)
    w = S.noise(n, S.rng(281))
    x = S.biquad(w, "lp", 380, 0.7)
    x = S.comb(x, 0.0173, 0.55)
    x = S.comb(x, 0.0291, 0.45)
    x = S.add(x, S.biquad(w, "bp", 1100, 1.0), 0.15)
    return S.norm_loop(S.loopify(x, 2 * SR, 0.5)), "L"


def tunnel_in():
    """pressure 'whump' entering a tunnel at speed"""
    r = S.rng(291)
    n = S.n_of(1.2)
    x = S.decay_tone(1.2, 38, 0.30, 1.0)
    w = S.noise(n, r)
    x = S.add(x, S.mul(S.biquad(w, "lp", 160, 0.7), [3.0 * math.exp(-i / (0.25 * SR)) for i in range(n)]))
    wh = S.biquad(w, "lp", 900, 0.7)
    x = S.add(x, S.mul(wh, [0.8 * min(1.0, i / (0.05 * SR)) * math.exp(-i / (0.45 * SR)) for i in range(n)]))
    return S.norm_peak(S.fade(x, 0.003, 0.15), 0.85), "S"


def lc_bell():
    """level-crossing bell (two strikes per second), heard from the approaching train"""
    x = S.zeros(SR)
    for at in (0.0, 0.5):
        n = S.n_of(0.9)
        b = S.zeros(n)
        for f, a, tau in ((1180, 1.0, 0.18), (2950, 0.4, 0.08), (3560, 0.3, 0.06), (4720, 0.15, 0.04)):
            S.add(b, S.decay_tone(0.9, f, tau, a))
        b = S.fade(b, 0.0008, 0.0)
        st = S.n_of(at)
        for i, v in enumerate(b):                                        # circular add: the loop wraps
            x[(st + i) % SR] += v
    return S.norm_loop(x, 0.2), "L"


# (name, generator, output rate): generated at 22050 Hz, then decimated (circularly for loops) where the content
# allows: small buffers are cheap to bind to a voice (the AWE64 uploads each buffer to the card, ~90 us per KB).
SOUNDS = [
    ("trac_motor", trac_motor, 22050), ("trac_inv", trac_inv, 11025), ("aux_hum", aux_hum, 7350),
    ("aux_blow", aux_blow, 7350), ("roll_lo", roll_lo, 7350), ("roll_hi", roll_hi, 11025), ("wind", wind, 7350),
    ("squeal", squeal, 22050), ("clack", clack, 22050), ("clack_sw", clack_sw, 22050),
    ("air_hiss", air_hiss, 22050), ("brk_grind", brk_grind, 11025), ("emerg", emerg, 11025),
    ("comp_loop", comp_loop, 11025), ("comp_stop", comp_stop, 11025),
    ("horn_hi", horn_hi, 22050), ("horn_lo", horn_lo, 22050),
    ("jkv_beep", jkv_beep, 11025), ("jkv_alarm", jkv_alarm, 11025), ("jkv_brake", jkv_brake, 11025),
    ("vig_buzz", vig_buzz, 11025), ("click", click, 22050), ("chime", chime, 11025),
    ("mb_close", mb_close, 11025), ("panto", panto, 22050),
    ("door_beep", door_beep, 7350), ("door_close", door_close, 7350), ("tunnel", tunnel, 11025), ("tunnel_in", tunnel_in, 7350), ("lc_bell", lc_bell, 11025),
]


NO_ROTATE = ("jkv_alarm", "lc_bell")       # these start with their own ramp at sample 0


def main():
    only = set(sys.argv[1:])
    if not os.path.isdir(OUT):
        os.makedirs(OUT)
    total = 0
    for name, fn, rate in SOUNDS:
        if only and name not in only:
            continue
        x, kind = fn()
        if rate != SR:
            x = S.decimate(x, SR // rate, kind == "L")
        if kind == "L" and name not in NO_ROTATE:
            x = S.rotate_quiet(x)
        path = os.path.join(OUT, name + ".wav")
        S.write_wav(path, x, rate)
        sz = os.path.getsize(path)
        total += sz
        print("%-11s %s %5d Hz %5.2f s  peak %.2f  rms %.3f  %7d bytes" % (name, kind, rate, len(x) / float(rate),
                                                                         S.peak(x), S.rms(x), sz))
    print("total %d bytes (%.2f MB)" % (total, total / 1048576.0))


if __name__ == "__main__":
    main()
