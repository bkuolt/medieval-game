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
    n1 = tileable_fbm(size, 6, 4, 11)
    n2 = tileable_fbm(size, 24, 3, 22)
    # Warm stylized meadow green palette
    r = 68 + n1 * 34 + n2 * 18
    g = 112 + n1 * 42 + n2 * 22
    b = 42 + n1 * 18 + n2 * 10
    img = Image.fromarray(np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255)], axis=-1).astype(np.uint8), "RGB")

    # Toroidal painted blade strokes for crisp stylized feel
    draw = ImageDraw.Draw(img)
    rng = random.Random(101)
    for _ in range(900):
        x, y = rng.randrange(size), rng.randrange(size)
        dx, dy = rng.randint(-3, 3), rng.randint(-10, -4)
        col = (rng.randint(78, 122), rng.randint(135, 175), rng.randint(45, 72))
        for ox in (-size, 0, size):
            for oy in (-size, 0, size):
                if -20 <= x + ox <= size + 20 and -20 <= y + oy <= size + 20:
                    draw.line((x + ox, y + oy, x + ox + dx, y + oy + dy), fill=col, width=2)
    img.save(os.path.join(OUT_DIR, "terrain_grass.png"))


def make_terrain_dirt(size: int = 512):
    n1 = tileable_fbm(size, 5, 4, 33)
    n2 = tileable_fbm(size, 20, 3, 44)
    r = 116 + n1 * 38 + n2 * 20
    g = 89 + n1 * 30 + n2 * 16
    b = 58 + n1 * 20 + n2 * 12
    img = Image.fromarray(np.stack([np.clip(r, 0, 255), np.clip(g, 0, 255), np.clip(b, 0, 255)], axis=-1).astype(np.uint8), "RGB")
    draw = ImageDraw.Draw(img)
    rng = random.Random(202)
    for _ in range(550):
        x, y = rng.randrange(size), rng.randrange(size)
        rad = rng.randint(1, 4)
        v = rng.randint(95, 155)
        col = (v, int(v * 0.85), int(v * 0.68))
        for ox in (-size, 0, size):
            for oy in (-size, 0, size):
                if -10 <= x + ox <= size + 10 and -10 <= y + oy <= size + 10:
                    draw.ellipse((x + ox - rad, y + oy - rad, x + ox + rad, y + oy + rad), fill=col)
    img.save(os.path.join(OUT_DIR, "terrain_dirt.png"))


def make_terrain_cobble(size: int = 512):
    # Seamless Voronoi cobblestones
    rng = np.random.default_rng(55)
    cells = 8
    pts_x = (np.arange(cells)[None, :] + rng.uniform(0.18, 0.82, (cells, cells))) / cells
    pts_y = (np.arange(cells)[:, None] + rng.uniform(0.18, 0.82, (cells, cells))) / cells
    stone_shade = rng.uniform(0.84, 1.14, (cells, cells)).astype(np.float32)

    gy, gx = np.mgrid[0:size, 0:size].astype(np.float32) / size
    d1 = np.full((size, size), 99.0, dtype=np.float32)
    d2 = np.full((size, size), 99.0, dtype=np.float32)
    shade = np.ones((size, size), dtype=np.float32)

    for cy in range(cells):
        for cx in range(cells):
            px, py = pts_x[cy, cx], pts_y[cy, cx]
            dx = np.abs(gx - px)
            dy = np.abs(gy - py)
            dx = np.minimum(dx, 1.0 - dx)
            dy = np.minimum(dy, 1.0 - dy)
            dist = np.sqrt(dx * dx + dy * dy)
            mask1 = dist < d1
            d2 = np.where(mask1, d1, np.minimum(d2, dist))
            d1 = np.where(mask1, dist, d1)
            shade = np.where(mask1, stone_shade[cy, cx], shade)

    edge = np.clip((d2 - d1) * 48.0, 0.0, 1.0)
    grain = tileable_fbm(size, 16, 3, 66)
    stone_rgb = np.stack([
        (134 * shade + grain * 22),
        (128 * shade + grain * 20),
        (118 * shade + grain * 18),
    ], axis=-1)
    mortar_rgb = np.array([72, 66, 56], dtype=np.float32)
    rgb = mortar_rgb * (1.0 - edge[..., None]) + stone_rgb * edge[..., None]
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").save(os.path.join(OUT_DIR, "terrain_cobble.png"))


def make_terrain_rock(size: int = 512):
    n1 = tileable_fbm(size, 4, 5, 77)
    n2 = tileable_fbm(size, 12, 4, 88)
    strata = 0.5 + 0.5 * np.sin((np.mgrid[0:size, 0:size][0] / size) * math.tau * 5.0 + n1 * 4.0)
    val = 122 + n1 * 42 + n2 * 24 + strata * 16
    rgb = np.stack([val, val * 0.98, val * 0.94], axis=-1)
    Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8), "RGB").save(os.path.join(OUT_DIR, "terrain_rock.png"))


def _draw_grass_blades(draw: ImageDraw.ImageDraw, size: int, seed: int, count: int = 26):
    rng = random.Random(seed)
    for i in range(count):
        base_x = size * rng.uniform(0.14, 0.86)
        base_y = size * 0.98
        h = size * rng.uniform(0.45, 0.88)
        curve = size * rng.uniform(-0.18, 0.18)
        w_base = size * rng.uniform(0.025, 0.042)
        steps = 12
        pts_l, pts_r = [], []
        for s in range(steps + 1):
            t = s / steps
            cx = base_x + curve * (t ** 1.7)
            cy = base_y - h * t
            half_w = w_base * (1.0 - t) ** 0.85
            pts_l.append((cx - half_w, cy))
            pts_r.append((cx + half_w, cy))
        poly = pts_l + list(reversed(pts_r))
        # Rich stylized green variation
        g_col = (rng.randint(58, 98), rng.randint(115, 168), rng.randint(36, 62), 255)
        draw.polygon(poly, fill=g_col)


def make_billboard_grass(size: int = 512):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    _draw_grass_blades(draw, size, seed=301, count=28)
    img.save(os.path.join(OUT_DIR, "billboard_grass_tuft.png"))


def make_billboard_wildflower(size: int = 512):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    _draw_grass_blades(draw, size, seed=402, count=22)

    flowers = [
        (0.26, 0.34, (206, 46, 42, 255)),   # red poppy
        (0.46, 0.22, (66, 114, 210, 255)),  # cornflower blue
        (0.68, 0.30, (245, 240, 224, 255)), # white daisy
        (0.36, 0.48, (238, 192, 48, 255)),  # buttercup
        (0.76, 0.46, (212, 54, 48, 255)),   # red poppy
    ]
    for fx_n, fy_n, col in flowers:
        fx, fy = fx_n * size, fy_n * size
        draw.line((fx, size * 0.96, fx, fy), fill=(68, 125, 44, 255), width=5)
        pr = size * 0.042
        for k in range(6):
            ang = k * (math.tau / 6.0)
            px = fx + math.cos(ang) * pr * 1.15
            py = fy + math.sin(ang) * pr * 1.15
            draw.ellipse((px - pr, py - pr, px + pr, py + pr), fill=col)
        cr = size * 0.030
        draw.ellipse((fx - cr, fy - cr, fx + cr, fy + cr), fill=(242, 192, 46, 255))
    img.save(os.path.join(OUT_DIR, "billboard_wildflower.png"))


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
    # Soft outer golden glow + crisp segmented ring arcs (matching pics/image copy.png)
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


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    make_terrain_grass()
    make_terrain_dirt()
    make_terrain_cobble()
    make_terrain_rock()
    make_billboard_grass()
    make_billboard_wildflower()
    make_particle_smoke()
    make_particle_rain()
    make_particle_spark()
    make_selection_ring()
    make_particle_dust()
    print(f"Generated 11 textures in {OUT_DIR}")
