"""Construit des manifestes CNN par prise source, sans dupliquer les WAV."""
import argparse
from collections import Counter
import csv
from pathlib import Path
import wave

import numpy as np

RATE = 384_000
HALF_WINDOW = 256
SOURCES = ("", "nouveaux-trains", "balayage-integral")
VALIDATION = {"2026-12-01_11h38m46s_595+0100", "2026-12-01_11h23m43s_870+0100"}
TEST = {"2026-12-01_11h49m26s_410+0100", "20261201-100730"}
CONTROL = "2026-12-01_11h57m04s_424+0100"


def split(prise):
    if prise in TEST:
        return "test"
    if prise in VALIDATION:
        return "validation"
    return "train"


def source_wav(root, prise):
    folder = root / prise
    wavs = list((folder / "hydromoth").glob("*.wav")) + list(folder.glob("hydromoth*.wav"))
    if len(wavs) != 1:
        raise ValueError(f"WAV HydroMoth unique attendu dans {folder}")
    return wavs[0]


def check_wav(handle):
    if (handle.getframerate(), handle.getnchannels(), handle.getsampwidth()) != (RATE, 1, 2):
        raise ValueError("Format requis : WAV mono PCM 16 bits, 384 kHz")


def centers(handle, a, b, label):
    # Repère les maxima de pente dans l'intervalle marqué par l'utilisateur.
    # Les centres sont automatiques ; l'étiquette vient du passage entier.
    start = max(HALF_WINDOW, round(a * RATE))
    stop = min(handle.getnframes() - HALF_WINDOW, round(b * RATE) + 1)
    if stop <= start:
        return []
    handle.setpos(start - HALF_WINDOW)
    pcm = np.frombuffer(handle.readframes(stop - start + 2 * HALF_WINDOW), "<i2")
    slope = np.abs(np.diff(pcm.astype(np.int32)))
    region = slope[HALF_WINDOW - 1:HALF_WINDOW - 1 + stop - start]
    if not len(region):
        return []
    width = RATE // 250
    split_points = np.flatnonzero(region >= max(1, np.median(region) * 4))
    groups = np.split(split_points, np.flatnonzero(np.diff(split_points) >= width) + 1)
    accepted = []
    for group in groups:
        if not len(group):
            continue
        i = int(group[np.argmax(region[group])])
        frame = pcm[i:i + 2 * HALF_WINDOW]
        if len(frame) == 2 * HALF_WINDOW and not np.any((frame == -32768) | (frame == 32767)):
            accepted.append(start + i)
    if not accepted and label == "bruit":
        # Un bruit annoté peut être stationnaire ou saturé sur ses crêtes.
        # Garde une fenêtre propre dans l'intervalle si elle existe.
        for i in np.argsort(region)[::-1]:
            frame = pcm[i:i + 2 * HALF_WINDOW]
            if len(frame) == 2 * HALF_WINDOW and not np.any((frame == -32768) | (frame == 32767)):
                accepted.append(start + int(i))
                break
    return accepted


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path)
    parser.add_argument("sortie", type=Path)
    args = parser.parse_args()
    root = args.captures.resolve()
    out = args.sortie
    tri = root / "tri-clics-2026-12-01"
    output = {lot: {} for lot in ("train", "validation", "test")}
    passages = []
    for group in SOURCES:
        with (tri / group / "annotations_utilisateur.csv").open() as f:
            annotations = list(csv.DictReader(f))
        for row in annotations:
            label = row["etiquette"]
            if label not in {"clic", "bruit", "incertain", "exclu"}:
                raise ValueError(f"Étiquette inconnue : {label}")
            lot = split(row["prise"]) if label in ("clic", "bruit") else "hors_modele"
            wav = source_wav(root, row["prise"])
            selected = []
            if lot != "hors_modele":
                with wave.open(str(wav)) as handle:
                    check_wav(handle)
                    selected = centers(handle, float(row["debut_s"]), float(row["fin_s"]), label)
                for i in selected:
                    # Déduplique les mêmes centres si deux sélections se recouvrent.
                    existing = output[lot].setdefault((wav, i), label)
                    if existing != label:
                        raise ValueError(f"Étiquettes contradictoires : {wav}, échantillon {i}")
            passages.append(dict(dossier=group or "premier-tri", **row, lot=lot,
                                 wav_source=str(wav), centres=len(selected)))
    # Bruit continu du témoin : les 15 premières et dernières secondes sont exclues.
    # Jamais ajouté aux lots de validation ou de test.
    wav = source_wav(root, CONTROL)
    with wave.open(str(wav)) as handle:
        check_wav(handle)
        for i in range(15 * RATE + HALF_WINDOW, handle.getnframes() - 15 * RATE - HALF_WINDOW, RATE // 5):
            handle.setpos(i - HALF_WINDOW)
            frame = np.frombuffer(handle.readframes(2 * HALF_WINDOW), "<i2")
            if not np.any((frame == -32768) | (frame == 32767)):
                output["train"][(wav, i)] = "bruit"
    source_sets = [{wav for wav, _ in entries} for entries in output.values()]
    assert all(not a & b for i, a in enumerate(source_sets) for b in source_sets[i+1:])
    for lot, entries in output.items():
        if set(entries.values()) != {"clic", "bruit"}:
            raise ValueError(f"Les deux classes sont requises dans {lot}")
    missing = [row["extrait"] for row in passages if row["lot"] != "hors_modele" and not row["centres"]]
    if missing:
        print("Passages sans fenêtre admissible :", ", ".join(missing))
    out.mkdir(parents=True, exist_ok=True)
    with (out / "passages.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(passages[0]))
        writer.writeheader()
        writer.writerows(passages)
    for lot, entries in output.items():
        with (out / f"{lot}.tsv").open("w") as f:
            f.write("# etiquette\tcentre_s\twav_source\n")
            for (wav, i), label in sorted(entries.items()):
                f.write(f"{label}\t{i / RATE:.9f}\t{wav}\n")
        print(lot, dict(Counter(entries.values())), "prises", len({wav for wav, _ in entries}))


if __name__ == "__main__":
    main()
