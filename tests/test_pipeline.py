#!/usr/bin/env python3
"""Teste la fréquence spectrale calculée et la séparation des sorties de capture."""
import csv
import math
import statistics
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

exe = sys.argv[1]
with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    wav_path = root / "tone.wav"
    with wave.open(str(wav_path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(48000)
        wav.writeframes(b"".join(
            struct.pack("<h", round(12000 * math.sin(2 * math.pi * 8000 * i / 48000)))
            for i in range(48000)
        ))
    out = root / "analysis"
    subprocess.run([exe, "--analyze", str(wav_path), "--out", str(out)], check=True)
    with (out / "spectral_peaks.csv").open() as file:
        peaks = [float(row["peak_hz"]) for row in csv.DictReader(file)]
    assert abs(statistics.median(peaks) - 8000) < 20, peaks
    with (out / "levels.csv").open() as file:
        levels = list(csv.DictReader(file))
    assert len(levels) == 10, len(levels)
    png = (out / "spectrogram.png").read_bytes()
    assert png[:8] == b"\x89PNG\r\n\x1a\n"
    assert struct.unpack(">II", png[16:24])[0] > 0

    # Le plugin ALSA null simule deux sources sans matériel.
    result = subprocess.run(
        [exe, "--source", "a=null@48000", "--source", "b=null@96000",
         "--duration", "0.2", "--out", str(root / "capture")],
        check=True, text=True, capture_output=True
    )
    assert "Resultats :" in result.stdout
    sessions = list((root / "capture").glob("*/session.csv"))
    assert len(sessions) == 1
    with sessions[0].open() as file:
        manifest = list(csv.DictReader(file))
    assert {row["source"] for row in manifest} == {"a", "b"}
    assert {row["requested_rate_hz"] for row in manifest} == {"48000", "96000"}
    for source in ("a", "b"):
        assert (sessions[0].parent / f"{source}.wav").is_file()
        assert (sessions[0].parent / source / "spectrogram.png").is_file()
