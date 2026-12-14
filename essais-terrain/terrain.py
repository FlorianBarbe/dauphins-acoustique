"""Orchestre le banc audio ALSA et la Nano ESP32."""
import argparse
from datetime import datetime
import json
from pathlib import Path
from queue import Queue
import re
import shutil
import signal
import subprocess
import threading
import time
import wave

import lecture_dma as dma

ROOT = Path(__file__).resolve().parent.parent


def capture(args):
    port = args.port or dma.detect()
    if not Path(port).exists():
        raise ValueError(f"Port introuvable : {port}")
    position = re.sub(r"[^\w-]+", "-", args.position).strip("-")
    if not position:
        raise ValueError("Indique une position identifiable.")
    folder = args.out / f"{datetime.now():%Y%m%d_%H%M%S_%f}_{position}"
    folder.mkdir(parents=True)
    metadata = dict(position=args.position, port=port, micro=args.micro,
                    hydromoth=args.hydromoth, duration_s=args.seconds,
                    created_unix_ns=time.time_ns(), status="incomplete",
                    hydromoth_mode="alsa" if args.hydromoth else "autonome",
                    hydromoth_file=str(args.hydromoth_wav) if args.hydromoth_wav else None,
                    emission="TestDeuxPiezosV3 : salves automatiques à 6,5 et 40 kHz")
    manifest = folder / "essai.json"

    def save():
        manifest.write_text(json.dumps(metadata, ensure_ascii=False, indent=2) + "\n")

    save()
    print(f"Essai : {folder.resolve()}", flush=True)
    command = [str(args.audio_bin.resolve()), "--source", f"micro={args.micro}",
               "--duration", str(args.seconds + 8), "--out", str(folder / "audio")]
    labels = ["micro"]
    if args.hydromoth:
        command += ["--source", f"hydromoth={args.hydromoth}"]
        labels.append("hydromoth")
    stop = threading.Event()
    updates, errors = Queue(), Queue()
    worker = None
    audio = subprocess.Popen(command, start_new_session=True)
    try:
        deadline = time.monotonic() + 6
        while not all(any(p.stat().st_size > 44 for p in (folder / "audio").glob(f"*/{label}.wav"))
                      for label in labels):
            if audio.poll() is not None or time.monotonic() >= deadline:
                raise RuntimeError("Entrées audio non prêtes. Consulte dauphins-live --list et les messages ALSA.")
            time.sleep(0.05)
        # Les entrées ALSA enregistrent déjà quand le récepteur DMA envoie G.
        metadata["dma_launch_unix_ns"] = time.time_ns()
        worker = threading.Thread(target=dma.receive,
                                  args=(argparse.Namespace(port=port, seconds=args.seconds),
                                        folder, stop, updates, errors))
        worker.start()
        deadline = time.monotonic() + args.seconds + 6
        while worker.is_alive():
            if audio.poll() is not None or time.monotonic() >= deadline:
                raise RuntimeError("Arrêt prématuré de l’audio ou délai DMA dépassé.")
            while not updates.empty():
                updates.get_nowait()
            worker.join(0.1)
        if not errors.empty():
            raise RuntimeError(errors.get())
        with wave.open(str(folder / "piezo.wav")) as wav:
            if wav.getnframes() < (args.seconds - 0.1) * wav.getframerate():
                raise RuntimeError("Enregistrement piézo trop court.")
        if args.hydromoth_wav:
            shutil.copy2(args.hydromoth_wav, folder / "hydromoth_autonome.wav")
        metadata["status"] = "captured"
    finally:
        stop.set()
        if worker:
            worker.join()
        if audio.poll() is None:
            audio.send_signal(signal.SIGINT)
        try:
            metadata["audio_exit"] = audio.wait(timeout=45)
        except subprocess.TimeoutExpired:
            audio.terminate()
            audio.wait(timeout=5)
            metadata["audio_exit"] = audio.returncode
        if metadata["audio_exit"]:
            metadata["status"] = "incomplete"
        save()
    if metadata["status"] != "captured":
        raise RuntimeError("Capture incomplète. Les fichiers partiels sont conservés.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--position", required=True)
    parser.add_argument("--seconds", type=float, default=15)
    parser.add_argument("--port")
    parser.add_argument("--micro", default="plughw:CARD=sofhdadsp,DEV=6@48000")
    hydro = parser.add_mutually_exclusive_group(required=True)
    hydro.add_argument("--hydromoth", help="Entrée ALSA, au format périphérique@Hz")
    hydro.add_argument("--hydromoth-wav", type=Path, help="WAV autonome déjà enregistré")
    hydro.add_argument("--hydromoth-autonome", action="store_true",
                       help="Démarrer l’HydroMoth séparément et déposer son WAV après l’essai")
    parser.add_argument("--audio-bin", type=Path, default=ROOT / "build/dauphins-live")
    parser.add_argument("--out", type=Path, default=ROOT / "captures/terrain")
    args = parser.parse_args()
    if not 11 <= args.seconds <= 600:
        parser.error("--seconds doit être compris entre 11 et 600 pour couvrir les salves.")
    if args.hydromoth_wav and not args.hydromoth_wav.is_file():
        parser.error("WAV HydroMoth introuvable.")
    try:
        capture(args)
    except (ValueError, RuntimeError, OSError, wave.Error) as exc:
        parser.exit(1, f"Erreur : {exc}\n")
    except KeyboardInterrupt:
        parser.exit(130, "Essai interrompu. Les fichiers partiels sont conservés.\n")


if __name__ == "__main__":
    main()
