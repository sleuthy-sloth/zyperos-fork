#!/usr/bin/env python3
"""Synthesize the interface sounds (DESIGN.md 9) as WAV files.

    design/tools/gensounds.py              write design/sounds/<voice>/<sound>.wav
                                    (make sounds)
    design/tools/gensounds.py --check      say whether they are what would be written
                                    (check-sounds)
    design/tools/gensounds.py --lab OUT.js write every voice as data: URIs, for the
                                    sound lab (design/mock/sounds.js)

Every sound is synthesized here from its tones in design/tools/designdef.py's
VOICES, and nothing is recorded or downloaded. A tone is (wave, Hz, ms, peak,
start ms): a sine, a triangle or a square, band-limited (a sum of its
harmonics up to 20 kHz, so a square at 330 Hz does not alias), at one pitch,
or gliding from the first of two pitches to the second; a chord is several
tones, each from its own start. Or a noise, for what is struck rather than
rung (the shutter's clicks): white noise, the same on every run (xorshift32
from a seed of the tone's place in its sound), through a band-pass at the
pitch (the RBJ cookbook's, 0 dB at its peak, Q NOISE_Q), the band gliding as
a tone's pitch does, scaled so its loudest sample is the peak as a tone's
is. Each rises in min(4 ms, a quarter of its
length) to its peak and falls exponentially from there to 1/10000 of full
scale at its end - the envelope the mock kit's ZK.sound gave the design lab.
A tone with a sixth number swells instead, as a breath does: over that many
ms it rises to its peak on half a cosine, and over the rest it falls to
silence on the other half, so it starts and ends with no click.
A glide runs from the first pitch to the second in log frequency over the
first third of the tone, with a quadratic ease-out, and holds the second
after: a tone is loudest at its start, so that is where its pitch has to move
to be heard moving, as a struck bar or a drop settles on its note.

The files are what the launcher plays (src/uisound.c): 48 kHz, the rate the
system's mixed output runs at, so nothing resamples them; 16-bit; one channel,
which the launcher sends to both. A sound is as long as its last tone.

--check renders every sound again and compares it with the file sample for
sample, allowing one step either way, since libm's sin need not round alike
on every machine.
"""
import base64
import io
import json
import math
import os
import struct
import sys
import wave

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import designdef  # noqa: E402

RATE = 48000
OUT = os.path.join(ROOT, "design", "sounds")
TOP_HZ = 20000.0
FLOOR = 1e-4
NOISE_Q = 1.2


def noise_seed(i):
    """The noise's seed for a sound's tone `i`: never 0, which xorshift keeps."""
    return ((i + 1) * 0x9E3779B9) & 0xFFFFFFFF or 1


def noise(n, f0, f1, seed, rate):
    """`n` samples of band-passed white noise, its loudest 1. The band's
    middle glides from f0 to f1 as a tone's pitch does. kit.js's ZK.sound
    makes the same, from the same seed."""
    x, out = seed, []
    x1 = x2 = y1 = y2 = 0.0
    for i in range(n):
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        v = x / 4294967296.0 * 2.0 - 1.0
        u = min(1.0, 3.0 * i / n)
        f = f0 * (f1 / f0) ** (1 - (1 - u) ** 2)
        w = 2 * math.pi * f / rate
        alpha = math.sin(w) / (2 * NOISE_Q)
        a0 = 1 + alpha
        y = (alpha * v - alpha * x2 + 2 * math.cos(w) * y1 - (1 - alpha) * y2) / a0
        x2, x1 = x1, v
        y2, y1 = y1, y
        out.append(y)
    top = max(abs(s) for s in out) or 1.0
    return [s / top for s in out]


def harmonics(shape, hz):
    """(multiple, amplitude) for a band-limited wave whose highest pitch is hz."""
    if shape == "sine":
        return [(1, 1.0)]
    out, k = [], 1
    while k * hz < TOP_HZ:
        if shape == "triangle":
            out.append((k, 8 / math.pi ** 2 * (-1) ** ((k - 1) // 2) / (k * k)))
        elif shape == "square":
            out.append((k, 4 / math.pi / k))
        else:
            raise SystemExit("unknown wave %r" % shape)
        k += 2
    return out


def render(tones, rate=RATE):
    """The sound's samples, as floats of full scale."""
    end = max(tone[4] + tone[2] for tone in tones)
    out = [0.0] * int(round(end * rate / 1000.0))
    for t, tone in enumerate(tones):
        shape, hz, ms, peak, at = tone[:5]
        swell = tone[5] * rate / 1000.0 if len(tone) > 5 else None
        f0, f1 = (float(hz), float(hz)) if isinstance(hz, (int, float)) else map(float, hz)
        first = int(round(at * rate / 1000.0))
        n = int(round(ms * rate / 1000.0))
        rise = min(4.0, ms / 4.0) * rate / 1000.0
        hiss = noise(n, f0, f1, noise_seed(t), rate) if shape == "noise" else None
        parts = [] if hiss else harmonics(shape, max(f0, f1))
        phase = [0.0] * len(parts)
        for i in range(n):
            u = min(1.0, 3.0 * i / n)
            f = f0 * (f1 / f0) ** (1 - (1 - u) ** 2)
            if swell is not None:
                env = (peak * (0.5 - 0.5 * math.cos(math.pi * i / swell)) if i < swell
                       else peak * (0.5 + 0.5 * math.cos(math.pi * (i - swell) / (n - swell))))
            elif i < rise:
                env = peak * i / rise
            else:
                env = peak * (FLOOR / peak) ** ((i - rise) / (n - rise))
            s = hiss[i] if hiss else 0.0
            for j, (k, a) in enumerate(parts):
                s += a * math.sin(phase[j])
                phase[j] += 2 * math.pi * k * f / rate
            if first + i < len(out):
                out[first + i] += env * s
    return out


def pcm(samples):
    return [max(-32768, min(32767, int(round(s * 32767)))) for s in samples]


def wav_bytes(samples):
    buf = io.BytesIO()
    w = wave.open(buf, "wb")
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(RATE)
    w.writeframes(struct.pack("<%dh" % len(samples), *samples))
    w.close()
    return buf.getvalue()


def read_wav(path):
    w = wave.open(path, "rb")
    try:
        if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, RATE):
            return None
        raw = w.readframes(w.getnframes())
    finally:
        w.close()
    return list(struct.unpack("<%dh" % (len(raw) // 2), raw))


def files():
    """(path under design/sounds, tones) for every sound of every voice."""
    for vid, _, tones in designdef.VOICES:
        for name, _ in designdef.SOUNDS:
            yield os.path.join(vid, name + ".wav"), tones[name]


def write():
    for rel, tones in files():
        path = os.path.join(OUT, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        data = wav_bytes(pcm(render(tones)))
        with open(path, "wb") as f:
            f.write(data)
        print("wrote", os.path.relpath(path, ROOT), len(data), "bytes")


def check():
    bad, want_files = [], set()
    for rel, tones in files():
        want_files.add(rel)
        path = os.path.join(OUT, rel)
        want = pcm(render(tones))
        have = read_wav(path) if os.path.exists(path) else None
        if have is None:
            bad.append("%s: missing, or not 48 kHz 16-bit mono" % rel)
        elif len(have) != len(want):
            bad.append("%s: %d samples, want %d" % (rel, len(have), len(want)))
        elif any(abs(a - b) > 1 for a, b in zip(have, want)):
            bad.append("%s: not what design/tools/designdef.py's tones make" % rel)
    # A dotfile is the host's (a .DS_Store a Finder window leaves), not a
    # sound: mk/payload.sh ships only the WAVs, and this looks past it too.
    have_files = set()
    for d, ds, fs in os.walk(OUT):
        ds[:] = [x for x in ds if not x.startswith(".")]
        have_files |= {os.path.relpath(os.path.join(d, f), OUT) for f in fs if not f.startswith(".")}
    bad += ["%s: no such sound in design/tools/designdef.py" % e for e in sorted(have_files - want_files)]
    if bad:
        for b in bad:
            print("check-sounds: design/sounds/" + b, file=sys.stderr)
        print("check-sounds: run `make sounds`", file=sys.stderr)
        return 1
    print("check-sounds: %d sounds in %d voices match design/tools/designdef.py"
          % (len(want_files), len(designdef.VOICES)))
    return 0


def lab(path):
    voices, tones = {}, {}
    for vid, _, ts in designdef.VOICES:
        voices[vid] = {}
        tones[vid] = {}
        for name, _ in designdef.SOUNDS:
            data = wav_bytes(pcm(render(ts[name])))
            voices[vid][name] = "data:audio/wav;base64," + base64.b64encode(data).decode()
            tones[vid][name] = [[t[0], list(t[1]) if isinstance(t[1], tuple) else t[1]] + list(t[2:])
                                for t in ts[name]]
    with open(path, "w") as f:
        f.write("/* Generated by design/tools/gensounds.py --lab: every voice's sounds, as WAVs. */\n")
        f.write("window.ZK_SOUNDLAB = %s;\n" % json.dumps({"rate": RATE, "voices": voices, "tones": tones}))
    print("wrote", os.path.relpath(path, ROOT), os.path.getsize(path), "bytes")


def main(argv):
    if argv == ["--check"]:
        return check()
    if len(argv) == 2 and argv[0] == "--lab":
        lab(argv[1])
        return 0
    if argv:
        raise SystemExit(__doc__)
    write()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
