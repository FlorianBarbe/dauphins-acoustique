"""Recherche un écho par corrélation normalisée dans une fenêtre choisie."""
import argparse
import json
from pathlib import Path
import wave

import numpy as np


def read_window(path, start_us, length_us):
    with wave.open(str(path)) as wav:
        if wav.getnchannels() != 1 or wav.getsampwidth() != 2:
            raise ValueError("Il faut un WAV mono PCM 16 bits.")
        rate = wav.getframerate()
        start = round(start_us * rate / 1e6)
        count = round(length_us * rate / 1e6)
        if start < 0 or count < 4 or start + count > wav.getnframes():
            raise ValueError("Fenêtre hors du WAV ou trop courte.")
        wav.setpos(start)
        return rate, np.frombuffer(wav.readframes(count), "<i2").astype(float)


def estimate(path, t0, template_us, minimum, maximum, velocity):
    if not (0 <= t0 and 0 < template_us and template_us <= minimum < maximum and velocity > 0):
        raise ValueError("Vérifie les temps, la fenêtre et la célérité.")
    rate, reference = read_window(path, t0, template_us)
    n = len(reference)
    origin = round(t0 * rate / 1e6)
    first = int(np.ceil(minimum * rate / 1e6))
    last = int(np.floor(maximum * rate / 1e6))
    if last - first < 2:
        raise ValueError("Fenêtre de recherche trop étroite.")
    _, received = read_window(path, (origin + first) * 1e6 / rate,
                              (last - first + n) * 1e6 / rate)
    if any(np.any((x <= -32768) | (x >= 32767)) for x in (reference, received)):
        raise ValueError("Saturation dans une fenêtre sélectionnée.")
    reference -= reference.mean()
    norm = np.linalg.norm(reference)
    if norm == 0:
        raise ValueError("Référence sans signal.")
    windows = np.lib.stride_tricks.sliding_window_view(received, n)
    denominator = norm * np.sqrt(n * windows.var(axis=-1))
    score = np.divide(np.abs(np.correlate(received, reference, "valid")), denominator,
                      out=np.zeros(len(windows)), where=denominator > 0)
    peak = int(np.argmax(score))
    others = score.copy()
    others[max(0, peak-1):peak+2] = 0
    runner_up = float(others.max())
    dt = (first + peak) / rate
    accepted = bool(0 < peak < len(score)-1 and score[peak] >= 0.6
                    and runner_up < score[peak] * 0.9)
    return dict(delay_us=dt * 1e6, correlation=float(score[peak]),
                second_score=runner_up, accepted=accepted,
                nominal_sample_step_mm=500 * velocity / rate,
                thickness_mm=500 * velocity * dt if accepted else None)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wav", type=Path)
    parser.add_argument("--t0-us", required=True, type=float, help="Début du motif de référence")
    parser.add_argument("--motif-us", required=True, type=float)
    parser.add_argument("--min-us", required=True, type=float, help="Retard minimal")
    parser.add_argument("--max-us", required=True, type=float, help="Retard maximal")
    parser.add_argument("--c", required=True, type=float, help="Célérité longitudinale en m/s")
    args = parser.parse_args()
    try:
        result = estimate(args.wav, args.t0_us, args.motif_us, args.min_us, args.max_us, args.c)
    except (ValueError, OSError, wave.Error) as exc:
        parser.exit(1, f"Erreur : {exc}\n")
    print(json.dumps(result, indent=2))
    return 0 if result["accepted"] else 2


if __name__ == "__main__":
    raise SystemExit(main())
