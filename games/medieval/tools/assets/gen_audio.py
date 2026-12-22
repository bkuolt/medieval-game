"""Generate 10 procedural royalty-free 16-bit PCM WAV SFX for V2-02 -> game/assets/audio/."""

import math
import os
import wave
import numpy as np

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "audio")
SR = 22050


def save_wav(filename: str, samples: np.ndarray):
    os.makedirs(OUT_DIR, exist_ok=True)
    clipped = np.clip(samples, -1.0, 1.0)
    pcm = (clipped * 32767.0).astype(np.int16)
    path = os.path.join(OUT_DIR, filename)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SR)
        wf.writeframes(pcm.tobytes())


def main():
    rng = np.random.default_rng(42)

    # 1. build_place.wav (warm wooden thud)
    t = np.linspace(0, 0.22, int(SR * 0.22), endpoint=False)
    s = np.sin(2 * np.pi * (140 * np.exp(-12 * t)) * t) * np.exp(-14 * t) * 0.65
    save_wav("build_place.wav", s)

    # 2. build_complete.wav (pleasant medieval chime + chord)
    t = np.linspace(0, 0.55, int(SR * 0.55), endpoint=False)
    s = (np.sin(2 * np.pi * 523.25 * t) + 0.7 * np.sin(2 * np.pi * 659.25 * t) + 0.6 * np.sin(2 * np.pi * 783.99 * t)) * np.exp(-5.0 * t) * 0.25
    save_wav("build_complete.wav", s)

    # 3. road_paint.wav (soft gravel brush)
    t = np.linspace(0, 0.14, int(SR * 0.14), endpoint=False)
    noise = rng.uniform(-1.0, 1.0, len(t))
    s = np.convolve(noise, np.ones(6) / 6.0, mode="same") * np.exp(-18 * t) * 0.35
    save_wav("road_paint.wav", s)

    # 4. select.wav (crisp UI click)
    t = np.linspace(0, 0.08, int(SR * 0.08), endpoint=False)
    s = np.sin(2 * np.pi * 720 * t) * np.exp(-42 * t) * 0.45
    save_wav("select.wav", s)

    # 5. upgrade.wav (bright two-note rise)
    t = np.linspace(0, 0.40, int(SR * 0.40), endpoint=False)
    freq = np.where(t < 0.16, 440.0, 660.0)
    s = np.sin(2 * np.pi * freq * t) * np.exp(-6.5 * t) * 0.40
    save_wav("upgrade.wav", s)

    # 6. bakery_oven.wav (warm crackle loop)
    t = np.linspace(0, 1.5, int(SR * 1.5), endpoint=False)
    s = rng.normal(0.0, 0.12, len(t)) * (0.5 + 0.5 * np.sin(2 * np.pi * 3.0 * t))
    save_wav("bakery_oven.wav", s)

    # 7. watermill_stream.wav (soft rushing creek loop)
    t = np.linspace(0, 2.0, int(SR * 2.0), endpoint=False)
    noise = rng.normal(0.0, 0.18, len(t))
    s = np.convolve(noise, np.ones(14) / 14.0, mode="same") * (0.85 + 0.15 * np.sin(2 * np.pi * 0.5 * t))
    save_wav("watermill_stream.wav", s)

    # 8. stonemason_hammer.wav (crisp chisel tap)
    t = np.linspace(0, 0.18, int(SR * 0.18), endpoint=False)
    s = (np.sin(2 * np.pi * 1250 * t) * 0.5 + np.sin(2 * np.pi * 2400 * t) * 0.3) * np.exp(-24 * t) * 0.45
    save_wav("stonemason_hammer.wav", s)

    # 9. blacksmith_anvil.wav (metallic ring)
    t = np.linspace(0, 0.48, int(SR * 0.48), endpoint=False)
    s = (np.sin(2 * np.pi * 980 * t) * 0.6 + np.sin(2 * np.pi * 1970 * t) * 0.4) * np.exp(-8.5 * t) * 0.40
    save_wav("blacksmith_anvil.wav", s)

    # 10. rain_loop.wav (gentle steady rain loop)
    t = np.linspace(0, 2.5, int(SR * 2.5), endpoint=False)
    noise = rng.normal(0.0, 0.14, len(t))
    s = np.convolve(noise, np.ones(8) / 8.0, mode="same")
    save_wav("rain_loop.wav", s)

    # 11. feast_bell.wav (joyful village feast chime)
    t = np.linspace(0, 1.1, int(SR * 1.1), endpoint=False)
    s = (
        0.5 * np.sin(2 * np.pi * 523.25 * t)
        + 0.4 * np.sin(2 * np.pi * 659.25 * t)
        + 0.35 * np.sin(2 * np.pi * 783.99 * t)
        + 0.25 * np.sin(2 * np.pi * 1046.5 * t)
    ) * np.exp(-3.2 * t) * 0.45
    save_wav("feast_bell.wav", s)

    print(f"Generated 11 WAV SFX in {OUT_DIR}")


if __name__ == "__main__":
    main()
