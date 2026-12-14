import sys
import time
from collections import deque
from threading import Thread, Event

import matplotlib
matplotlib.use("QtAgg")
import matplotlib.pyplot as plt
import numpy as np
import serial
from matplotlib.animation import FuncAnimation

PORT = sys.argv[1] if len(sys.argv) > 1 else "/dev/ttyACM0"
FS = 4000
BLOCK = 256
NFFT = 512
COLUMNS = 125  # 8 secondes, une colonne toutes les 64 ms
FLOOR = -85

port = serial.Serial(PORT, 921600, timeout=1)
pending = deque(maxlen=256)


stop_event = Event()

def receive():
    try:
        while port.is_open and not stop_event.is_set():
            header = port.read_until(b"\n", 128).strip().split(b",")
            if len(header) != 3 or header[0] != b"FFT":
                continue
            try:
                number, late = map(int, header[1:])
            except ValueError:
                continue
            payload = port.read(2 * BLOCK)
            if len(payload) == 2 * BLOCK and port.read(1) == b"\n":
                samples = np.frombuffer(payload, dtype="<u2").astype(float)
                pending.append((number, late, samples))
    except (serial.SerialException, OSError):
        pass


receiver = Thread(target=receive)
receiver.start()

freq = np.fft.rfftfreq(NFFT, 1 / FS)
window = np.hanning(NFFT)
history = np.full((len(freq), COLUMNS), np.nan)
previous = None
last_number = None
last_received = time.monotonic()

fig, (ax_fft, ax_spec) = plt.subplots(2, 1, figsize=(10, 7),
                                      constrained_layout=True)
fig.canvas.manager.set_window_title("Piézo — Nano ESP32")
line, = ax_fft.plot(freq, np.full(len(freq), FLOOR), lw=1)
ax_fft.set(xlim=(0, FS / 2), ylim=(FLOOR, 3),
           xlabel="Fréquence (Hz)", ylabel="Amplitude (dBFS)",
           title="FFT du piézo")
ax_fft.grid(alpha=0.25)

image = ax_spec.imshow(history, origin="lower", aspect="auto",
                       extent=(-COLUMNS * BLOCK / FS, 0, 0, FS / 2),
                       vmin=FLOOR, vmax=0, cmap="magma",
                       interpolation="nearest")
ax_spec.set(xlabel="Temps avant maintenant (s)", ylabel="Fréquence (Hz)",
            title="Spectrogramme")
fig.colorbar(image, ax=ax_spec, label="Amplitude (dBFS)")
status = fig.suptitle(f"En attente de données sur {PORT}")


def update(_):
    global previous, last_number, last_received
    while pending:
        number, late, samples = pending.popleft()
        last_received = time.monotonic()
        gap = last_number is not None and number != last_number + 1
        last_number = number

        if gap:
            history.fill(np.nan)
            previous = None
        history[:, :-1] = history[:, 1:]
        history[:, -1] = np.nan

        if previous is not None:
            segment = np.concatenate((previous, samples))
            segment -= segment.mean()  # retire la composante continue de Vref
            amplitude = np.abs(np.fft.rfft(segment * window))
            amplitude *= 2 / (window.sum() * 2048)
            amplitude[[0, -1]] *= 0.5
            db = 20 * np.log10(np.maximum(amplitude, 10 ** (FLOOR / 20)))
            line.set_ydata(db)
            history[:, -1] = db
            status.set_text(f"Bloc {number} · retards dans ce bloc : {late} · moyenne ADC : {samples.mean():.0f}/4095 · cible 4 kHz")
        previous = samples

    if time.monotonic() - last_received > 2:
        status.set_text(f"Aucune donnée reçue sur {PORT}")
    image.set_data(history)


animation = FuncAnimation(fig, update, interval=50, cache_frame_data=False)
try:
    plt.show()
finally:
    stop_event.set()
    receiver.join()
    port.close()
