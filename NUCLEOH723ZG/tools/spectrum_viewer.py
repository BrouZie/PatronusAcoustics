"""Live spectrum viewer fed from the patronus shared-memory link.

The C writer creates and owns the shared memory and both semaphores, so start
it first; this viewer waits until they exist. Each packet is one packed
Full_Packet holding 512 int16 PCM samples per mic, and the spectrum is
computed here from that PCM.

Run from the repo root with uv:

    uv run tools/spectrum_viewer.py
"""

import signal
import time

import numpy as np
import posix_ipc as ipc
import pyqtgraph as pg
from pyqtgraph.Qt import QtCore

from shmem import (
    shmem_init,
    shmem_try_read,
    shmem_free,
)

# ---------------------------------------------------------------------------
# Config -- must match the C side (Full_Packet, names, audio_config.h).
# ---------------------------------------------------------------------------
RATE        = 16000              # AUDIO_SAMPLE_RATE_HZ
MICS        = 1                  # AUDIO_MIC_COUNT
PCM_SAMPLES = 512                # AudioFrame.pcm[512][MICS]
MEL_BANDS   = 128

SHM_NAME       = "/patronus_mem"
SEM_EMPTY_NAME = "/patronus_empty"  # C: SEM_EMPTY_NAME,  init 1, "slot free"
SEM_FULL_NAME  = "/patronus_full"   # C: SEM_FULL_NAME,   init 0, "data ready"

DB_RANGE   = (-80.0, 50.0)       # full-scale sine peaks around +42 dB with this scaling
IDLE_TICKS = 100                 # 20 ms timer tick -> warn after ~2 s without packets
MAX_PER_TICK = 16                # drain at most this many packets per tick

# Must match the packed C Full_Packet byte for byte (numpy dtypes are packed by default).
PACKET = np.dtype([
    ("magic",     "<u4"),
    ("seq",       "<u4"),
    ("pcm",       "<i2", (PCM_SAMPLES, MICS)),   # interleaved: [sample][mic]
    ("mel",       "<f4", (MEL_BANDS,)),
    ("azimuth",   "<f4"),
    ("elevation", "<f4"),
])
assert PACKET.itemsize == 1552, f"PACKET is {PACKET.itemsize} bytes, C struct is 1552"

WINDOW = np.hanning(PCM_SAMPLES).astype(np.float32)
FREQS  = np.fft.rfftfreq(PCM_SAMPLES, 1.0 / RATE)    # 257 bins, 31.25 Hz apart


def open_shmem():
    """Retry until the C writer has created the shared memory and semaphores."""
    while True:
        try:
            return shmem_init(SHM_NAME, SEM_FULL_NAME, SEM_EMPTY_NAME, PACKET.itemsize)
        except ipc.ExistentialError as e:
            print(f"Waiting for the writer ({e}) ...")
            time.sleep(0.5)


def show(pkt):
    pcm = pkt["pcm"].astype(np.float32) / 32768.0        # (512, MICS), scaled to -1..1

    dbs = []
    for ch in range(MICS):
        spec = np.fft.rfft(pcm[:, ch] * WINDOW)
        dbs.append(20 * np.log10(np.abs(spec) + 1e-12))

    for mag, db in zip(mags, dbs):
        mag.setData(FREQS, db)

    k = int(np.argmax(dbs[0][1:])) + 1                   # peak on mic 0, skipping DC
    pk_line.setValue(FREQS[k])

    levels = "  ".join(f"ch{i} {db[k]:.1f} dB" for i, db in enumerate(dbs))
    label.setText(f"seq {int(pkt['seq'])} | frames {nframes} | "
                  f"peak {FREQS[k]:.0f} Hz | {levels}")


def poll():
    global idle_ticks, nframes

    latest = None
    for _ in range(MAX_PER_TICK):
        raw = shmem_try_read(shm, sem_full, sem_empty)
        if raw is None:
            break
        latest = raw
        nframes += 1

    if latest is None:
        idle_ticks += 1
        if idle_ticks >= IDLE_TICKS:
            label.setText("no packets - is the C writer running? "
                          "(if you restarted it, restart this viewer too)")
        return

    idle_ticks = 0
    show(np.frombuffer(latest, PACKET, count=1)[0])      # only draw the newest packet


def main():
    global shm, sem_full, sem_empty
    global idle_ticks, nframes, mags, pk_line, label

    shm, sem_full, sem_empty = open_shmem()
    print("Attached to shared memory.")

    idle_ticks = 0
    nframes = 0

    app = pg.mkQApp()
    win = pg.GraphicsLayoutWidget(title="spectrum")
    win.resize(1000, 700)
    win.show()

    p2 = win.addPlot(row=0, col=0, title="magnitude")
    CHANNEL_PENS = ("y", "b", "c", "m", "g", "w", "orange", "purple")
    mags = [p2.plot(pen=CHANNEL_PENS[ch]) for ch in range(MICS)]
    pk_line = pg.InfiniteLine(angle=90, pen=pg.mkPen("r", width=1))
    p2.addItem(pk_line)
    p2.setYRange(*DB_RANGE)
    p2.setLabel("bottom", "Hz")
    p2.setLabel("left", "dB")

    label = pg.LabelItem(justify="left")
    win.addItem(label, row=1, col=0)

    win.ci.layout.setRowStretchFactor(0, 1)   # plot takes the window, label stays short

    timer = QtCore.QTimer()
    timer.timeout.connect(poll)
    timer.start(20)

    # Let Ctrl+C (SIGINT) terminate the Qt event loop cleanly.
    def handle_sigint(signum, frame):
        print("\nClosing spectrum viewer...")
        app.quit()

    signal.signal(signal.SIGINT, handle_sigint)

    # Qt's event loop can otherwise prevent Python from processing SIGINT.
    # This timer periodically returns control to Python.
    sigint_timer = QtCore.QTimer()
    sigint_timer.timeout.connect(lambda: None)
    sigint_timer.start(100)

    try:
        app.exec()
    finally:
        timer.stop()
        sigint_timer.stop()
        win.close()
        shmem_free(shm, sem_full, sem_empty)


if __name__ == "__main__":
    main()
