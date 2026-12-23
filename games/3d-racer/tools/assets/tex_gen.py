"""Pure-Python procedural PBR texture synthesizer (numpy + zlib + struct, NO bpy required).

Generates tileable PNG maps into `games/3d-racer/tools/assets/.tex_cache/` for embedding
into .glb files by `normalize_glb.make_textured_pbr_mat(...)`.

glTF MetallicRoughness packing convention:
  R = unused (or 1.0), G = Roughness [0..1], B = Metallic [0..1]
Normal map convention:
  Tangent-space OpenGL (+X right, +Y up, +Z out) encoded as [0..255].
"""

from __future__ import annotations

import math
import os
import struct
import zlib
import numpy as np

CACHE_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".tex_cache")


def _png_chunk(chunk_type: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)


def write_png_rgb(path: str, rgb_u8: np.ndarray) -> str:
    """Write an (H, W, 3) uint8 numpy array to a PNG file without PIL."""
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    arr = np.ascontiguousarray(np.clip(rgb_u8, 0, 255), dtype=np.uint8)
    h, w, c = arr.shape
    assert c == 3, f"Expected RGB image, got shape {arr.shape}"
    # Prepend filter byte 0 to each scanline
    raw = np.concatenate([np.zeros((h, 1), dtype=np.uint8), arr.reshape(h, w * 3)], axis=1).tobytes()
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    idat = zlib.compress(raw, level=6)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_png_chunk(b"IHDR", ihdr))
        f.write(_png_chunk(b"IDAT", idat))
        f.write(_png_chunk(b"IEND", b""))
    return path


def write_png_rgba(path: str, rgba_u8: np.ndarray) -> str:
    """Write an (H, W, 4) uint8 numpy array to an RGBA PNG file without PIL."""
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    arr = np.ascontiguousarray(np.clip(rgba_u8, 0, 255), dtype=np.uint8)
    h, w, c = arr.shape
    assert c == 4, f"Expected RGBA image, got shape {arr.shape}"
    raw = np.concatenate([np.zeros((h, 1), dtype=np.uint8), arr.reshape(h, w * 4)], axis=1).tobytes()
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    idat = zlib.compress(raw, level=6)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_png_chunk(b"IHDR", ihdr))
        f.write(_png_chunk(b"IDAT", idat))
        f.write(_png_chunk(b"IEND", b""))
    return path


def _height_to_normal(height: np.ndarray, strength: float = 2.0, tile: bool = True) -> np.ndarray:
    """Convert scalar heightfield [0..1] into tangent-space OpenGL RGB uint8 normal map."""
    h = height.astype(np.float32)
    if tile:
        dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5 * strength
        dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5 * strength
    else:
        dy, dx = np.gradient(h)
        dx = dx * strength
        dy = dy * strength
    # OpenGL normal: +Y points up in UV space (row decreases upward -> invert dy)
    nx = -dx
    ny = dy
    nz = np.ones_like(h)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz + 1e-8)
    rgb = np.stack([(nx * inv_len) * 0.5 + 0.5, (ny * inv_len) * 0.5 + 0.5, (nz * inv_len) * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def _pack_mr(metallic: np.ndarray, roughness: np.ndarray) -> np.ndarray:
    r = np.ones_like(roughness, dtype=np.float32)
    g = np.clip(roughness, 0.02, 1.0).astype(np.float32)
    b = np.clip(metallic, 0.0, 1.0).astype(np.float32)
    return np.clip(np.stack([r, g, b], axis=-1) * 255.0, 0, 255).astype(np.uint8)


def _gray_rgb(val: np.ndarray) -> np.ndarray:
    c = np.clip(val, 0.0, 1.0).astype(np.float32)
    return np.clip(np.stack([c, c, c], axis=-1) * 255.0, 0, 255).astype(np.uint8)


def _tile_noise(size: int, seed: int, octaves: int = 4, base_freq: int = 4) -> np.ndarray:
    """Fast tileable periodic multi-octave value noise in [0..1]."""
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    ys = np.arange(size, dtype=np.float32) / size
    xs = np.arange(size, dtype=np.float32) / size
    for o in range(octaves):
        freq = base_freq * (2 ** o)
        grid = rng.random((freq, freq), dtype=np.float32)
        gy = ys * freq
        gx = xs * freq
        iy0 = np.floor(gy).astype(np.int32) % freq
        ix0 = np.floor(gx).astype(np.int32) % freq
        iy1 = (iy0 + 1) % freq
        ix1 = (ix0 + 1) % freq
        fy = (gy - np.floor(gy))[:, None]
        fx = (gx - np.floor(gx))[None, :]
        sy = fy * fy * (3.0 - 2.0 * fy)
        sx = fx * fx * (3.0 - 2.0 * fx)
        v00 = grid[iy0[:, None], ix0[None, :]]
        v10 = grid[iy0[:, None], ix1[None, :]]
        v01 = grid[iy1[:, None], ix0[None, :]]
        v11 = grid[iy1[:, None], ix1[None, :]]
        val = (v00 * (1.0 - sx) + v10 * sx) * (1.0 - sy) + (v01 * (1.0 - sx) + v11 * sx) * sy
        acc += val * amp
        norm += amp
        amp *= 0.5
    return np.clip(acc / max(norm, 1e-6), 0.0, 1.0)


def _grid_uv(size: int) -> tuple[np.ndarray, np.ndarray]:
    t = (np.arange(size, dtype=np.float32) + 0.5) / size
    return np.meshgrid(t, t)


def gen_carbon(size: int = 512) -> dict[str, str]:
    """2x2 twill carbon fiber weave with alternating warp/weft highlights."""
    u, v = _grid_uv(size)
    cells = 32.0
    fu = u * cells
    fv = v * cells
    iu = np.floor(fu).astype(np.int32)
    iv = np.floor(fv).astype(np.int32)
    lu = fu - np.floor(fu)
    lv = fv - np.floor(fv)

    # 2x2 twill pattern: alternating diagonal over/under tow orientation
    twill = ((iu + iv) % 4) < 2
    strand_u = 0.5 + 0.5 * np.sin(lu * math.pi)
    strand_v = 0.5 + 0.5 * np.sin(lv * math.pi)
    micro_u = 0.5 + 0.5 * np.sin(lv * math.tau * 4.0)
    micro_v = 0.5 + 0.5 * np.sin(lu * math.tau * 4.0)

    h = np.where(twill, strand_u * (0.85 + 0.15 * micro_u), strand_v * (0.85 + 0.15 * micro_v))
    shimmer = np.where(twill, 0.14 + 0.09 * strand_u, 0.07 + 0.06 * strand_v)
    base_rgb = np.stack([shimmer * 0.92, shimmer * 0.96, shimmer * 1.08], axis=-1)
    base = np.clip(base_rgb * 255.0, 0, 255).astype(np.uint8)

    rough = np.where(twill, 0.18 + 0.10 * (1.0 - strand_u), 0.24 + 0.10 * (1.0 - strand_v))
    metal = np.full_like(rough, 0.28)
    normal = _height_to_normal(h, strength=4.2)

    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "carbon_base.png"), base),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "carbon_normal.png"), normal),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "carbon_mr.png"), _pack_mr(metal, rough)),
    }


def gen_rotor(size: int = 512) -> dict[str, str]:
    """Radially brushed steel brake rotor with 36 drilled holes/slots and heat tint rim."""
    u, v = _grid_uv(size)
    dx = (u - 0.5) * 2.0
    dy = (v - 0.5) * 2.0
    r = np.sqrt(dx * dx + dy * dy)
    ang = np.arctan2(dy, dx)

    # Radial brushing rings
    rings = 0.5 + 0.5 * np.sin(r * 210.0)
    fine = 0.5 + 0.5 * np.sin(r * 520.0 + _tile_noise(size, 11, 2, 8) * 1.5)
    disc_mask = (r > 0.34) & (r < 0.96)

    # 36 radial cross-drilled holes in 3 staggered bands + 6 swept cooling slots
    hole_mask = np.zeros_like(r)
    for bi, (rb, a_off) in enumerate(((0.52, 0.0), (0.68, 0.087), (0.83, 0.174))):
        for hi in range(12):
            ha = (hi / 12.0) * math.tau + a_off
            hx = math.cos(ha) * rb
            hy = math.sin(ha) * rb
            d2 = (dx - hx) ** 2 + (dy - hy) ** 2
            hole_mask = np.maximum(hole_mask, np.clip(1.0 - np.sqrt(d2) / 0.030, 0.0, 1.0) > 0.25)

    slot_phase = (ang * 6.0 / math.tau + r * 0.42) % 1.0
    slot_mask = ((slot_phase < 0.045) & (r > 0.46) & (r < 0.89)).astype(np.float32)
    cut = np.clip(hole_mask + slot_mask, 0.0, 1.0)

    # Heat tint gradient towards outer friction edge (steel blue / subtle gold)
    heat = np.clip((r - 0.72) / 0.26, 0.0, 1.0)
    sr = 0.72 + 0.08 * rings + 0.14 * heat * (1.0 - heat) * 4.0
    sg = 0.74 + 0.08 * rings - 0.05 * heat
    sb = 0.78 + 0.08 * rings + 0.16 * heat
    base_rgb = np.stack([sr, sg, sb], axis=-1)
    # Darken hat/hub & drilled holes
    hat_mask = (r <= 0.34)[..., None]
    base_rgb = np.where(hat_mask, np.array([0.18, 0.20, 0.24], dtype=np.float32), base_rgb)
    base_rgb *= (1.0 - cut[..., None] * 0.86)

    h = np.where(disc_mask, 0.78 + 0.06 * rings + 0.04 * fine - 0.72 * cut, 0.40)
    rough = np.where(disc_mask, 0.22 + 0.14 * (1.0 - fine) + 0.45 * cut, 0.55)
    metal = np.where(cut > 0.5, 0.30, 0.94)
    occ = np.clip(1.0 - cut * 0.80 - (r < 0.36).astype(np.float32) * 0.22, 0.15, 1.0)

    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "rotor_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "rotor_normal.png"), _height_to_normal(h, strength=5.0, tile=False)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "rotor_mr.png"), _pack_mr(metal, rough)),
        "occ": write_png_rgb(os.path.join(CACHE_DIR, "rotor_occ.png"), _gray_rgb(occ)),
    }


def gen_tire(size: int = 512) -> dict[str, str]:
    """Sport tire rubber micro-pores, V-grooves, circumferential water channels & sidewall ribs."""
    u, v = _grid_uv(size)
    pores = _tile_noise(size, 23, octaves=4, base_freq=16)

    # Central tread region u in [0.18..0.82], sidewalls outside
    center_dist = np.abs(u - 0.5)
    tread_mask = center_dist < 0.34
    # Circumferential rain channels
    ch = ((np.abs(center_dist - 0.07) < 0.016) | (np.abs(center_dist - 0.19) < 0.015)).astype(np.float32)
    # Angled V-tread sipes
    v_phase = (v * 20.0 + center_dist * 3.8) % 1.0
    sipe = ((v_phase < 0.16) & (center_dist > 0.025) & (center_dist < 0.33)).astype(np.float32)
    groove = np.clip(ch + sipe * 0.85, 0.0, 1.0) * tread_mask.astype(np.float32)

    # Sidewall ribbing / subtle lettering band
    rib = ((center_dist > 0.39) & (center_dist < 0.44) & (np.sin(v * math.tau * 36.0) > 0.25)).astype(np.float32)

    h = 0.72 - 0.56 * groove + 0.09 * rib + 0.08 * (pores - 0.5)
    lum = 0.105 + 0.035 * pores - 0.048 * groove + 0.032 * rib
    base = np.stack([lum * 0.96, lum * 0.98, lum * 1.03], axis=-1)
    rough = 0.68 + 0.18 * (1.0 - pores) + 0.10 * groove
    metal = np.full_like(rough, 0.02)
    occ = np.clip(1.0 - groove * 0.68, 0.28, 1.0)

    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "tire_base.png"), np.clip(base * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "tire_normal.png"), _height_to_normal(h, strength=6.0)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "tire_mr.png"), _pack_mr(metal, rough)),
        "occ": write_png_rgb(os.path.join(CACHE_DIR, "tire_occ.png"), _gray_rgb(occ)),
    }


def gen_alcantara(size: int = 512) -> dict[str, str]:
    """Soft suede / Alcantara microfiber grain for seats, steering wheel & dashboard."""
    n1 = _tile_noise(size, 37, octaves=4, base_freq=16)
    n2 = _tile_noise(size, 41, octaves=3, base_freq=32)
    grain = 0.6 * n1 + 0.4 * n2
    base_rgb = np.stack([0.09 + 0.06 * grain, 0.095 + 0.06 * grain, 0.115 + 0.065 * grain], axis=-1)
    rough = 0.84 + 0.14 * (1.0 - grain)
    metal = np.zeros_like(rough)
    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "alcantara_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "alcantara_normal.png"), _height_to_normal(grain, strength=2.4)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "alcantara_mr.png"), _pack_mr(metal, rough)),
    }


def gen_led_matrix(size: int = 512) -> dict[str, str]:
    """Hexagon reflector honeycomb + crisp LED matrix emitter cells."""
    u, v = _grid_uv(size)
    # Hex grid tiling approximation
    sx = u * 16.0
    sy = v * 14.0
    row = np.floor(sy)
    sx_shift = sx + 0.5 * (row % 2.0)
    fx = (sx_shift - np.floor(sx_shift)) - 0.5
    fy = (sy - row) - 0.5
    dist = np.sqrt(fx * fx + fy * fy)

    cell = np.clip(1.0 - dist / 0.42, 0.0, 1.0)
    rim = np.exp(-((dist - 0.36) / 0.07) ** 2)
    # Crisp horizontal LED segment bars inside reflector
    led_core = ((np.abs(fy) < 0.14) & (np.abs(fx) < 0.28) & (v > 0.28) & (v < 0.72)).astype(np.float32)

    base_rgb = np.stack([0.16 + 0.55 * rim + 0.30 * led_core, 0.19 + 0.60 * rim + 0.32 * led_core, 0.25 + 0.65 * rim + 0.35 * led_core], axis=-1)
    em_rgb = np.stack([0.78 * led_core + 0.14 * cell, 0.92 * led_core + 0.18 * cell, 1.0 * led_core + 0.24 * cell], axis=-1)
    h = 0.25 + 0.65 * rim + 0.35 * cell

    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "led_matrix_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "emissive": write_png_rgb(os.path.join(CACHE_DIR, "led_matrix_emissive.png"), np.clip(em_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "led_matrix_normal.png"), _height_to_normal(h, strength=5.0)),
    }


def gen_cliff_strata(size: int = 512) -> dict[str, str]:
    """Sedimentary rock strata layers with horizontal ledges and vertical fractures."""
    u, v = _grid_uv(size)
    n_warp = _tile_noise(size, 53, octaves=4, base_freq=4)
    n_fine = _tile_noise(size, 59, octaves=4, base_freq=16)
    band = v * 12.0 + n_warp * 2.2
    strata = 0.5 + 0.5 * np.sin(band * math.tau)
    ledge = np.power(strata, 0.65)
    crack = np.clip(1.0 - np.abs(np.sin((u * 9.0 + n_warp * 1.4) * math.pi)) * 9.0, 0.0, 1.0)
    h = np.clip(0.55 * ledge + 0.35 * n_fine - 0.38 * crack, 0.0, 1.0)

    r = 0.58 + 0.24 * ledge + 0.10 * (n_fine - 0.5) - 0.26 * crack
    g = 0.42 + 0.19 * ledge + 0.08 * (n_fine - 0.5) - 0.22 * crack
    b = 0.31 + 0.13 * ledge + 0.06 * (n_fine - 0.5) - 0.17 * crack
    base_rgb = np.stack([r, g, b], axis=-1)
    rough = np.clip(0.76 + 0.20 * (1.0 - ledge) + 0.10 * crack, 0.55, 0.98)
    metal = np.zeros_like(rough)
    occ = np.clip(0.45 + 0.55 * h - 0.30 * crack, 0.18, 1.0)

    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "cliff_strata_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "cliff_strata_normal.png"), _height_to_normal(h, strength=6.5)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "cliff_strata_mr.png"), _pack_mr(metal, rough)),
        "occ": write_png_rgb(os.path.join(CACHE_DIR, "cliff_strata_occ.png"), _gray_rgb(occ)),
    }


def gen_bark_palm(size: int = 512) -> dict[str, str]:
    """Horizontal ringed palm trunk bark with fibrous vertical striations."""
    u, v = _grid_uv(size)
    n = _tile_noise(size, 67, octaves=4, base_freq=8)
    rings = 0.5 + 0.5 * np.sin((v * 20.0 + n * 0.45) * math.tau)
    fibers = 0.5 + 0.5 * np.sin((u * 38.0 + n * 1.2) * math.tau)
    h = np.clip(0.62 * rings + 0.22 * fibers + 0.16 * n, 0.0, 1.0)
    base_rgb = np.stack([0.38 + 0.24 * h, 0.26 + 0.18 * h, 0.16 + 0.12 * h], axis=-1)
    rough = np.clip(0.76 + 0.18 * (1.0 - rings), 0.60, 0.96)
    occ = np.clip(0.48 + 0.52 * h, 0.25, 1.0)
    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "bark_palm_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "bark_palm_normal.png"), _height_to_normal(h, strength=6.0)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "bark_palm_mr.png"), _pack_mr(np.zeros_like(rough), rough)),
        "occ": write_png_rgb(os.path.join(CACHE_DIR, "bark_palm_occ.png"), _gray_rgb(occ)),
    }


def gen_bark_pine(size: int = 512) -> dict[str, str]:
    """Deeply fissured vertical conifer bark."""
    u, v = _grid_uv(size)
    n = _tile_noise(size, 71, octaves=4, base_freq=8)
    fissure = np.abs(np.sin((u * 14.0 + n * 1.8) * math.pi))
    plates = np.clip(0.5 + 0.5 * np.sin((v * 10.0 + n * 2.2) * math.pi), 0.0, 1.0)
    h = np.clip(0.60 * fissure + 0.22 * plates + 0.18 * n, 0.0, 1.0)
    base_rgb = np.stack([0.24 + 0.20 * h, 0.16 + 0.14 * h, 0.11 + 0.09 * h], axis=-1)
    rough = np.clip(0.80 + 0.16 * (1.0 - fissure), 0.65, 0.98)
    occ = np.clip(0.38 + 0.62 * h, 0.20, 1.0)
    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "bark_pine_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "bark_pine_normal.png"), _height_to_normal(h, strength=6.5)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "bark_pine_mr.png"), _pack_mr(np.zeros_like(rough), rough)),
        "occ": write_png_rgb(os.path.join(CACHE_DIR, "bark_pine_occ.png"), _gray_rgb(occ)),
    }


def gen_wood_plank(size: int = 512) -> dict[str, str]:
    """Weathered boardwalk / chalet timber planks with knots and seam grooves."""
    u, v = _grid_uv(size)
    n = _tile_noise(size, 79, octaves=4, base_freq=8)
    planks = 6.0
    pv = v * planks
    pid = np.floor(pv)
    lf = pv - pid
    seam = ((lf < 0.04) | (lf > 0.96)).astype(np.float32)
    grain = 0.5 + 0.5 * np.sin((lf * 16.0 + n * 2.4 + pid * 0.7) * math.tau)
    tint = 0.88 + 0.18 * np.sin(pid * 2.3)
    h = np.clip((0.68 + 0.20 * grain + 0.12 * n) * (1.0 - 0.72 * seam), 0.0, 1.0)
    base_rgb = np.stack([(0.48 + 0.18 * grain) * tint, (0.34 + 0.14 * grain) * tint, (0.21 + 0.09 * grain) * tint], axis=-1)
    base_rgb *= (1.0 - 0.65 * seam[..., None])
    rough = np.clip(0.64 + 0.20 * (1.0 - grain) + 0.15 * seam, 0.45, 0.96)
    occ = np.clip(1.0 - 0.65 * seam - 0.12 * (1.0 - grain), 0.25, 1.0)
    return {
        "base": write_png_rgb(os.path.join(CACHE_DIR, "wood_plank_base.png"), np.clip(base_rgb * 255.0, 0, 255)),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "wood_plank_normal.png"), _height_to_normal(h, strength=5.0)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "wood_plank_mr.png"), _pack_mr(np.zeros_like(rough), rough)),
        "occ": write_png_rgb(os.path.join(CACHE_DIR, "wood_plank_occ.png"), _gray_rgb(occ)),
    }


def gen_leaf_card(size: int = 512) -> dict[str, str]:
    """Natural broad-leaf twig sprig cluster with RGBA alpha cutout for glTF alphaMode=MASK."""
    u, v = _grid_uv(size)
    noise = _tile_noise(size, seed=77, octaves=4, base_freq=8)
    alpha = np.zeros((size, size), dtype=np.float32)
    h = np.zeros((size, size), dtype=np.float32)
    shade = np.zeros((size, size), dtype=np.float32)

    # Central woody stem
    stem_d = np.abs(u - 0.5 + 0.03 * np.sin(v * 6.0))
    stem_mask = (stem_d < 0.012) & (v > 0.06) & (v < 0.86)
    alpha = np.maximum(alpha, stem_mask.astype(np.float32))
    shade = np.where(stem_mask, 0.25, shade)

    rng = np.random.default_rng(42)
    leaves = [
        (0.50, 0.80, 0.00, 0.16, 0.085),
        (0.32, 0.68, 0.65, 0.17, 0.085),
        (0.68, 0.67, -0.68, 0.17, 0.085),
        (0.24, 0.50, 1.05, 0.18, 0.090),
        (0.76, 0.51, -1.02, 0.18, 0.090),
        (0.36, 0.34, 0.82, 0.17, 0.088),
        (0.64, 0.35, -0.80, 0.17, 0.088),
        (0.50, 0.54, 0.12, 0.15, 0.082),
        (0.28, 0.22, 1.15, 0.14, 0.072),
        (0.72, 0.21, -1.12, 0.14, 0.072),
        (0.42, 0.64, 0.42, 0.14, 0.075),
        (0.58, 0.60, -0.45, 0.14, 0.075),
        (0.46, 0.42, 0.28, 0.14, 0.078),
        (0.55, 0.25, -0.35, 0.13, 0.070),
    ]
    for cx, cy, ang, lx, ly in leaves:
        ca, sa = np.cos(ang), np.sin(ang)
        du = u - cx
        dv = v - cy
        lu = ca * du + sa * dv
        lv = -sa * du + ca * dv
        # Slightly serrated elliptical leaf silhouette with pointed tip
        taper = np.clip(1.0 - 0.38 * (lu / max(lx, 1e-4)), 0.45, 1.35)
        dist = np.sqrt((lu / lx) ** 2 + (lv / (ly * taper)) ** 2)
        dist += 0.04 * np.sin(np.arctan2(lv, lu) * 10.0)
        leaf_m = (dist <= 1.0).astype(np.float32)
        tone = float(rng.uniform(0.72, 1.16))
        vein = np.exp(-((lv / (ly * 0.12)) ** 2)) * 0.18
        local_h = np.clip(1.0 - dist * 0.65 + vein, 0.0, 1.0)
        alpha = np.maximum(alpha, leaf_m)
        h = np.where(leaf_m > 0.5, np.maximum(h, local_h), h)
        shade = np.where(leaf_m > 0.5, tone * (0.78 + 0.32 * local_h), shade)

    r = np.clip((0.15 + 0.16 * noise) * shade + 0.04 * stem_mask, 0.0, 1.0)
    g = np.clip((0.36 + 0.22 * noise) * shade - 0.08 * stem_mask, 0.0, 1.0)
    b = np.clip((0.11 + 0.09 * noise) * shade, 0.0, 1.0)
    rgba = np.stack([r, g, b, np.clip(alpha, 0.0, 1.0)], axis=-1) * 255.0
    rough = np.clip(0.56 + 0.24 * (1.0 - noise), 0.38, 0.88)
    return {
        "base": write_png_rgba(os.path.join(CACHE_DIR, "leaf_card_base.png"), rgba),
        "normal": write_png_rgb(os.path.join(CACHE_DIR, "leaf_card_normal.png"), _height_to_normal(h, strength=3.0, tile=False)),
        "mr": write_png_rgb(os.path.join(CACHE_DIR, "leaf_card_mr.png"), _pack_mr(np.zeros_like(rough), rough)),
    }


def generate_all(size: int = 512) -> dict[str, dict[str, str]]:
    os.makedirs(CACHE_DIR, exist_ok=True)
    return {
        "carbon": gen_carbon(size),
        "rotor": gen_rotor(size),
        "tire": gen_tire(size),
        "alcantara": gen_alcantara(size),
        "led_matrix": gen_led_matrix(size),
        "cliff_strata": gen_cliff_strata(size),
        "bark_palm": gen_bark_palm(size),
        "bark_pine": gen_bark_pine(size),
        "wood_plank": gen_wood_plank(size),
        "leaf_card": gen_leaf_card(size),
    }


def get_tex_paths(name: str) -> dict[str, str]:
    """Return cached PNG paths for a texture set, generating them on demand if missing."""
    expected_keys = {
        "carbon": ("base", "normal", "mr"),
        "rotor": ("base", "normal", "mr", "occ"),
        "tire": ("base", "normal", "mr", "occ"),
        "alcantara": ("base", "normal", "mr"),
        "led_matrix": ("base", "emissive", "normal"),
        "cliff_strata": ("base", "normal", "mr", "occ"),
        "bark_palm": ("base", "normal", "mr", "occ"),
        "bark_pine": ("base", "normal", "mr", "occ"),
        "wood_plank": ("base", "normal", "mr", "occ"),
        "leaf_card": ("base", "normal", "mr"),
    }
    keys = expected_keys[name]
    paths = {k: os.path.join(CACHE_DIR, f"{name}_{k}.png") for k in keys}
    if all(os.path.isfile(p) for p in paths.values()):
        return paths
    generators = {
        "carbon": gen_carbon,
        "rotor": gen_rotor,
        "tire": gen_tire,
        "alcantara": gen_alcantara,
        "led_matrix": gen_led_matrix,
        "cliff_strata": gen_cliff_strata,
        "bark_palm": gen_bark_palm,
        "bark_pine": gen_bark_pine,
        "wood_plank": gen_wood_plank,
        "leaf_card": gen_leaf_card,
    }
    return generators[name]()


if __name__ == "__main__":
    res = generate_all()
    total_files = sum(len(v) for v in res.values())
    print(f"Generated {total_files} procedural PBR textures in {CACHE_DIR}")
