"""Generate seamless stylized terrain, billboard grass/flower, and effect textures -> game/assets/textures/."""

import math
import os
import random
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "textures")


def tileable_fbm(size: int, base_freq: int, octaves: int, seed: int) -> np.ndarray:
    """Generate seamless [0..1] tileable 2D FBM noise using periodic grid interpolation."""
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    y_idx, x_idx = np.mgrid[0:size, 0:size].astype(np.float32) / size

    for o in range(octaves):
        freq = base_freq * (2 ** o)
        grid = rng.random((freq, freq), dtype=np.float32)
        gx = x_idx * freq
        gy = y_idx * freq
        x0 = np.floor(gx).astype(np.int32) % freq
        y0 = np.floor(gy).astype(np.int32) % freq
        x1 = (x0 + 1) % freq
        y1 = (y0 + 1) % freq
        tx = gx - np.floor(gx)
        ty = gy - np.floor(gy)
        # Smoothstep
        sx = tx * tx * (3.0 - 2.0 * tx)
        sy = ty * ty * (3.0 - 2.0 * ty)

        v00 = grid[y0, x0]
        v10 = grid[y0, x1]
        v01 = grid[y1, x0]
        v11 = grid[y1, x1]
        ix0 = v00 * (1.0 - sx) + v10 * sx
        ix1 = v01 * (1.0 - sx) + v11 * sx
        acc += (ix0 * (1.0 - sy) + ix1 * sy) * amp
        norm += amp
        amp *= 0.5

    return np.clip(acc / norm, 0.0, 1.0)


def make_terrain_grass(size: int = 512):
    n_macro = tileable_fbm(size, 4, 4, 11)
    n_mid = tileable_fbm(size, 10, 4, 17)
    n_fine = tileable_fbm(size, 28, 3, 23)
    # Rich painterly meadow palette (olive-moss -> lush clover -> sunlit warm meadow)
    mix_warm = np.clip(n_macro * 0.65 + n_mid * 0.35, 0.0, 1.0)
    r = 62 + mix_warm * 44 + n_fine * 16
    g = 104 + mix_warm * 48 + n_fine * 18
    b = 34 + mix_warm * 20 + n_fine * 8
    rgb = np.stack([r, g, b], axis=-1)

    # Subtle clover & soft grass tuft patches (organic anti-aliased splotches, no pixel confetti)
    img = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB")
    overlay = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    odraw = ImageDraw.Draw(overlay)
    rng = random.Random(101)
    for _ in range(420):
        x, y = rng.randrange(size), rng.randrange(size)
        rx = rng.randint(4, 11)
        ry = rng.randint(3, 8)
        bright = rng.random() > 0.45
        col = (rng.randint(96, 128), rng.randint(142, 172), rng.randint(46, 68), 36) if bright else (rng.randint(50, 72), rng.randint(88, 116), rng.randint(28, 44), 40)
        for ox in (-size, 0, size):
            for oy in (-size, 0, size):
                if -20 <= x + ox <= size + 20 and -20 <= y + oy <= size + 20:
                    odraw.ellipse((x + ox - rx, y + oy - ry, x + ox + rx, y + oy + ry), fill=col)
    overlay = overlay.filter(ImageFilter.GaussianBlur(radius=3.6))
    img = Image.alpha_composite(img.convert("RGBA"), overlay).convert("RGB")
    img.save(os.path.join(OUT_DIR, "terrain_grass.png"))


def make_terrain_dirt(size: int = 512):
    n1 = tileable_fbm(size, 4, 4, 33)
    n2 = tileable_fbm(size, 14, 4, 44)
    n3 = tileable_fbm(size, 32, 3, 49)
    # Warm compacted village earth path
    r = 126 + n1 * 34 + n2 * 18 + n3 * 10
    g = 98 + n1 * 28 + n2 * 15 + n3 * 8
    b = 64 + n1 * 18 + n2 * 10 + n3 * 6
    img = Image.fromarray(np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255)], axis=-1).astype(np.uint8), "RGB")

    # Soft embedded pebbles (feathered, low contrast, no polka dots)
    overlay = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    odraw = ImageDraw.Draw(overlay)
    rng = random.Random(202)
    for _ in range(360):
        x, y = rng.randrange(size), rng.randrange(size)
        rx, ry = rng.randint(2, 5), rng.randint(1, 4)
        v = rng.randint(105, 162)
        col = (v, int(v * 0.84), int(v * 0.66), 75)
        for ox in (-size, 0, size):
            for oy in (-size, 0, size):
                if -10 <= x + ox <= size + 10 and -10 <= y + oy <= size + 10:
                    odraw.ellipse((x + ox - rx, y + oy - ry, x + ox + rx, y + oy + ry), fill=col)
    overlay = overlay.filter(ImageFilter.GaussianBlur(radius=0.8))
    Image.alpha_composite(img.convert("RGBA"), overlay).convert("RGB").save(os.path.join(OUT_DIR, "terrain_dirt.png"))


def make_terrain_cobble(size: int = 512):
    # Warm village flagstones with soft rounded edges and earthy mortar
    rng = np.random.default_rng(55)
    cells = 7
    pts_x = (np.arange(cells)[None, :] + rng.uniform(0.20, 0.80, (cells, cells))) / cells
    pts_y = (np.arange(cells)[:, None] + rng.uniform(0.20, 0.80, (cells, cells))) / cells
    stone_shade = rng.uniform(0.84, 1.14, (cells, cells)).astype(np.float32)
    stone_warmth = rng.uniform(-8.0, 10.0, (cells, cells)).astype(np.float32)

    gy, gx = np.mgrid[0:size, 0:size].astype(np.float32) / size
    d1 = np.full((size, size), 99.0, dtype=np.float32)
    d2 = np.full((size, size), 99.0, dtype=np.float32)
    shade = np.ones((size, size), dtype=np.float32)
    warmth = np.zeros((size, size), dtype=np.float32)

    for cy in range(cells):
        for cx in range(cells):
            px, py = pts_x[cy, cx], pts_y[cy, cx]
            dx = np.minimum(np.abs(gx - px), 1.0 - np.abs(gx - px))
            dy = np.minimum(np.abs(gy - py), 1.0 - np.abs(gy - py))
            dist = np.sqrt(dx * dx + dy * dy)
            mask1 = dist < d1
            d2 = np.where(mask1, d1, np.minimum(d2, dist))
            d1 = np.where(mask1, dist, d1)
            shade = np.where(mask1, stone_shade[cy, cx], shade)
            warmth = np.where(mask1, stone_warmth[cy, cx], warmth)

    edge = np.clip((d2 - d1) * 34.0, 0.0, 1.0) ** 0.75
    dome = np.clip(1.0 - (d1 * cells) ** 2 * 0.28, 0.82, 1.05)
    grain = tileable_fbm(size, 18, 3, 66)
    stone_rgb = np.stack([
        (146 * shade * dome + grain * 20 + warmth),
        (138 * shade * dome + grain * 18 + warmth * 0.5),
        (124 * shade * dome + grain * 16 - warmth * 0.4),
    ], axis=-1)
    mortar_rgb = np.array([82, 76, 60], dtype=np.float32)
    rgb = mortar_rgb * (1.0 - edge[..., None]) + stone_rgb * edge[..., None]
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").save(os.path.join(OUT_DIR, "terrain_cobble.png"))


def make_terrain_rock(size: int = 512):
    # Faceted quarry cliff rock with cracks & subtle moss pockets
    rng = np.random.default_rng(79)
    cells = 6
    pts_x = (np.arange(cells)[None, :] + rng.uniform(0.15, 0.85, (cells, cells))) / cells
    pts_y = (np.arange(cells)[:, None] + rng.uniform(0.15, 0.85, (cells, cells))) / cells
    facet_shade = rng.uniform(0.76, 1.16, (cells, cells)).astype(np.float32)

    gy, gx = np.mgrid[0:size, 0:size].astype(np.float32) / size
    warp_x = (tileable_fbm(size, 6, 3, 71) - 0.5) * 0.06
    warp_y = (tileable_fbm(size, 6, 3, 72) - 0.5) * 0.06
    wx = (gx + warp_x) % 1.0
    wy = (gy + warp_y) % 1.0

    d1 = np.full((size, size), 99.0, dtype=np.float32)
    d2 = np.full((size, size), 99.0, dtype=np.float32)
    shade = np.ones((size, size), dtype=np.float32)
    for cy in range(cells):
        for cx in range(cells):
            px, py = pts_x[cy, cx], pts_y[cy, cx]
            dx = np.minimum(np.abs(wx - px), 1.0 - np.abs(wx - px))
            dy = np.minimum(np.abs(wy - py), 1.0 - np.abs(wy - py))
            dist = np.sqrt(dx * dx + dy * dy)
            mask1 = dist < d1
            d2 = np.where(mask1, d1, np.minimum(d2, dist))
            d1 = np.where(mask1, dist, d1)
            shade = np.where(mask1, facet_shade[cy, cx], shade)

    crack = np.clip((d2 - d1) * 42.0, 0.0, 1.0)
    grain = tileable_fbm(size, 16, 4, 88)
    moss = np.clip((tileable_fbm(size, 5, 3, 93) - 0.58) * 3.0, 0.0, 0.65)
    base_v = (122 * shade + grain * 28) * (0.58 + 0.42 * crack)
    rock_rgb = np.stack([base_v * 0.99, base_v * 0.97, base_v * 0.92], axis=-1)
    moss_rgb = np.array([82.0, 108.0, 56.0], dtype=np.float32)
    rgb = rock_rgb * (1.0 - moss[..., None]) + moss_rgb * moss[..., None]
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").save(os.path.join(OUT_DIR, "terrain_rock.png"))


def _draw_grass_blades(draw: ImageDraw.ImageDraw, size: int, seed: int, count: int = 24):
    rng = random.Random(seed)
    for _ in range(count):
        base_x = size * rng.uniform(0.18, 0.82)
        base_y = size * 0.99
        h = size * rng.uniform(0.38, 0.78)
        curve = size * rng.uniform(-0.18, 0.18)
        w_base = size * rng.uniform(0.022, 0.036)
        hue_shift = rng.uniform(0.88, 1.14)
        segs = 28
        for s in range(segs):
            t0 = s / segs
            t1 = (s + 1) / segs
            x0 = base_x + curve * (t0 ** 1.7)
            y0 = base_y - h * t0
            x1 = base_x + curve * (t1 ** 1.7)
            y1 = base_y - h * t1
            hw0 = w_base * ((1.0 - t0) ** 0.85)
            hw1 = w_base * ((1.0 - t1) ** 0.85)
            # Strong vertical AO gradient: dark root at ground -> sunny warm blade tips
            tm = 0.5 * (t0 + t1)
            r = int(np.clip((42 + tm * 86) * hue_shift, 20, 220))
            g = int(np.clip((72 + tm * 108) * hue_shift, 35, 235))
            b = int(np.clip((24 + tm * 38) * hue_shift, 12, 130))
            draw.polygon([(x0 - hw0, y0), (x0 + hw0, y0), (x1 + hw1, y1), (x1 - hw1, y1)], fill=(r, g, b, 255))


def make_billboard_grass(size: int = 512):
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    _draw_grass_blades(draw, ss, seed=301, count=26)
    img.resize((size, size), Image.Resampling.LANCZOS).save(os.path.join(OUT_DIR, "billboard_grass_tuft.png"))


def make_billboard_wildflower(size: int = 512):
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    _draw_grass_blades(draw, ss, seed=402, count=22)

    flowers = [
        (0.28, 0.42, (238, 198, 56, 255)),  # warm buttercup
        (0.46, 0.30, (246, 240, 222, 255)), # cream chamomile
        (0.65, 0.38, (118, 152, 222, 255)), # soft periwinkle
        (0.38, 0.56, (246, 240, 222, 255)), # cream chamomile
        (0.56, 0.52, (206, 62, 52, 255)),   # small meadow poppy
        (0.74, 0.54, (238, 198, 56, 255)),  # buttercup
    ]
    for fx_n, fy_n, col in flowers:
        fx, fy = fx_n * ss, fy_n * ss
        draw.line((fx, ss * 0.96, fx, fy), fill=(62, 110, 38, 255), width=7)
        pr = ss * 0.028
        for k in range(6):
            ang = k * (math.tau / 6.0)
            px = fx + math.cos(ang) * pr * 1.15
            py = fy + math.sin(ang) * pr * 1.15
            draw.ellipse((px - pr, py - pr, px + pr, py + pr), fill=col)
        cr = ss * 0.020
        draw.ellipse((fx - cr, fy - cr, fx + cr, fy + cr), fill=(235, 178, 38, 255))
    img.resize((size, size), Image.Resampling.LANCZOS).save(os.path.join(OUT_DIR, "billboard_wildflower.png"))


def make_particle_smoke(size: int = 256):
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    alpha = np.zeros((size, size), dtype=np.float32)
    lobes = [(0.50, 0.50, 0.32), (0.38, 0.44, 0.24), (0.62, 0.46, 0.23), (0.48, 0.34, 0.22), (0.52, 0.62, 0.22)]
    for lx, ly, lr in lobes:
        d = np.sqrt((x - lx) ** 2 + (y - ly) ** 2) / lr
        alpha = np.maximum(alpha, np.clip(1.0 - d * d, 0.0, 1.0) ** 1.6)
    n = tileable_fbm(size, 6, 3, 91)
    alpha = np.clip(alpha * (0.78 + 0.28 * n), 0.0, 1.0)
    # Warm sunlit top highlight, cool base
    shade = np.clip(232 + (0.5 - y) * 30 + n * 15, 195, 255)
    rgba = np.stack([shade, shade * 0.98, shade * 0.95, alpha * 235], axis=-1)
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT_DIR, "particle_smoke.png"))


def make_particle_rain():
    w, h = 64, 256
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    cx = w * 0.5 + (y / h - 0.5) * 6.0
    dx = np.abs(x - cx) / 5.0
    dy = np.abs(y / h - 0.5) * 2.0
    a = np.clip(1.0 - dx * dx, 0.0, 1.0) * np.clip(1.0 - dy ** 2.2, 0.0, 1.0)
    rgba = np.stack([np.full_like(a, 210), np.full_like(a, 226), np.full_like(a, 245), a * 185], axis=-1)
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT_DIR, "particle_rain_drop.png"))


def make_particle_spark(size: int = 128):
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size
    d = np.sqrt((x - 0.5) ** 2 + (y - 0.5) ** 2) * 2.0
    core = np.clip(1.0 - d, 0.0, 1.0) ** 2.4
    r = 255 * np.ones_like(core)
    g = 120 + 135 * core
    b = 30 + 160 * (core ** 2)
    rgba = np.stack([r, g, b, core * 255], axis=-1)
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT_DIR, "particle_spark.png"))


def make_selection_ring(size: int = 512):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    c = size * 0.5
    r_out = size * 0.43
    # Soft outer golden glow + crisp segmented ring arcs (matching pics/concept_bakery_selection.png)
    glow = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    gdraw = ImageDraw.Draw(glow)
    gdraw.ellipse((c - r_out, c - r_out, c + r_out, c + r_out), outline=(255, 225, 115, 210), width=16)
    glow = glow.filter(ImageFilter.GaussianBlur(radius=9))
    img = Image.alpha_composite(img, glow)
    draw = ImageDraw.Draw(img)

    # 8 segmented crisp golden arcs + 4 cardinal directional triangles
    for i in range(8):
        start_deg = i * 45 + 7
        end_deg = (i + 1) * 45 - 7
        draw.arc((c - r_out, c - r_out, c + r_out, c + r_out), start=start_deg, end=end_deg, fill=(255, 240, 165, 255), width=7)
    for k in range(4):
        ang = k * (math.pi * 0.5)
        tip = (c + math.cos(ang) * (r_out + 24), c + math.sin(ang) * (r_out + 24))
        p1 = (c + math.cos(ang - 0.05) * (r_out + 6), c + math.sin(ang - 0.05) * (r_out + 6))
        p2 = (c + math.cos(ang + 0.05) * (r_out + 6), c + math.sin(ang + 0.05) * (r_out + 6))
        draw.polygon([tip, p1, p2], fill=(255, 232, 140, 255))

    img.save(os.path.join(OUT_DIR, "selection_ring.png"))


def make_particle_dust(size: int = 256):
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) / size - 0.5
    r = np.hypot(x, y) * 2.0
    n = tileable_fbm(size, 5, 3, 91)
    alpha = np.clip((1.0 - r) * 1.45 - (1.0 - n) * 0.35, 0.0, 1.0)
    alpha = (alpha ** 1.4) * 210.0
    col = np.full((size, size, 3), 224.0, dtype=np.float32)
    col[..., 1] = 212.0
    col[..., 2] = 190.0
    rgba = np.concatenate([col, alpha[..., None]], axis=-1)
    Image.fromarray(np.clip(rgba, 0, 255).astype(np.uint8), "RGBA").save(os.path.join(OUT_DIR, "particle_dust.png"))


def _make_painted_leaf_texture(filename: str, base_rgb: tuple[int, int, int], lit_rgb: tuple[int, int, int],
                               shadow_rgb: tuple[int, int, int], seed: int, size: int = 256):
    n = tileable_fbm(size, 6, 3, seed)
    bg = np.stack([
        shadow_rgb[0] + n * (base_rgb[0] - shadow_rgb[0]),
        shadow_rgb[1] + n * (base_rgb[1] - shadow_rgb[1]),
        shadow_rgb[2] + n * (base_rgb[2] - shadow_rgb[2]),
    ], axis=-1)
    img = Image.fromarray(np.clip(bg, 0, 255).astype(np.uint8), "RGB")
    draw = ImageDraw.Draw(img)
    rng = random.Random(seed + 13)
    # Paint hundreds of crisp overlapping shaded leaves (dark bottom -> sunlit upper tip)
    for i in range(460):
        x, y = rng.randrange(size), rng.randrange(size)
        rx = rng.randint(6, 13)
        ry = rng.randint(4, 9)
        t = (i % 10) / 9.0
        c_r = int(shadow_rgb[0] * (1.0 - t) + lit_rgb[0] * t)
        c_g = int(shadow_rgb[1] * (1.0 - t) + lit_rgb[1] * t)
        c_b = int(shadow_rgb[2] * (1.0 - t) + lit_rgb[2] * t)
        rim_r = min(255, int(c_r * 1.15))
        rim_g = min(255, int(c_g * 1.14))
        rim_b = min(255, int(c_b * 1.08))
        for ox in (-size, 0, size):
            for oy in (-size, 0, size):
                if -20 <= x + ox <= size + 20 and -20 <= y + oy <= size + 20:
                    draw.ellipse((x + ox - rx, y + oy - ry + 2, x + ox + rx, y + oy + ry + 2),
                                 fill=(int(shadow_rgb[0] * 0.78), int(shadow_rgb[1] * 0.80), int(shadow_rgb[2] * 0.76)))
                    draw.ellipse((x + ox - rx, y + oy - ry, x + ox + rx, y + oy + ry),
                                 fill=(c_r, c_g, c_b), outline=(rim_r, rim_g, rim_b))
    img.save(os.path.join(OUT_DIR, filename))


def make_foliage_and_bark_textures(size: int = 256):
    _make_painted_leaf_texture("foliage_leaf_deep.png", (52, 92, 34), (78, 124, 48), (30, 58, 20), seed=511, size=size)
    _make_painted_leaf_texture("foliage_leaf_canopy.png", (74, 120, 44), (114, 162, 62), (42, 76, 26), seed=512, size=size)
    _make_painted_leaf_texture("foliage_leaf_warm.png", (98, 144, 52), (144, 184, 72), (56, 92, 32), seed=513, size=size)
    _make_painted_leaf_texture("foliage_pine_bough.png", (40, 78, 42), (66, 114, 58), (22, 48, 24), seed=514, size=size)
    _make_painted_leaf_texture("foliage_birch_canopy.png", (112, 158, 64), (162, 198, 82), (68, 108, 40), seed=515, size=size)

    # Oak bark (warm vertical furrowed grooves)
    nb1 = tileable_fbm(size, 4, 4, 601)
    nb2 = tileable_fbm(size, 24, 3, 602)
    gy, gx = np.mgrid[0:size, 0:size].astype(np.float32) / size
    furrow = 0.5 + 0.5 * np.sin(gx * math.tau * 12.0 + nb1 * 5.0)
    v = 0.55 + 0.30 * furrow + 0.15 * nb2
    oak_rgb = np.stack([98 * v, 68 * v, 42 * v], axis=-1)
    Image.fromarray(np.clip(oak_rgb, 0, 255).astype(np.uint8), "RGB").save(os.path.join(OUT_DIR, "bark_oak.png"))

    # Birch bark (creamy white with dark horizontal lenticel bands)
    nb3 = tileable_fbm(size, 6, 3, 603)
    birch_base = np.stack([224 - nb3 * 22, 219 - nb3 * 22, 206 - nb3 * 24], axis=-1)
    bimg = Image.fromarray(np.clip(birch_base, 0, 255).astype(np.uint8), "RGB")
    bdraw = ImageDraw.Draw(bimg)
    rng = random.Random(604)
    for _ in range(95):
        x, y = rng.randrange(size), rng.randrange(size)
        w, h = rng.randint(14, 48), rng.randint(2, 5)
        col = (rng.randint(42, 68), rng.randint(38, 58), rng.randint(32, 48))
        for ox in (-size, 0, size):
            bdraw.rounded_rectangle((x + ox, y, x + ox + w, y + h), radius=2, fill=col)
    bimg.save(os.path.join(OUT_DIR, "bark_birch.png"))


def make_foliage_leaf_card(size: int = 256):
    """Alpha-masked painted leaf sprig cluster for natural lacy tree canopy silhouettes."""
    ss = size * 2
    img = Image.new("RGBA", (ss, ss), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    rng = random.Random(719)
    cx, cy = ss * 0.5, ss * 0.52
    # Subtle inner woody twigs
    for ang_deg in (-42, -12, 18, 46):
        rad = math.radians(ang_deg - 90)
        ex = cx + math.cos(rad) * ss * 0.32
        ey = cy + math.sin(rad) * ss * 0.32
        draw.line((cx, cy + ss * 0.14, ex, ey), fill=(72, 52, 34, 255), width=6)
    # 54 overlapping shaded leaf ovals radiating outward
    for i in range(54):
        ang = rng.uniform(0, math.tau)
        dist = rng.uniform(0.0, ss * 0.34)
        lx = cx + math.cos(ang) * dist
        ly = cy + math.sin(ang) * dist * 0.92
        rx = rng.randint(int(ss * 0.055), int(ss * 0.095))
        ry = rng.randint(int(ss * 0.038), int(ss * 0.068))
        # Sunlit upper leaves vs deeper inner leaves
        sun = np.clip(1.0 - ly / ss + rng.uniform(-0.15, 0.25), 0.0, 1.0)
        col = (
            int(44 + sun * 76),
            int(84 + sun * 92),
            int(28 + sun * 42),
            255,
        )
        shade = (int(col[0] * 0.72), int(col[1] * 0.74), int(col[2] * 0.70), 255)
        draw.ellipse((lx - rx, ly - ry + 4, lx + rx, ly + ry + 4), fill=shade)
        draw.ellipse((lx - rx, ly - ry, lx + rx, ly + ry), fill=col)
    img.resize((size, size), Image.Resampling.LANCZOS).save(os.path.join(OUT_DIR, "foliage_leaf_card.png"))


def make_rock_granite(size: int = 256):
    n1 = tileable_fbm(size, 5, 4, 811)
    n2 = tileable_fbm(size, 18, 3, 812)
    val = 118 + n1 * 48 + n2 * 24
    rgb = np.stack([val * 1.00, val * 0.98, val * 0.93], axis=-1)
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").save(os.path.join(OUT_DIR, "rock_granite.png"))


def make_villager_atlas(size: int = 512):
    """4-quadrant stylized character atlas: [TL=Face, TR=BeardFace, BL=WovenCloth, BR=Leather/Apron]."""
    img = Image.new("RGBA", (size, size), (226, 175, 136, 255))
    draw = ImageDraw.Draw(img)
    half = size // 2

    def draw_face(ox: int, oy: int, bearded: bool):
        # Warm skin base + rosy cheeks + soft forehead/jaw gradient
        draw.rectangle((ox, oy, ox + half, oy + half), fill=(228, 176, 136, 255))
        draw.ellipse((ox + 26, oy + 128, ox + 88, oy + 174), fill=(224, 132, 114, 140))
        draw.ellipse((ox + half - 88, oy + 128, ox + half - 26, oy + 174), fill=(224, 132, 114, 140))
        # Expressive painted eyes (sclera + dark iris + bright specular glint)
        for ex in (ox + int(half * 0.33), ox + int(half * 0.67)):
            ey = oy + int(half * 0.44)
            draw.ellipse((ex - 16, ey - 12, ex + 16, ey + 12), fill=(248, 244, 238, 255))
            draw.ellipse((ex - 10, ey - 10, ex + 10, ey + 10), fill=(48, 36, 28, 255))
            draw.ellipse((ex - 5, ey - 7, ex + 1, ey - 1), fill=(255, 255, 255, 255))
            # Soft eyebrow
            draw.arc((ex - 20, ey - 30, ex + 20, ey - 8), start=195, end=345, fill=(92, 62, 42, 255), width=5)
        # Warm smile
        draw.arc((ox + half // 2 - 26, oy + int(half * 0.60), ox + half // 2 + 26, oy + int(half * 0.75)),
                 start=15, end=165, fill=(146, 74, 62, 255), width=4)
        if bearded:
            draw.chord((ox + 26, oy + int(half * 0.54), ox + half - 26, oy + half - 14),
                       start=0, end=180, fill=(102, 72, 46, 240))

    draw_face(0, 0, bearded=False)
    draw_face(half, 0, bearded=True)

    # Bottom-left: woven linen cloth fold shading
    n_cloth = tileable_fbm(half, 8, 3, 901)
    weave_y = np.mgrid[0:half, 0:half][1] % 4 == 0
    cloth_v = 205 + n_cloth * 34 - weave_y * 10.0
    cloth_rgb = np.stack([cloth_v, cloth_v * 0.98, cloth_v * 0.94, np.full_like(cloth_v, 255.0)], axis=-1)
    img.paste(Image.fromarray(np.clip(cloth_rgb, 0, 255).astype(np.uint8), "RGBA"), (0, half))

    # Bottom-right: leather/apron grain + subtle flour/soot texture
    n_leather = tileable_fbm(half, 10, 4, 902)
    lv = 175 + n_leather * 52
    l_rgb = np.stack([lv * 1.0, lv * 0.94, lv * 0.86, np.full_like(lv, 255.0)], axis=-1)
    l_img = Image.fromarray(np.clip(l_rgb, 0, 255).astype(np.uint8), "RGBA")
    ldraw = ImageDraw.Draw(l_img)
    for sy in range(18, half, 28):
        ldraw.line((10, sy, half - 10, sy), fill=(110, 82, 54, 70), width=2)
    img.paste(l_img, (half, half))

    img.save(os.path.join(OUT_DIR, "villager_atlas.png"))


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    make_terrain_grass()
    make_terrain_dirt()
    make_terrain_cobble()
    make_terrain_rock()
    make_billboard_grass()
    make_billboard_wildflower()
    make_foliage_and_bark_textures()
    make_foliage_leaf_card()
    make_rock_granite()
    make_villager_atlas()
    make_particle_smoke()
    make_particle_rain()
    make_particle_spark()
    make_selection_ring()
    make_particle_dust()
    print(f"Generated textures in {OUT_DIR}")
