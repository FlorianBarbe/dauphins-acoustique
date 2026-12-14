"""Acquisition ADC 19 Click. Lancer avec --help pour les options."""
import argparse
import csv
from collections import deque
from datetime import datetime
from pathlib import Path
from queue import Empty, Queue
import struct
import threading
import time
import wave
import zlib

import numpy as np
import serial
from serial.tools import list_ports

N = 8192
FS = 500_000
HEADER = struct.Struct("<4sIqII")
SIZES = {b"DPND": HEADER.size + 2 + N//2 + 4,
         b"DPNE": HEADER.size + 2 + N + 4,
         b"DPN1": HEADER.size + N*3//2 + 4,
         b"DPN4": HEADER.size + 2 + N//2 + 4,
         b"DPN8": HEADER.size + 2 + N + 4}


def detect():
    devices = [p.device for p in list_ports.comports()
               if p.serial_number == "E8F60ABF5014" or (p.vid, p.pid) == (0x2341, 0x0070)]
    if len(devices) != 1:
        raise SystemExit("Vérifie la Nano et indique son port avec --port /dev/ttyACM0")
    return devices[0]


def unpack(frame):
    if frame[:4] in (b"DPND", b"DPNE"):
        initial = struct.unpack_from("<H", frame, HEADER.size)[0]
        if frame[:4] == b"DPND":
            packed = np.frombuffer(frame, np.uint8, N//2, HEADER.size+2)
            delta = np.empty(N, dtype=np.int16)
            delta[0::2] = packed >> 4
            delta[1::2] = packed & 15
            delta = (delta ^ 8) - 8
        else:
            delta = np.frombuffer(frame, np.int8, N, HEADER.size+2)
        codes = np.cumsum(delta, dtype=np.int32) + initial
        if codes.min() < 0 or codes.max() > 4095 or delta[0] != 0:
            raise RuntimeError("Bloc différentiel invalide")
        return codes.astype(np.uint16)
    if frame[:4] in (b"DPN4", b"DPN8"):
        low = struct.unpack_from("<H", frame, HEADER.size)[0]
        packed = np.frombuffer(frame, np.uint8, offset=HEADER.size+2)[:-4]
        if frame[:4] == b"DPN8":
            return packed.astype(np.uint16) + low
        result = np.empty(N, np.uint16)
        result[0::2] = packed >> 4
        result[1::2] = packed & 15
        return result + low
    values = np.frombuffer(frame, np.uint8, N*3//2, HEADER.size).astype(np.uint16)
    codes = np.empty(N, np.uint16)
    codes[0::2] = (values[0::3] << 4) | (values[1::3] >> 4)
    codes[1::2] = ((values[1::3] & 15) << 8) | values[2::3]
    return codes


def frames(port, stop, counters):
    buf = bytearray()
    last = time.monotonic()
    port.reset_input_buffer()
    port.write(b"G")
    retry = last + 1
    while not stop.is_set():
        buf.extend(port.read(min(65536, max(1, port.in_waiting))))
        now = time.monotonic()
        if now-last > 5:
            raise RuntimeError("Aucun bloc DMA valide depuis 5 s. Vérifie le sketch et le câble.")
        if now > retry and now-last > 1:
            port.write(b"G")
            retry = now+1
        while len(buf) >= 4:
            start = buf.find(b"DPN")
            if start == -1:
                del buf[:-3]
                break
            del buf[:start]
            if len(buf) < 4:
                break
            size = SIZES.get(bytes(buf[:4]))
            if size is None:
                del buf[:1]
                continue
            if len(buf) < size:
                break
            frame = bytes(buf[:size])
            if zlib.crc32(frame[:-4]) != struct.unpack_from("<I", frame, size-4)[0]:
                counters["crc"] += 1
                del buf[:1]
                continue
            del buf[:size]
            last = now
            counters["bytes"] += size
            yield HEADER.unpack_from(frame)[1:], unpack(frame)


def receive(args, folder, stop, updates, errors):
    counters = dict(crc=0, bytes=0)
    previous = None
    lost = invalid_total = total = 0
    history = deque(maxlen=65)
    try:
        with serial.Serial(args.port, 921600, timeout=0.15, write_timeout=1) as port, \
             (folder / "blocs.csv").open("w", newline="") as log, \
             wave.open(str(folder / "piezo.wav"), "wb") as wav:
            wav.setparams((1, 2, FS, 0, "NONE", "NONE"))
            writer = csv.writer(log)
            writer.writerow(["sequence", "debut_us", "index_wav", "zeros_avant",
                             "blocs_manquants", "rejets_nano_cumul", "crc_usb_cumul",
                             "prefixes_invalides", "moyenne_adc", "min_adc", "max_adc"])
            try:
                for (seq, stamp, invalid, dropped), codes in frames(port, stop, counters):
                    if previous is None:
                        origin = stamp
                        baseline = round(codes.mean())
                    else:
                        old_seq, old_stamp = previous
                        step = (seq-old_seq) & 0xffffffff
                        if not 0 < step < 10000 or not 0 < stamp-old_stamp < 10_000_000:
                            raise RuntimeError("Redémarrage ou horodatage incohérent. Relance le test.")
                        lost += step-1
                    missing = 0 if previous is None else step-1
                    previous = seq, stamp
                    invalid_total += invalid
                    # Les zéros signalent les intervalles sans mesure, y compris les pauses SPI.
                    padding = max(0, round((stamp-origin)*FS/1e6)-wav.tell())
                    if padding:
                        wav.writeframesraw(bytes(2*padding))
                    offset = wav.tell()
                    pcm = np.clip((codes.astype(np.int32)-baseline)*16, -32768, 32767)
                    wav.writeframesraw(pcm.astype("<i2").tobytes())
                    writer.writerow([seq, stamp, offset, padding, missing, dropped,
                                     counters["crc"], invalid, round(codes.mean(), 3),
                                     codes.min(), codes.max()])
                    total += N
                    history.append((stamp, total, lost))
                    first, count, lost_before = history[0]
                    if stamp > first:
                        received = (total-count)*1000/(stamp-first)
                        acquired = received + (lost-lost_before)*N*1000/(stamp-first)
                    else:
                        acquired = received = 0
                    status = (f"DMA {acquired:.1f} · reçus {received:.1f} kéch/s   |   "
                              f"perdus {lost} blocs ({lost*N} éch.)   |   CRC {counters['crc']}   "
                              f"|   SPI suspect {invalid_total}   |   ADC {codes.mean():.0f}")
                    updates.put((stamp, codes, status))
                    if len(history) == 65 and total//N % 60 == 0:
                        log.flush()
                        print(status, flush=True)
                    if args.seconds and (stamp-origin+N*2) >= args.seconds*1e6:
                        break
                    if wav.tell() >= 1_950_000_000:
                        print("Limite WAV proche, fin du fichier.")
                        break
            finally:
                if port.is_open:
                    port.write(b"S")
                if total:
                    print(status)
                    print(f"USB : {counters['bytes']/total:.3f} octet/échantillon · "
                          f"pertes : {100*lost/(lost+total//N):.2f} % · "
                          f"zéros insérés : {wav.tell()-total} (pauses et pertes)")
                    print(f"Centre WAV : {baseline} codes ADC. Blocs enregistrés : {total//N}.")
    except Exception as exc:
        errors.put(str(exc))
    finally:
        stop.set()


def display(args, folder, stop, updates):
    from PyQt6.QtWidgets import QApplication
    from PyQt6.QtCore import QTimer
    from matplotlib.figure import Figure
    from matplotlib.backends.backend_qtagg import FigureCanvasQTAgg
    app = QApplication.instance() or QApplication([])
    fig = Figure(figsize=(11, 8), layout="constrained")
    canvas = FigureCanvasQTAgg(fig)
    axes = fig.subplots(3, 1)
    canvas.setWindowTitle("Dauphins · ADC 19 Click · IN1")
    label = fig.suptitle("Attente du flux DMA…", fontsize=10)
    wave_ax, fft_ax, spec_ax = axes
    time_line, = wave_ax.plot(np.arange(N)*1e3/FS, np.zeros(N), lw=0.7)
    wave_ax.set(xlim=(0, N*1e3/FS), xlabel="Temps dans le bloc (ms)", ylabel="Code ADC")
    window = np.hanning(N)
    freq = np.fft.rfftfreq(N, 1/FS)/1000
    spectrum, = fft_ax.plot(freq, np.full(len(freq), -110), lw=0.8)
    fft_ax.set(xlim=(0, args.khz), ylim=(-115, 5), xlabel="Fréquence (kHz)", ylabel="Amplitude (dBFS)")
    # Un maximum par bande évite d'effacer une raie fine dans la vue large.
    bins = max(2, np.searchsorted(freq, args.khz, side="right"))
    bands = np.unique(np.linspace(0, bins-1, min(600, bins), dtype=int))
    image_data = np.full((len(bands), 400), np.nan)
    image = spec_ax.imshow(image_data, extent=(-8, 0, 0, args.khz), origin="lower",
                           cmap="magma", vmin=-105, vmax=-25, aspect="auto", interpolation="nearest")
    spec_ax.set(xlabel="Temps avant le dernier bloc (s)", ylabel="Fréquence (kHz)")
    fig.colorbar(image, ax=spec_ax, label="dBFS")
    last_column = None

    def refresh():
        nonlocal last_column
        changed = False
        for _ in range(128):
            try:
                stamp, codes, status = updates.get_nowait()
            except Empty:
                break
            changed = True
            centered = codes.astype(float)-codes.mean()
            amplitude = np.abs(np.fft.rfft(centered*window))*2/(2048*window.sum())
            amplitude[[0, -1]] *= 0.5
            db = 20*np.log10(np.maximum(amplitude, 1e-7))
            column = stamp//20000
            shift = 1 if last_column is None else min(400, column-last_column)
            if shift:
                image_data[:, :-shift] = image_data[:, shift:]
                image_data[:, -shift:] = np.nan
            last_column = column
            image_data[:, -1] = np.fmax(image_data[:, -1], np.maximum.reduceat(db[:bins], bands))
        if changed:
            time_line.set_ydata(codes)
            margin = max(12, np.max(np.abs(centered))*1.1)
            wave_ax.set_ylim(codes.mean()-margin, codes.mean()+margin)
            spectrum.set_ydata(db)
            image.set_data(image_data)
            label.set_text(status)
            canvas.draw_idle()
        if stop.is_set() and updates.empty():
            if last_column is not None:
                fig.savefig(folder / "dernier_bloc.png")
            canvas.close()

    timer = QTimer()
    timer.timeout.connect(refresh)
    timer.start(100)
    canvas.show()
    app.exec()
    timer.stop()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port")
    parser.add_argument("--seconds", type=float, default=0, help="Durée en secondes, 0 pour arrêt manuel")
    parser.add_argument("--khz", type=float, default=192, help="Limite du graphe en kHz (1 à 250)")
    parser.add_argument("--no-gui", action="store_true")
    args = parser.parse_args()
    if not 1 <= args.khz <= 250 or not 0 <= args.seconds <= 3800:
        parser.error("Choisir 1 à 250 kHz et 0 à 3800 secondes")
    args.port = args.port or detect()
    folder = Path(datetime.now().strftime("DMA_%Y%m%d_%H%M%S_%f"))
    folder.mkdir()
    print("Port", args.port, "· Enregistrement dans", folder.resolve(), flush=True)
    stop, errors = threading.Event(), Queue()
    updates = Queue()
    worker = threading.Thread(target=receive, args=(args, folder, stop, updates, errors))
    worker.start()
    try:
        if args.no_gui:
            while not stop.wait(0.2):
                while not updates.empty():
                    updates.get_nowait()
        else:
            display(args, folder, stop, updates)
    except KeyboardInterrupt:
        pass
    finally:
        stop.set()
        worker.join()
    if not errors.empty():
        raise SystemExit(errors.get())


if __name__ == "__main__":
    main()
