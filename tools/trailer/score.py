"""Original scratch score for the trailer: 120 BPM spy-funk in D minor.

Everything is synthesized here (no samples, no licensed music), so the cut
has a beat-locked temp track. One bar is exactly two seconds, which is the
grid the edit in cut.py is built on. Replace it with the final cue by
dropping build/trailer/shots/MUSIC.wav (or .mp3/.m4a) next to the clips.
"""
import numpy as np

SR = 48000
BPM = 120
BEAT = 60.0 / BPM
BAR = BEAT * 4
rng = np.random.default_rng(7)


def midi_hz(n):
    return 440.0 * 2 ** ((n - 69) / 12)


def env(n, a=0.002, d=0.2, sustain=0.0, r=0.05, length=None):
    """Attack/decay envelope over n samples."""
    t = np.arange(n) / SR
    e = np.minimum(1.0, t / max(a, 1e-4))
    dec = sustain + (1 - sustain) * np.exp(-np.maximum(0, t - a) / max(d, 1e-4))
    e = e * dec
    if length is not None:
        rel = np.clip((length - t) / r, 0, 1)
        e *= rel
    return e


def lowpass(x, cutoff):
    """One-pole low-pass (cheap, fine for a temp track)."""
    a = np.exp(-2 * np.pi * cutoff / SR)
    y = np.empty_like(x)
    acc = 0.0
    # vectorised via lfilter-like recursion in chunks is overkill; use scipy if present
    try:
        from scipy.signal import lfilter
        return lfilter([1 - a], [1, -a], x)
    except ImportError:
        for i, v in enumerate(x):
            acc = (1 - a) * v + a * acc
            y[i] = acc
        return y


def bandpass(x, lo, hi, order=2):
    from scipy.signal import butter, sosfilt
    sos = butter(order, [lo, hi], btype="band", fs=SR, output="sos")
    return sosfilt(sos, x)


def highpass(x, f, order=2):
    from scipy.signal import butter, sosfilt
    return sosfilt(butter(order, f, btype="high", fs=SR, output="sos"), x)


def saw(freq, n, detune=0.0):
    t = np.arange(n) / SR
    ph = (freq * (1 + detune)) * t
    return 2 * (ph - np.floor(ph + 0.5))


# ---------------------------------------------------------------- instruments
def kick(n=int(0.45 * SR)):
    t = np.arange(n) / SR
    f = 45 + 95 * np.exp(-t / 0.035)
    ph = 2 * np.pi * np.cumsum(f) / SR
    return np.sin(ph) * np.exp(-t / 0.16) * 1.0 + 0.3 * np.exp(-t / 0.004) * rng.standard_normal(n) * 0.2


def snare(n=int(0.3 * SR), ghost=False):
    t = np.arange(n) / SR
    noise = bandpass(rng.standard_normal(n), 1200, 7000) * np.exp(-t / 0.07)
    tone = np.sin(2 * np.pi * 190 * t) * np.exp(-t / 0.05)
    s = 0.9 * noise + 0.5 * tone
    return s * (0.25 if ghost else 1.0)


def hat(n=int(0.06 * SR), open_=False):
    if open_:
        n = int(0.25 * SR)
    t = np.arange(n) / SR
    h = highpass(rng.standard_normal(n), 7000) * np.exp(-t / (0.08 if open_ else 0.018))
    return h * 0.35


def bass_note(midi, dur):
    n = int(dur * SR)
    f = midi_hz(midi)
    x = 0.6 * saw(f, n) + 0.4 * np.sin(2 * np.pi * f * np.arange(n) / SR)
    x = lowpass(x, 700)
    return x * env(n, 0.003, 0.18, 0.25, 0.03, dur)


def twang(midi, dur):
    """Surf-ish lead: bright saw pair, vibrato, quick decay."""
    n = int(dur * SR)
    t = np.arange(n) / SR
    f = midi_hz(midi) * (1 + 0.006 * np.sin(2 * np.pi * 6 * t) * np.clip(t / 0.15, 0, 1))
    ph = np.cumsum(f) / SR
    x = 2 * (ph - np.floor(ph + 0.5)) + 0.5 * np.sin(2 * np.pi * 2 * ph)
    x = lowpass(x, 3200)
    trem = 0.85 + 0.15 * np.sin(2 * np.pi * 7 * t)
    return x * env(n, 0.004, 0.35, 0.2, 0.05, dur) * trem * 0.5


def stab(midis, dur=0.28):
    n = int(dur * SR)
    x = sum(saw(midi_hz(m), n, d) for m in midis for d in (-0.004, 0.004))
    x = lowpass(x, 2600) / (2 * len(midis))
    return x * env(n, 0.005, 0.12, 0.15, 0.04, dur) * 1.4


def pad(midis, dur):
    n = int(dur * SR)
    t = np.arange(n) / SR
    x = sum(saw(midi_hz(m), n, d) for m in midis for d in (-0.006, 0.0, 0.006))
    x = lowpass(x, 900) / (3 * len(midis))
    fade = np.clip(t / 1.2, 0, 1) * np.clip((dur - t) / 0.8, 0, 1)
    return x * fade * 0.9


def riser(dur):
    n = int(dur * SR)
    t = np.arange(n) / SR
    noise = rng.standard_normal(n)
    out = np.zeros(n)
    # sweep a band-pass upward in chunks
    chunks = 24
    for i in range(chunks):
        a, b = i * n // chunks, (i + 1) * n // chunks
        lo = 300 * (30 ** (i / chunks))
        out[a:b] = bandpass(noise[a:b], lo, min(lo * 2.5, 20000))
    tone = np.sin(2 * np.pi * np.cumsum(200 * 2 ** (3 * t / dur)) / SR) * 0.15
    return (out * 0.5 + tone) * (t / dur) ** 2


def impact(dur=2.5):
    n = int(dur * SR)
    t = np.arange(n) / SR
    f = 30 + 60 * np.exp(-t / 0.08)
    boom = np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / 0.7)
    crack = bandpass(rng.standard_normal(n), 200, 5000) * np.exp(-t / 0.12) * 0.6
    return boom * 1.2 + crack


def whoosh(dur=0.5):
    n = int(dur * SR)
    t = np.arange(n) / SR
    shape = np.sin(np.pi * t / dur) ** 2
    return bandpass(rng.standard_normal(n), 400, 4000) * shape * 0.35


def tick(n=int(0.03 * SR)):
    t = np.arange(n) / SR
    return np.sin(2 * np.pi * 2400 * t) * np.exp(-t / 0.006) * 0.25


# ---------------------------------------------------------------- arrangement
D2, F2, G2, A2, Ab2, C3, E2 = 38, 41, 43, 45, 44, 48, 40
RIFF_A = [D2, D2, None, F2, G2, None, A2, G2]
RIFF_B = [D2, D2, None, F2, Ab2, G2, F2, None]
LEAD_A = [(0, 69, 1.5), (1.5, 67, 0.5), (2, 69, 1.0), (3, 72, 1.0)]  # beats
LEAD_B = [(0, 74, 0.75), (0.75, 72, 0.75), (1.5, 69, 1.0), (2.5, 65, 0.5), (3, 67, 1.0)]
DM9 = [62, 65, 69, 72, 76]


def build_score(total, plan):
    """plan: dict of section ranges in seconds (see cut.MUSIC_PLAN)."""
    n = int(total * SR) + SR * 4
    drums = np.zeros(n); bass = np.zeros(n); lead = np.zeros(n)
    keys = np.zeros(n); fx = np.zeros(n)

    def put(buf, t, x, g=1.0):
        a = int(t * SR)
        b = min(n, a + len(x))
        if b > a:
            buf[a:b] += x[: b - a] * g

    def within(t, name):
        return any(a <= t < b for a, b in plan.get(name, []))

    bars = int(np.ceil(total / BAR))
    for bar in range(bars):
        t0 = bar * BAR
        full = within(t0, "groove")
        half = within(t0, "half")
        intro = within(t0, "intro")
        brk = within(t0, "breakdown")
        for s in range(16):  # sixteenths
            t = t0 + s * BEAT / 4 + (0.018 if s % 2 else 0.0)  # light swing
            if intro:
                if s % 4 == 0:
                    put(fx, t, tick(), 0.9)
                continue
            if brk:
                if s in (0, 3):  # heartbeat
                    put(drums, t, kick(), 0.55 if s else 0.75)
                continue
            if full or half:
                if s in (0, 8) or (full and s in (6, 11)):
                    put(drums, t, kick(), 0.95)
                if s in (4, 12):
                    put(drums, t, snare(), 0.8)
                elif full and s in (7, 14):
                    put(drums, t, snare(ghost=True))
                if full or s % 4 == 2:
                    put(drums, t, hat(open_=(s == 14 and full)), 0.9 if s % 4 == 0 else 0.6)
        if full or half or brk:
            riff = RIFF_B if bar % 2 else RIFF_A
            for i, note in enumerate(riff):
                if note is not None:
                    put(bass, t0 + i * BEAT / 2, bass_note(note, BEAT / 2 * 0.92), 0.6 if brk else 0.9)
        if within(t0, "lead"):
            for beat, m, dur in (LEAD_B if bar % 2 else LEAD_A):
                put(lead, t0 + beat * BEAT, twang(m, dur * BEAT))
        if within(t0, "stabs") and bar % 2 == 1:
            put(keys, t0 + 3.5 * BEAT, stab(DM9), 0.8)
        if brk and bar % 2 == 0:
            put(keys, t0, pad([50, 57, 62, 65], BAR * 2), 1.0)

    for t, dur in plan.get("risers", []):
        put(fx, t - dur, riser(dur), 0.7)
    for t in plan.get("impacts", []):
        put(fx, t, impact(), 0.9)
        put(keys, t, stab(DM9, 0.9), 0.9)
    for t in plan.get("whooshes", []):
        put(fx, t - 0.25, whoosh(), 1.0)
    for t in plan.get("stabs_at", []):
        put(keys, t, stab(DM9), 1.0)
    if "button" in plan:
        t = plan["button"]
        put(keys, t, stab([50, 57, 62, 65, 69], 2.5), 1.3)
        put(fx, t, impact(3.5), 0.8)

    # a little room on everything but kick/bass
    def verb(x, secs=1.4, wet=0.18):
        m = int(secs * SR)
        ir = rng.standard_normal(m) * np.exp(-np.arange(m) / SR / (secs / 5))
        ir = lowpass(ir, 4000)
        ir /= np.sqrt((ir ** 2).sum())
        L = len(x) + m
        y = np.fft.irfft(np.fft.rfft(x, L) * np.fft.rfft(ir, L), L)[: len(x)]
        return x + wet * y

    mix = 0.9 * drums + 0.85 * bass + verb(0.55 * lead, wet=0.3) + verb(0.6 * keys, wet=0.35) + verb(0.8 * fx, wet=0.25)
    mix = np.tanh(mix * 0.9)  # gentle glue
    return mix[: int(total * SR)]
