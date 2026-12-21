#!/usr/bin/env python3
"""Genera i suoni di prova della taratura in reference/calibration/suoni/ (richiede numpy).

Sono sintetici e con istanti noti, così gli errori si misurano contro il valore vero.
Uso: python3 tools/calibration/make_sounds.py
"""

import wave
from pathlib import Path

import numpy as np

OUT = Path(__file__).resolve().parents[2] / "reference/calibration/suoni"
SR = 44100


def db(x):
    return 10 ** (x / 20)


def save(name, x, sr=SR):
    x = np.atleast_2d(x)
    pcm = np.round(np.clip(x, -1, 1) * 32767).astype("<i2").T
    with wave.open(str(OUT / name), "wb") as w:
        w.setnchannels(x.shape[0])
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())


def tone(freq, seconds, sr=SR, partials=1):
    t = np.arange(int(round(seconds * sr))) / sr
    y = sum(np.sin(2 * np.pi * freq * k * t) / k for k in range(1, partials + 1) if freq * k < sr / 2)
    return y / np.max(np.abs(y))


def notes(sr):
    """8 note armoniche con attacco secco ogni 500 ms (primo attacco a 250 ms) e decadimento."""
    x = np.zeros(int(4.5 * sr))
    for i, midi in enumerate([48, 52, 55, 60, 64, 67, 72, 79]):
        y = tone(440 * 2 ** ((midi - 69) / 12), 0.4, sr, partials=8)
        y *= 0.5 * np.exp(-np.arange(len(y)) / sr / 0.12)
        y[-200:] *= np.linspace(1, 0, 200)
        a = int(round((0.25 + 0.5 * i) * sr))
        x[a:a + len(y)] += y
    return x


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(1)

    save("01-note.wav", notes(SR))
    save("02-note-48k.wav", notes(48000), 48000)  # ricampionamento di @resamplefiles

    # Sinusoidi ferme da 500 ms: 110, 440, 1760 Hz a -6, -26 e -46 dBFS di picco.
    save("03-sinusoidi.wav", np.concatenate(
        [tone(f, 0.5) * db(level) for level in (-6, -26, -46) for f in (110, 440, 1760)]))

    # Silenzio digitale e raffiche di rumore di 10 ms a 1, 2 e 3 s: istante dei frame e silenzio.
    x = np.zeros(4 * SR)
    for s in (1, 2, 3):
        x[s * SR:s * SR + SR // 100] = 0.5 * rng.uniform(-1, 1, SR // 100)
    save("04-impulsi.wav", x)

    # Glissando 80 Hz - 4 kHz (4 s), poi rumore bianco (1 s): pitch, periodicità, centroid.
    t = np.arange(4 * SR) / SR
    k = np.log(4000 / 80) / 4
    glide = 0.5 * np.sin(2 * np.pi * 80 * (np.exp(k * t) - 1) / k)
    save("05-glissando-rumore.wav", np.concatenate([glide, 0.25 * rng.uniform(-1, 1, SR)]))

    # Stereo con canali diversi: 440 Hz solo a sinistra, 1500 Hz solo a destra, poi insieme.
    left, right, mute = 0.5 * tone(440, 1), 0.5 * tone(1500, 1), np.zeros(SR)
    save("06-stereo.wav", np.array([np.concatenate([left, mute, left]), np.concatenate([mute, right, right])]))


if __name__ == "__main__":
    main()
