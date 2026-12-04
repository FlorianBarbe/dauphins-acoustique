#!/usr/bin/env python3
"""Crée 1 s de sinus 8 kHz en PCM mono 48 kHz pour valider l'analyse hors ligne."""
import math
import struct
import sys
import wave

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/dauphins-test.wav"
with wave.open(path, "wb") as wav:
    wav.setnchannels(1)
    wav.setsampwidth(2)
    wav.setframerate(48000)
    wav.writeframes(b"".join(
        struct.pack("<h", round(12000 * math.sin(2 * math.pi * 8000 * i / 48000)))
        for i in range(48000)
    ))
print(path)
