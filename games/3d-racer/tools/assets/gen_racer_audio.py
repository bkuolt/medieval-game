"""Procedural 16-bit PCM Mono WAV generator for 3D Arcade Racer -> games/3d-racer/assets/audio/.

Produces 7 seamless loops (44100 Hz) + 19 one-shot SFX, peak-normalized to -3 dBFS (0.707).
"""

import math
import os
import wave
import numpy as np

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "audio")
SR_LOOP = 44100
SR_SFX = 22050


def crossfade_loop(samples: np.ndarray, fade_samples: int) -> np.ndarray:
    n = len(samples)
    f = min(fade_samples, n // 6)
    if f <= 1:
        return samples
    out = samples.copy()
    w = np.linspace(0.0, 1.0, f, endpoint=False)
    out[:f] = out[:f] * w + samples[-f:] * (1.0 - w)
    return out[:-f]


def save_wav(filename: str, samples: np.ndarray, sr: int):
    os.makedirs(OUT_DIR, exist_ok=True)
    peak = float(np.max(np.abs(samples))) if len(samples) > 0 else 1.0
    if peak > 1e-6:
        samples = samples * (0.707 / peak)
    pcm = (np.clip(samples, -1.0, 1.0) * 32767.0).astype(np.int16)
    path = os.path.join(OUT_DIR, filename)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm.tobytes())


def moving_avg(x: np.ndarray, width: int) -> np.ndarray:
    k = np.ones(max(1, width), dtype=np.float64) / float(max(1, width))
    return np.convolve(x, k, mode="same")


def main():
    rng = np.random.default_rng(2026)

    # --- 7 SEAMLESS LOOPS (44100 Hz) ---
    # 1. engine_loop.wav (2.0 s, integer harmonics of 95 Hz)
    t = np.linspace(0.0, 2.0, SR_LOOP * 2, endpoint=False)
    f0 = 95.0
    eng = (
        0.55 * np.sin(2 * np.pi * f0 * t)
        + 0.40 * np.sin(2 * np.pi * 2 * f0 * t + 0.3)
        + 0.28 * np.sin(2 * np.pi * 3 * f0 * t + 0.7)
        + 0.16 * np.sin(2 * np.pi * 4 * f0 * t)
        + 0.12 * np.sin(2 * np.pi * 6 * f0 * t)
        + 0.08 * np.sin(2 * np.pi * 0.5 * f0 * t)
    )
    eng = moving_avg(eng + rng.normal(0.0, 0.04, len(t)), 5)
    save_wav("engine_loop.wav", eng, SR_LOOP)

    # 2. tire_screech_loop.wav (1.5 s resonant squeal + filtered noise)
    t = np.linspace(0.0, 1.6, int(SR_LOOP * 1.6), endpoint=False)
    n_sc = rng.normal(0.0, 0.35, len(t))
    screech = (
        0.48 * np.sin(2 * np.pi * 1020.0 * t + 1.8 * np.sin(2 * np.pi * 14.0 * t))
        + 0.32 * np.sin(2 * np.pi * 1840.0 * t + 1.1 * np.sin(2 * np.pi * 22.0 * t))
        + 0.35 * (n_sc - moving_avg(n_sc, 16))
    )
    save_wav("tire_screech_loop.wav", crossfade_loop(screech, int(SR_LOOP * 0.05)), SR_LOOP)

    # 3. wall_scrape_loop.wav (1.0 s metallic grind)
    t = np.linspace(0.0, 1.1, int(SR_LOOP * 1.1), endpoint=False)
    n_ws = rng.uniform(-1.0, 1.0, len(t))
    scrape = (n_ws - moving_avg(n_ws, 24)) * 0.6 + 0.25 * np.sin(2 * np.pi * 420.0 * t) * (0.6 + 0.4 * np.sin(2 * np.pi * 31.0 * t))
    save_wav("wall_scrape_loop.wav", crossfade_loop(scrape, int(SR_LOOP * 0.04)), SR_LOOP)

    # 4. boost_loop.wav (1.5 s jet/nitro whoosh + turbine hum)
    t = np.linspace(0.0, 1.6, int(SR_LOOP * 1.6), endpoint=False)
    n_bs = moving_avg(rng.normal(0.0, 0.5, len(t)), 6)
    boost = n_bs * 0.7 + 0.30 * np.sin(2 * np.pi * 240.0 * t) + 0.20 * np.sin(2 * np.pi * 480.0 * t)
    save_wav("boost_loop.wav", crossfade_loop(boost, int(SR_LOOP * 0.05)), SR_LOOP)

    # 5. curb_rumble_loop.wav (0.8 s rhythmic 55 Hz pulses)
    t = np.linspace(0.0, 0.8, int(SR_LOOP * 0.8), endpoint=False)
    curb = np.sin(2 * np.pi * 55.0 * t) * (0.5 + 0.5 * np.sin(2 * np.pi * 15.0 * t)) + 0.25 * np.sin(2 * np.pi * 110.0 * t)
    save_wav("curb_rumble_loop.wav", curb, SR_LOOP)

    # 6. wind_rush_loop.wav (2.0 s airy filtered noise)
    t = np.linspace(0.0, 2.1, int(SR_LOOP * 2.1), endpoint=False)
    wind = moving_avg(rng.normal(0.0, 0.5, len(t)), 14) * (0.88 + 0.12 * np.sin(2 * np.pi * 0.8 * t))
    save_wav("wind_rush_loop.wav", crossfade_loop(wind, int(SR_LOOP * 0.06)), SR_LOOP)

    # 7. ocean_surf_loop.wav (4.0 s gentle rhythmic surf)
    t = np.linspace(0.0, 4.1, int(SR_LOOP * 4.1), endpoint=False)
    surf_env = 0.55 + 0.45 * np.sin(2 * np.pi * 0.25 * t)
    surf = moving_avg(rng.normal(0.0, 0.45, len(t)), 18) * surf_env
    save_wav("ocean_surf_loop.wav", crossfade_loop(surf, int(SR_LOOP * 0.08)), SR_LOOP)

    # --- ONE-SHOT SFX ---
    def tone_burst(dur, freq, decay, sr=SR_SFX):
        tt = np.linspace(0.0, dur, int(sr * dur), endpoint=False)
        return np.sin(2 * np.pi * freq * tt) * np.exp(-decay * tt)

    save_wav("countdown_beep.wav", tone_burst(0.18, 523.25, 14.0), SR_SFX)
    t = np.linspace(0.0, 0.45, int(SR_SFX * 0.45), endpoint=False)
    save_wav("countdown_go.wav", (np.sin(2 * np.pi * 1046.5 * t) + 0.7 * np.sin(2 * np.pi * 783.99 * t)) * np.exp(-6.0 * t), SR_SFX)

    t = np.linspace(0.0, 0.55, int(SR_SFX * 0.55), endpoint=False)
    sb = np.sin(2 * np.pi * (160.0 + 480.0 * t) * t) * np.exp(-4.5 * t) + moving_avg(rng.normal(0.0, 0.5, len(t)), 5) * np.exp(-8.0 * t)
    save_wav("start_boost.wav", sb, SR_SFX)

    t = np.linspace(0.0, 0.14, int(SR_SFX * 0.14), endpoint=False)
    save_wav("gear_shift.wav", (np.sin(2 * np.pi * 180.0 * np.exp(-16 * t) * t) + 0.35 * rng.normal(0.0, 0.3, len(t))) * np.exp(-26.0 * t), SR_SFX)

    t = np.linspace(0.0, 0.45, int(SR_SFX * 0.45), endpoint=False)
    bi = np.sin(2 * np.pi * (220.0 + 620.0 * t) * t) * np.exp(-5.0 * t) + moving_avg(rng.normal(0.0, 0.6, len(t)), 4) * np.exp(-6.5 * t)
    save_wav("boost_ignite.wav", bi, SR_SFX)

    for name, freqs, dur in [
        ("exit_boost_mini.wav", [587.33], 0.30),
        ("exit_boost_super.wav", [587.33, 880.0], 0.45),
        ("exit_boost_ultra.wav", [587.33, 880.0, 1174.66], 0.60),
    ]:
        t = np.linspace(0.0, dur, int(SR_SFX * dur), endpoint=False)
        sig = np.zeros_like(t)
        step = dur / len(freqs)
        for idx, fr in enumerate(freqs):
            m = (t >= idx * step)
            sig += np.where(m, np.sin(2 * np.pi * fr * (t - idx * step)) * np.exp(-6.0 * (t - idx * step)), 0.0)
        sig += moving_avg(rng.normal(0.0, 0.25, len(t)), 5) * np.exp(-5.5 * t)
        save_wav(name, sig, SR_SFX)

    t = np.linspace(0.0, 0.28, int(SR_SFX * 0.28), endpoint=False)
    save_wav("drift_bank.wav", (np.where(t < 0.11, np.sin(2 * np.pi * 1318.5 * t), np.sin(2 * np.pi * 1975.5 * t))) * np.exp(-8.5 * t), SR_SFX)

    t = np.linspace(0.0, 0.35, int(SR_SFX * 0.35), endpoint=False)
    save_wav("combo_lost.wav", (np.sin(2 * np.pi * (170.0 * np.exp(-3.0 * t)) * t) + 0.3 * np.sin(2 * np.pi * 92.0 * t)) * np.exp(-7.0 * t), SR_SFX)

    t = np.linspace(0.0, 0.25, int(SR_SFX * 0.25), endpoint=False)
    save_wav("wall_impact.wav", (np.sin(2 * np.pi * 110.0 * np.exp(-14 * t) * t) + 0.55 * rng.normal(0.0, 0.5, len(t))) * np.exp(-15.0 * t), SR_SFX)

    t = np.linspace(0.0, 0.40, int(SR_SFX * 0.40), endpoint=False)
    save_wav("boost_pad.wav", np.sin(2 * np.pi * (380.0 + 900.0 * t) * t) * np.exp(-5.5 * t), SR_SFX)

    t = np.linspace(0.0, 0.25, int(SR_SFX * 0.25), endpoint=False)
    save_wav("checkpoint_split.wav", (np.sin(2 * np.pi * 880.0 * t) + 0.5 * np.sin(2 * np.pi * 1320.0 * t)) * np.exp(-10.0 * t), SR_SFX)

    save_wav("wrong_way_beep.wav", tone_burst(0.20, 310.0, 12.0), SR_SFX)

    # Fanfares (44100 Hz)
    for name, notes, dur in [
        ("lap_complete.wav", [523.25, 659.25, 783.99], 0.65),
        ("new_record.wav", [523.25, 659.25, 783.99, 1046.5, 1318.5], 1.10),
    ]:
        t = np.linspace(0.0, dur, int(SR_LOOP * dur), endpoint=False)
        sig = np.zeros_like(t)
        step = dur / (len(notes) + 0.5)
        for idx, fr in enumerate(notes):
            t0 = idx * step * 0.75
            m = t >= t0
            sig += np.where(m, np.sin(2 * np.pi * fr * (t - t0)) * np.exp(-4.2 * (t - t0)), 0.0)
        save_wav(name, sig, SR_LOOP)

    save_wav("ui_hover.wav", tone_burst(0.08, 680.0, 42.0), SR_SFX)
    save_wav("ui_confirm.wav", tone_burst(0.14, 920.0, 24.0), SR_SFX)
    save_wav("ui_back.wav", tone_burst(0.14, 420.0, 24.0), SR_SFX)

    # New v0.2/v0.3 loops & SFX: rain_loop, slipstream_loop, car_bump, landing_thud
    t = np.linspace(0.0, 2.5, int(SR_LOOP * 2.5), endpoint=False)
    rain_n = rng.normal(0.0, 0.55, len(t))
    rain = moving_avg(rain_n, 4) * 0.65 + (rain_n - moving_avg(rain_n, 18)) * 0.35
    save_wav("rain_loop.wav", crossfade_loop(rain, int(SR_LOOP * 0.08)), SR_LOOP)

    t = np.linspace(0.0, 1.5, int(SR_LOOP * 1.5), endpoint=False)
    slip_n = moving_avg(rng.normal(0.0, 0.45, len(t)), 8)
    slip = slip_n * 0.75 + 0.25 * np.sin(2 * np.pi * 340.0 * t + 2.0 * np.sin(2 * np.pi * 5.0 * t))
    save_wav("slipstream_loop.wav", crossfade_loop(slip, int(SR_LOOP * 0.06)), SR_LOOP)

    t = np.linspace(0.0, 0.22, int(SR_SFX * 0.22), endpoint=False)
    bump = (np.sin(2 * np.pi * 135.0 * np.exp(-12.0 * t) * t) + 0.50 * rng.normal(0.0, 0.5, len(t))) * np.exp(-16.0 * t)
    save_wav("car_bump.wav", bump, SR_SFX)

    t = np.linspace(0.0, 0.32, int(SR_SFX * 0.32), endpoint=False)
    thud = (np.sin(2 * np.pi * 72.0 * np.exp(-8.0 * t) * t) + 0.35 * moving_avg(rng.normal(0.0, 0.5, len(t)), 6)) * np.exp(-11.0 * t)
    save_wav("landing_thud.wav", thud, SR_SFX)

    print(f"Generated 30 racer WAV files in {OUT_DIR}")


if __name__ == "__main__":
    main()
