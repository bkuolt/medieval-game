#!/usr/bin/env python3
"""Generates a 1024x1024 (8x8 grid of 128x128) medieval UI icon atlas using Pillow."""
import math
import os
from PIL import Image, ImageDraw

ATLAS_SIZE = 1024
CELL = 128
COLS = 8


def cell_origin(idx: int):
    return (idx % COLS) * CELL, (idx // COLS) * CELL


def draw_badge_bg(draw: ImageDraw.ImageDraw, ox: int, oy: int, fill, border=(95, 68, 38, 255)):
    pad = 10
    draw.rounded_rectangle(
        [ox + pad, oy + pad, ox + CELL - pad, oy + CELL - pad],
        radius=22,
        fill=fill,
        outline=border,
        width=4,
    )


def main():
    img = Image.new("RGBA", (ATLAS_SIZE, ATLAS_SIZE), (0, 0, 0, 0))
    d = ImageDraw.Draw(img, "RGBA")

    # Helper to draw simple crisp shapes inside cell idx
    def poly(idx, pts, fill, outline=(35, 24, 14, 220), width=3):
        ox, oy = cell_origin(idx)
        d.polygon([(ox + x * CELL, oy + y * CELL) for x, y in pts], fill=fill, outline=outline)

    def ell(idx, x0, y0, x1, y1, fill, outline=(35, 24, 14, 220), width=3):
        ox, oy = cell_origin(idx)
        d.ellipse([ox + x0 * CELL, oy + y0 * CELL, ox + x1 * CELL, oy + y1 * CELL], fill=fill, outline=outline, width=width)

    def rect(idx, x0, y0, x1, y1, fill, outline=(35, 24, 14, 220), width=3, rad=6):
        ox, oy = cell_origin(idx)
        d.rounded_rectangle(
            [ox + x0 * CELL, oy + y0 * CELL, ox + x1 * CELL, oy + y1 * CELL],
            radius=rad,
            fill=fill,
            outline=outline,
            width=width,
        )

    def line(idx, x0, y0, x1, y1, fill, width=6):
        ox, oy = cell_origin(idx)
        d.line([ox + x0 * CELL, oy + y0 * CELL, ox + x1 * CELL, oy + y1 * CELL], fill=fill, width=width)

    # Subtle warm backgrounds for all 48 icons
    for i in range(48):
        ox, oy = cell_origin(i)
        draw_badge_bg(d, ox, oy, (58, 44, 30, 175))

    # 0: Logs
    rect(0, 0.18, 0.50, 0.78, 0.68, (128, 78, 38, 255))
    rect(0, 0.24, 0.34, 0.82, 0.52, (148, 92, 46, 255))
    ell(0, 0.72, 0.34, 0.86, 0.52, (205, 162, 102, 255))
    ell(0, 0.70, 0.50, 0.84, 0.68, (205, 162, 102, 255))

    # 1: Planks
    rect(1, 0.18, 0.26, 0.82, 0.42, (206, 158, 92, 255))
    rect(1, 0.22, 0.46, 0.84, 0.62, (192, 144, 80, 255))
    rect(1, 0.16, 0.66, 0.78, 0.82, (214, 168, 100, 255))

    # 2: RawStone
    poly(2, [(0.22, 0.74), (0.18, 0.46), (0.42, 0.22), (0.76, 0.32), (0.84, 0.68), (0.58, 0.80)], (138, 142, 148, 255))
    poly(2, [(0.42, 0.22), (0.76, 0.32), (0.58, 0.52), (0.34, 0.46)], (176, 180, 186, 255))

    # 3: CutStone
    rect(3, 0.20, 0.28, 0.80, 0.74, (175, 178, 182, 255), rad=4)
    line(3, 0.20, 0.51, 0.80, 0.51, (90, 92, 96, 255), 3)
    line(3, 0.50, 0.28, 0.50, 0.51, (90, 92, 96, 255), 3)

    # 4: IronOre
    poly(4, [(0.22, 0.74), (0.20, 0.42), (0.48, 0.22), (0.80, 0.38), (0.76, 0.76)], (86, 92, 104, 255))
    ell(4, 0.36, 0.38, 0.50, 0.52, (195, 132, 74, 255))
    ell(4, 0.54, 0.50, 0.68, 0.64, (215, 152, 90, 255))

    # 5: Coal
    poly(5, [(0.24, 0.72), (0.22, 0.44), (0.45, 0.24), (0.75, 0.36), (0.78, 0.72)], (44, 46, 52, 255))
    ell(5, 0.38, 0.36, 0.52, 0.48, (88, 92, 102, 255))

    # 6: Tools (Hammer)
    line(6, 0.30, 0.74, 0.66, 0.36, (158, 102, 54, 255), 9)
    rect(6, 0.46, 0.20, 0.78, 0.38, (182, 188, 198, 255), rad=4)

    # 7: Wheat
    for dx in (-0.12, 0.0, 0.12):
        line(7, 0.50 + dx * 0.5, 0.80, 0.50 + dx, 0.24, (226, 186, 68, 255), 6)
        ell(7, 0.44 + dx, 0.20, 0.56 + dx, 0.44, (242, 204, 86, 255), width=2)

    # 8: Flour
    ell(8, 0.26, 0.34, 0.74, 0.82, (236, 228, 210, 255))
    poly(8, [(0.38, 0.34), (0.32, 0.20), (0.68, 0.20), (0.62, 0.34)], (218, 206, 184, 255))

    # 9: Bread
    ell(9, 0.18, 0.38, 0.82, 0.76, (214, 146, 64, 255))
    ell(9, 0.24, 0.40, 0.76, 0.58, (236, 178, 92, 255), outline=None)

    # 10: Apples
    ell(10, 0.24, 0.30, 0.76, 0.80, (212, 48, 42, 255))
    ell(10, 0.52, 0.18, 0.72, 0.32, (82, 168, 62, 255))

    # 11: Vegetables (Carrot)
    poly(11, [(0.36, 0.34), (0.66, 0.34), (0.48, 0.82)], (236, 122, 34, 255))
    ell(11, 0.38, 0.18, 0.64, 0.36, (76, 166, 58, 255))

    # 12: Cheese
    poly(12, [(0.20, 0.70), (0.24, 0.36), (0.80, 0.48), (0.78, 0.74)], (242, 198, 54, 255))
    ell(12, 0.36, 0.52, 0.48, 0.64, (204, 152, 28, 255), width=2)
    ell(12, 0.58, 0.56, 0.68, 0.66, (204, 152, 28, 255), width=2)

    # 13: Fish
    ell(13, 0.24, 0.36, 0.74, 0.66, (124, 176, 212, 255))
    poly(13, [(0.70, 0.51), (0.86, 0.34), (0.86, 0.68)], (96, 148, 186, 255))
    ell(13, 0.32, 0.44, 0.39, 0.51, (30, 36, 42, 255), width=1)

    # 14: Population
    ell(14, 0.38, 0.20, 0.62, 0.44, (236, 206, 168, 255))
    poly(14, [(0.26, 0.80), (0.34, 0.46), (0.66, 0.46), (0.74, 0.80)], (94, 142, 186, 255))

    # 15: Moral / Happiness (Sun)
    ell(15, 0.28, 0.28, 0.72, 0.72, (246, 204, 64, 255))

    # 16..36: Buildings (House / Barn / Mill / Tower silhouettes with distinct roof colors)
    def house_icon(idx, roof_col, wall_col=(224, 210, 182, 255)):
        rect(idx, 0.24, 0.46, 0.76, 0.80, wall_col, rad=4)
        poly(idx, [(0.16, 0.48), (0.50, 0.20), (0.84, 0.48)], roof_col)

    house_icon(16, (198, 162, 84, 255))   # Cottage thatch
    house_icon(17, (186, 76, 52, 255))    # Cottage tile
    house_icon(18, (148, 56, 48, 255), (210, 202, 192, 255))  # Manor
    ell(19, 0.28, 0.42, 0.72, 0.78, (144, 148, 154, 255))     # Well
    house_icon(20, (212, 82, 62, 255))    # Market
    house_icon(21, (162, 92, 46, 255))    # Tavern
    rect(22, 0.16, 0.46, 0.84, 0.64, (152, 102, 54, 255))     # Bridge
    rect(23, 0.20, 0.30, 0.80, 0.76, (216, 178, 62, 255))     # Wheat field
    rect(24, 0.20, 0.30, 0.80, 0.76, (112, 162, 68, 255))     # Veg patch
    ell(25, 0.24, 0.22, 0.76, 0.70, (82, 156, 62, 255))       # Orchard
    ell(25, 0.38, 0.38, 0.50, 0.50, (216, 46, 42, 255), width=1)
    ell(26, 0.28, 0.40, 0.72, 0.74, (238, 234, 224, 255))     # Sheep pasture
    house_icon(27, (84, 134, 176, 255))   # Fishery
    house_icon(28, (176, 118, 64, 255))   # Windmill
    house_icon(29, (208, 122, 54, 255))   # Bakery
    house_icon(30, (118, 84, 48, 255))    # Woodcutter
    house_icon(31, (82, 126, 156, 255))   # Watermill
    house_icon(32, (132, 136, 144, 255))  # Quarry
    house_icon(33, (158, 162, 168, 255))  # Stonemason
    ell(34, 0.26, 0.34, 0.74, 0.78, (76, 68, 64, 255))        # Charcoal kiln
    house_icon(35, (92, 84, 96, 255))     # Blacksmith
    house_icon(36, (138, 98, 56, 255))    # Warehouse

    # 37..47: Tools & Actions
    poly(37, [(0.30, 0.22), (0.30, 0.74), (0.48, 0.58), (0.72, 0.58)], (236, 228, 206, 255))  # Select
    rect(38, 0.20, 0.34, 0.80, 0.66, (158, 118, 72, 255))     # Road dirt
    rect(39, 0.20, 0.34, 0.80, 0.66, (156, 158, 164, 255))    # Road cobble
    poly(40, [(0.20, 0.74), (0.50, 0.24), (0.80, 0.74)], (118, 176, 86, 255))  # Raise
    poly(41, [(0.20, 0.28), (0.50, 0.76), (0.80, 0.28)], (186, 116, 74, 255))  # Lower
    rect(42, 0.18, 0.44, 0.82, 0.58, (182, 174, 152, 255))    # Flatten
    rect(43, 0.22, 0.32, 0.78, 0.68, (146, 108, 66, 255))     # Fence/Wall
    ell(44, 0.36, 0.24, 0.64, 0.60, (252, 198, 78, 255))      # Lantern
    line(45, 0.26, 0.26, 0.74, 0.74, (218, 62, 54, 255), 10)  # Demolish
    line(45, 0.74, 0.26, 0.26, 0.74, (218, 62, 54, 255), 10)
    # 46: Feast (Golden crown/goblet)
    poly(46, [(0.22, 0.72), (0.20, 0.34), (0.38, 0.52), (0.50, 0.24), (0.62, 0.52), (0.80, 0.34), (0.78, 0.72)],
         (246, 198, 62, 255))
    # 47: Clock
    ell(47, 0.22, 0.22, 0.78, 0.78, (226, 214, 184, 255))
    line(47, 0.50, 0.50, 0.50, 0.30, (48, 36, 24, 255), 5)
    line(47, 0.50, 0.50, 0.66, 0.54, (48, 36, 24, 255), 4)

    out_dir = os.path.join(os.path.dirname(__file__), "..", "..", "assets", "textures")
    os.makedirs(out_dir, exist_ok=True)
    out_path = os.path.join(out_dir, "ui_icons_atlas.png")
    img.save(out_path, "PNG")
    print(f"Generated UI icon atlas: {out_path} ({ATLAS_SIZE}x{ATLAS_SIZE})")


if __name__ == "__main__":
    main()
