#!/usr/bin/env python3
"""Vérifie le détecteur sur des impulsions synthétiques avec fréquence et instants connus."""
import csv
import math
import random
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

exe = sys.argv[1]


def check(root, rate, frequency, times, low, high, duration):
    wav_path = root / f"clicks-{rate}.wav"
    rng = random.Random(rate)
    with wave.open(str(wav_path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        values = []
        for i in range(round(duration * rate)):
            t = i / rate
            width = 0.00015 if rate == 48000 else 0.00006
            burst = sum(
                11000 * math.exp(-0.5 * ((t - at) / width) ** 2)
                * math.sin(2 * math.pi * frequency * (t - at))
                for at in times
            )
            voice = 1000 * math.sin(2 * math.pi * 1000 * t)
            x = max(-32768, min(32767, round(voice + rng.gauss(0, 50) + burst)))
            values.append(struct.pack("<h", x))
        wav.writeframes(b"".join(values))
    out = root / f"analysis-{rate}"
    subprocess.run(
        [exe, "--analyze", str(wav_path), "--out", str(out),
         "--detect-clicks", "--click-low-hz", str(low), "--click-high-hz", str(high)],
        check=True, capture_output=True, text=True,
    )
    with (out / "click_candidates.csv").open() as file:
        rows = list(csv.DictReader(file))
    assert len(rows) == len(times), rows
    for row, expected in zip(rows, times):
        assert abs(float(row["time_s"]) - expected) < 0.002, row
        assert float(row["excess_db"]) >= 12
    with wave.open(str(out / "impulses.wav"), "rb") as wav:
        assert wav.getframerate() == rate
        assert wav.getnframes() == round(duration * rate)
        data = wav.readframes(wav.getnframes())
    nonzero = [
        i for i, (sample,) in enumerate(struct.iter_unpack("<h", data)) if sample
    ]
    assert nonzero == [int(row["sample_index"]) for row in rows]


with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    check(root, 48000, 12000, (0.2, 0.45, 0.7), 5000, 20000, 1.0)
    check(root, 384000, 75000, (0.08, 0.14), 10000, 150000, 0.22)
