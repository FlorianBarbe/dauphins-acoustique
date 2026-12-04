"""Affiche les détections d'une capture. Sans argument : dernière voie analysée."""
import argparse
import csv
import re
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, lfilter, sosfilt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", nargs="?", type=Path, help="dossier contenant click_candidates.csv")
    parser.add_argument("--wav", type=Path, help="WAV brut pour une analyse hors session")
    parser.add_argument("--save", type=Path, help="enregistrer la vue en PNG")
    args = parser.parse_args()
    folder = args.folder
    if folder is None:
        files = sorted(Path("captures").glob("*/*/click_candidates.csv"))
        if not files:
            parser.error("Aucune capture analysée dans captures/. Lancez une capture avec --detect-clicks.")
        folder = files[-1].parent
    source = args.wav or folder.with_suffix(".wav")
    rate, pcm = wavfile.read(source, mmap=True)
    irate, impulses = wavfile.read(folder / "impulses.wav", mmap=True)
    if (pcm.ndim != 1 or pcm.dtype != np.int16 or impulses.shape != pcm.shape or irate != rate):
        parser.error("Le WAV source doit être le PCM mono 16 bits correspondant aux impulsions.")
    with (folder / "click_candidates.csv").open() as stream:
        rows = list(csv.DictReader(stream))
    peaks = np.array([int(row["sample_index"]) for row in rows], dtype=int)
    if not np.array_equal(peaks, np.flatnonzero(impulses)):
        parser.error("Les marqueurs du CSV et de impulses.wav diffèrent.")
    notes = (folder / "click_detector.txt").read_text()
    band = re.search(r"Bande de declenchement : ([\d.eE+-]+)\.\.([\d.eE+-]+) Hz", notes)
    if not band:
        parser.error("Bande de filtrage introuvable dans click_detector.txt")
    low, high = map(float, band.groups())
    # Même cascade causale de deux Butterworth d'ordre 2 que dans le détecteur.
    sos = np.vstack([butter(2, low, fs=rate, btype="highpass", output="sos"),
                     butter(2, high, fs=rate, btype="lowpass", output="sos")])
    span = max(12, round(rate * .003))
    box = max(2, int(rate * .00025 + .5))
    # Aperçu par extrêmes, sans perte des pics isolés au sous-échantillonnage.
    step = max(1, (len(pcm) + 1999) // 2000)
    segments = np.arange(0, len(pcm), step)
    lo = np.empty(len(segments))
    hi = np.empty(len(segments))
    state = np.zeros((len(sos), 2))
    snippets = [None] * len(peaks)
    # Stocke seulement les extraits affichables et les extrêmes de la vue générale.
    for k in range(0, len(segments), 32):
        start = int(segments[k])
        stop = min(len(pcm), start + 32 * step)
        data, state = sosfilt(sos, pcm[start:stop] / 32768., zi=state)
        starts = np.arange(0, len(data), step)
        lo[k:k+len(starts)] = np.minimum.reduceat(data, starts)
        hi[k:k+len(starts)] = np.maximum.reduceat(data, starts)
        first, last = np.searchsorted(peaks, [start-span, stop+span+box])
        for j in range(first, last):
            a = max(0, peaks[j]-span-box)
            b = min(len(pcm), peaks[j]+span+1)
            if snippets[j] is None:
                snippets[j] = np.empty(b-a)
            left, right = max(a, start), min(b, stop)
            if left < right:
                snippets[j][left-a:right-a] = data[left-start:right-start]

    fig, axes = plt.subplots(3, 1, figsize=(11, 7), constrained_layout=True,
                             gridspec_kw={"height_ratios": [2, .8, 2]})
    overview, train, zoom = axes
    fig.suptitle(f"{source.stem}  ·  {len(pcm)/rate:.2f} s  ·  {len(rows)} clics candidats")
    overview.vlines((segments+.5*step)/rate, lo, hi, color="#19748a", linewidth=.9)
    overview.set(ylabel="Amplitude / pleine échelle", title=f"Signal filtré entre {low/1000:g} et {high/1000:g} kHz")
    train.vlines(peaks/rate, 0, 1, color="#b74920", linewidth=1.3)
    train.set(xlabel="Temps depuis le début (s)", ylabel="Impulsion", yticks=[0, 1], ylim=(-.05, 1.05))
    for ax in (overview, train):
        ax.set_xlim(0, len(pcm)/rate)
    current = 0
    cursor = [ax.axvline(0, color="#bc8428", ls="--", visible=bool(rows)) for ax in (overview, train)]

    def show_event(index):
        nonlocal current
        zoom.clear()
        if not rows:
            zoom.text(.5, .5, "Aucun candidat avec ces réglages", ha="center", transform=zoom.transAxes)
            return
        current = index % len(rows)
        p = peaks[current]
        data = snippets[current]
        left = max(0, p-span-box)
        rms = np.sqrt(np.maximum(0, lfilter(np.ones(box)/box, [1.], data**2)))
        cut = max(0, p-span-left)
        ms = (np.arange(cut, len(data)) + left - p) * 1000 / rate
        zoom.plot(ms, data[cut:], color="#19748a", lw=1, label="Signal filtré")
        zoom.plot(ms, rms[cut:], color="#ac491b", lw=1.5, label="Racine de l’énergie moyenne (0,25 ms)")
        zoom.axvline(0, color="#444", ls="--", lw=.8)
        row = rows[current]
        zoom.set(xlabel="Temps autour du pic (ms)", ylabel="Amplitude / pleine échelle",
                 title=f"Candidat {current+1}/{len(rows)}  ·  {p/rate:.5f} s  ·  +{float(row['excess_db']):.1f} dB au-dessus du fond  ·  durée {float(row['duration_ms']):.2f} ms")
        zoom.legend(loc="upper right", fontsize=8)
        for line in cursor:
            line.set_xdata([p/rate, p/rate])
        fig.canvas.draw_idle()

    def select(event):
        if rows and event.inaxes in (overview, train) and event.xdata is not None:
            show_event(int(np.argmin(np.abs(peaks/rate-event.xdata))))

    def key(event):
        if rows and event.key in ("left", "right"):
            show_event(current + (1 if event.key == "right" else -1))

    show_event(0)
    fig.canvas.mpl_connect("button_press_event", select)
    fig.canvas.mpl_connect("key_press_event", key)
    if args.save:
        fig.savefig(args.save, dpi=150)
    else:
        print("Cliquez sur une impulsion pour examiner le candidat. Flèches gauche/droite pour parcourir.")
        plt.show()


if __name__ == "__main__":
    main()
