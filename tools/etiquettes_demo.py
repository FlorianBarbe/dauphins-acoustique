"""Construit un seul lot de démonstration à partir du train reconnu et du témoin."""
import argparse
import csv
from pathlib import Path
import random


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("captures", type=Path, help="Dossier captures/01-12")
    args = parser.parse_args()
    root = args.captures.resolve()
    positive = root / "2026-12-01_11h42m29s_102+0100/hydromoth"
    negative = root / "2026-12-01_11h57m04s_424+0100/hydromoth"
    for folder, label in ((positive, "clic"), (negative, "bruit")):
        wav, = folder.glob("*.wav")
        with (folder / "analyses/click_candidates.csv").open() as source:
            times = [float(row["time_s"]) for row in csv.DictReader(source)]
        if label == "clic":
            times = [t for t in times if 62.60 <= t <= 62.96]
        else:
            # Ajoute du fond continu aux transitoires relevés dans le témoin.
            times += random.Random(42).sample([i / 10 for i in range(10, 450)], 45)
        for t in times:
            if t > .002:
                print(f"{label}\t{t:.8f}\t{wav}")


if __name__ == "__main__":
    main()
