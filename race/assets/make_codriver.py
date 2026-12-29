#!/usr/bin/env python3
"""The co-driver's voice: race/assets/codriver.voice, every phrase a pace note is made of (race/sim/PaceNotes.cpp words()), spoken by
Kokoro (a neural voice, run by sherpa-onnx through speak.cpp; THIRDPARTY.md) and put through a crash helmet's intercom. The
file is shipped, so only whoever changes a phrase needs them: ../number_please/tools/fetch_tts.sh --kokoro downloads both.
    make_codriver.py [voice 0..52: 20 to 23 are British women, 24 to 27 British men]
The file: "ESVOICE1", the sample rate, how many phrases, a line each (first sample, samples, words), then 8-bit mu-law."""
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from scipy.signal import butter, resample_poly, sosfiltfilt

HERE = os.path.dirname(os.path.abspath(__file__))
TTS = os.environ.get("ES_TTS", os.path.join(HERE, "../../../number_please/external/tts"))
SPEAKER = 26  # "bm_george", a British man, the steadiest of the four tried
QUICK = 1.25  # times the voice's own pace: notes are read briskly (a prior)
RATE = 16000  # Hz, of the file: the intercom passes nothing above 5,000
LOW, HIGH = 300.0, 5000.0  # what headset microphones are sold as passing: 300 to 5,000 Hz (an aviation one) or 8,000 (a rally one)
LEVEL = 0.17  # RMS of the spoken part, all phrases alike: some 6 dB over the rally car in its own band, 500 to 4,000 Hz (a prior)

SPOKEN = {1: "one", 2: "two", 3: "three", 4: "four", 5: "five", 6: "six"}
GAPS = [30, 40, 50, 60, 70, 80, 90, 100, 120, 150, 200, 250, 300, 400, 500]
OBSTACLES = ["whoops", "axle twister", "climb", "rocks", "gullies", "step", "sand", "mud", "ford", "deep ford", "deep bog"]


def phrases():
    """what the game calls it -> what is said"""
    out = {"into": "into", "crest": "crest", "jump": "jump", "finish": "finish", "lean left": "lean left", "lean right": "lean right"}
    for side in ("left", "right"):
        out["hairpin " + side] = "hairpin " + side
        for g in range(1, 7):
            for long in ("", " long"):
                for after in ("", ", tightens", ", opens", ", tightens, opens"):
                    out[f"{side} {g}{long}{after}"] = f"{side} {SPOKEN[g]}{long}{after.replace(',', '')}"
    for o in OBSTACLES:
        for keep in ("", ", keep left", ", keep right"):
            out[o + keep] = o + keep.replace(",", "")
    for g in GAPS:
        out[str(g)] = str(g) if g < 100 else {100: "one hundred", 120: "one twenty", 150: "one fifty", 200: "two hundred", 250: "two fifty",
                                             300: "three hundred", 400: "four hundred", 500: "five hundred"}[g]
    return out


def speaker(voice, engine="kokoro", quick=QUICK):
    lib = os.path.join(os.path.abspath(TTS), "sherpa-onnx")
    exe = os.path.join(tempfile.mkdtemp(), "speak")
    subprocess.run(["g++", "-O1", "-w", "-std=c++17", os.path.join(HERE, "speak.cpp"), f"-I{lib}/include", f"-L{lib}/lib", "-lsherpa-onnx-c-api", "-lonnxruntime",
                    f"-Wl,-rpath,{lib}/lib", "-o", exe], check=True)
    p = subprocess.Popen([exe, os.path.abspath(TTS), engine], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)

    def say(text):
        p.stdin.write(f"{voice} {quick} {text[0].upper()}{text[1:]}.\n".encode())
        p.stdin.flush()
        rate, n = struct.unpack("<ii", p.stdout.read(8))
        x = np.frombuffer(p.stdout.read(4 * n), np.float32).astype(float)
        return resample_poly(x, RATE, rate), RATE
    return say


def through_the_intercom(x, rate):
    pad = np.zeros(rate // 20)
    x = sosfiltfilt(butter(2, [LOW, HIGH], "bandpass", fs=rate, output="sos"), np.concatenate([pad, x, pad]))
    loud = np.sqrt(np.convolve(x * x, np.ones(rate // 50) / (rate // 50), "same"))
    on = np.nonzero(loud > 0.02 * loud.max())[0]
    x, loud = x[on[0]:on[-1] + 1], loud[on[0]:on[-1] + 1]
    x = np.tanh(1.2 * x * LEVEL / np.sqrt(np.mean(x[loud > 0.2 * loud.max()] ** 2)) / 0.65) * 0.65  # (its amplifier's limits)
    n = rate // 200
    x[:n] *= np.linspace(0, 1, n)
    x[-n:] *= np.linspace(1, 0, n)
    return x


def mu_law(x):
    return np.round((np.sign(x) * np.log1p(255 * np.abs(np.clip(x, -1, 1))) / np.log(256) + 1) * 127.5).astype(np.uint8)


def main():
    say = speaker(int(sys.argv[1]) if len(sys.argv) > 1 else SPEAKER)
    index, data, at, rate = [], [], 0, 0
    for name, text in phrases().items():
        x, rate = say(text)
        x = through_the_intercom(x, rate)
        index.append(f"{at} {len(x)} {name}\n")
        data.append(mu_law(x))
        at += len(x)
    path = os.path.join(HERE, "codriver.voice")
    with open(path, "wb") as f:
        f.write(f"ESVOICE1\n{rate}\n{len(index)}\n".encode() + "".join(index).encode() + b"".join(d.tobytes() for d in data))
    print(f"{len(index)} phrases, {at / rate:.0f} s, {os.path.getsize(path) / 1e6:.2f} MB")


if __name__ == "__main__":
    main()
