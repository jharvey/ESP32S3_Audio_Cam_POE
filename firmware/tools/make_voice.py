#!/usr/bin/env python3
"""Makes src/core/VoiceClips.h: the built-in spoken emergency messages, from Piper TTS WAV files.

The audio is made with Piper (https://github.com/OHF-Voice/piper1-gpl, run on a build machine, not shipped) and the
voice en_US-kristin-medium, trained on LibriVox recordings (public domain), so the clips themselves carry no licence
terms. To remake them:

    pip install piper-tts scipy
    python -m piper.download_voices en_US-kristin-medium
    P="piper -m en_US-kristin-medium.onnx --length-scale 1.15 --sentence-silence 0.35"
    echo "Lockdown. Lockdown." | $P -f lockdown.wav
    echo "Still in lockdown. Going silent." | $P -f silent.wav
    python make_voice.py lockdown.wav silent.wav > ../src/core/VoiceClips.h

Each clip: silence trimmed, resampled to 16 kHz, peak at 70 % of full scale, stored as 8-bit mu-law (G.711).
"""
import sys
import wave

import numpy as np
from scipy.signal import resample_poly

NAMES = ["kVoiceLockdown", "kVoiceGoingSilent"]
TEXT = ["Lockdown. Lockdown.", "Still in lockdown. Going silent."]


def load(path):
    with wave.open(path, "rb") as w:
        assert w.getnchannels() == 1 and w.getsampwidth() == 2, path
        rate = w.getframerate()
        x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").astype(np.float64) / 32768.0
    if rate != 16000:
        from math import gcd
        g = gcd(16000, rate)
        x = resample_poly(x, 16000 // g, rate // g)
    # trim leading/trailing quiet (below 1 % of the peak), keep 30 ms either side
    thr = 0.01 * np.max(np.abs(x))
    idx = np.nonzero(np.abs(x) > thr)[0]
    a, b = max(0, idx[0] - 480), min(len(x), idx[-1] + 480)
    x = x[a:b]
    x = x * (0.70 / np.max(np.abs(x)))
    n = len(x)
    ramp = np.minimum(1.0, np.minimum(np.arange(n), np.arange(n)[::-1]) / 160.0)  # 10 ms fades
    return x * ramp


def mulaw(x):
    """G.711 mu-law encode, float in [-1, 1] -> uint8 (the standard bit-inverted form)."""
    s = np.clip(np.round(x * 32767), -32767, 32767).astype(np.int32)
    out = np.empty(len(s), dtype=np.uint8)
    for i, v in enumerate(s):
        sign = 0x80 if v < 0 else 0
        v = min(abs(int(v)), 32635) + 0x84
        exp = 7
        mask = 0x4000
        while exp > 0 and not (v & mask):
            exp -= 1
            mask >>= 1
        man = (v >> (exp + 3)) & 0x0F
        out[i] = ~(sign | (exp << 4) | man) & 0xFF
    return out


def main():
    print("// Made by tools/make_voice.py from Piper TTS (voice en_US-kristin-medium, public-domain LibriVox data).")
    print("// Do not edit: remake with the tool. 16 kHz, 8-bit mu-law (G.711).")
    print("#pragma once")
    print("#include <cstddef>")
    print("#include <cstdint>\n")
    print("namespace ic {\n")
    for path, name, text in zip(sys.argv[1:], NAMES, TEXT):
        b = mulaw(load(path))
        print('// "%s" (%.2f s)' % (text, len(b) / 16000))
        print("constexpr size_t %sLen = %d;" % (name, len(b)))
        print("static const uint8_t %s[%sLen] = {" % (name, name))
        for i in range(0, len(b), 24):
            print("    " + ",".join("0x%02x" % v for v in b[i:i + 24]) + ",")
        print("};\n")
    print("}  // namespace ic")


if __name__ == "__main__":
    main()
