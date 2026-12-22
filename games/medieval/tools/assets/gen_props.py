"""Generate 10 props & village decorations -> game/assets/models/props/."""

import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
from mathutils import Vector
import medieval_kit as kit


def build_crate_goods(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["oak_dark"], pal["bread_crust"], pal["apple_red"]]
    bm = bmesh.new()
    kit.add_box(bm, (0.55, 0.38, 0.04), (0, 0, 0.02), mat_idx=1)
    for sy in (-0.17, 0.17):
        kit.add_box(bm, (0.55, 0.04, 0.24), (0, sy, 0.14), mat_idx=0, bevel=0.006)
    for sx in (-0.255, 0.255):
        kit.add_box(bm, (0.04, 0.38, 0.24), (sx, 0, 0.14), mat_idx=0, bevel=0.006)
    for bx in (-0.14, 0.0, 0.14):
        kit.add_icosphere(bm, 0.09, 2, (bx, -0.05, 0.16), (1.1, 0.9, 0.7), mat_idx=2, smooth=True)
    for ax in (-0.12, 0.02, 0.15):
        kit.add_icosphere(bm, 0.055, 2, (ax, 0.08, 0.17), (1, 1, 1), mat_idx=3, smooth=True)
    kit.bmesh_to_object(bm, "CrateGoods", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_wheelbarrow(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["oak_dark"], pal["iron_dark"], pal["stone_quarry"]]
    bm = bmesh.new()
    # Basin + handles + legs + front spoked wheel + stone cargo
    kit.add_box(bm, (0.56, 0.65, 0.28), (0.0, 0.05, 0.34), (0.08, 0, 0), mat_idx=0, bevel=0.02)
    for sx in (-0.24, 0.24):
        kit.add_box(bm, (0.06, 1.15, 0.06), (sx, -0.08, 0.28), (0.12, 0, 0), mat_idx=1, bevel=0.01)
        kit.add_box(bm, (0.06, 0.06, 0.24), (sx, -0.28, 0.12), mat_idx=1)
    # Front wheel
    kit.add_cylinder(bm, 0.22, 0.22, 0.06, 16, (0.0, 0.48, 0.22), (0, math.pi * 0.5, 0), mat_idx=2)
    kit.add_cylinder(bm, 0.18, 0.18, 0.07, 16, (0.0, 0.48, 0.22), (0, math.pi * 0.5, 0), mat_idx=0)
    # Cargo
    kit.add_icosphere(bm, 0.22, 2, (0.0, 0.05, 0.46), (1.1, 1.2, 0.7), jitter=0.12, seed=4, mat_idx=3)
    kit.bmesh_to_object(bm, "Wheelbarrow", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_flour_sack(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["sack_linen"], pal["oak_dark"]]
    bm = bmesh.new()
    kit.add_flour_sack(bm, (0, 0, 0), 0.0, mat_sack=0, mat_tie=1)
    kit.bmesh_to_object(bm, "FlourSack", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_log_bundle(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["bark_brown"], pal["wood_light"], pal["iron_dark"]]
    bm = bmesh.new()
    for x, z in ((-0.11, 0.11), (0.11, 0.11), (0.0, 0.28)):
        kit.add_cylinder(bm, 0.10, 0.10, 0.90, 12, (x, 0, z), (math.pi * 0.5, 0, 0), mat_idx=0, smooth=True)
        kit.add_cylinder(bm, 0.09, 0.09, 0.91, 12, (x, 0, z), (math.pi * 0.5, 0, 0), mat_idx=1)
    for by in (-0.25, 0.25):
        kit.add_box(bm, (0.44, 0.04, 0.36), (0, by, 0.18), mat_idx=2, bevel=0.01)
    kit.bmesh_to_object(bm, "LogBundle", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_hammer_tool(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["iron_dark"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.022, 0.026, 0.34, 10, (0, 0, 0.17), mat_idx=0)
    kit.add_box(bm, (0.14, 0.07, 0.07), (0, 0, 0.34), mat_idx=1, bevel=0.01)
    kit.bmesh_to_object(bm, "HammerTool", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_lantern_post(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["iron_dark"], pal["window_glow"]]
    bm = bmesh.new()
    kit.add_box(bm, (0.14, 0.14, 2.35), (0, 0, 1.175), mat_idx=0, bevel=0.015)
    kit.add_box(bm, (0.10, 0.58, 0.10), (0, -0.26, 2.25), mat_idx=0, bevel=0.01)
    kit.add_box(bm, (0.08, 0.36, 0.08), (0, -0.16, 2.02), (0.78, 0, 0), mat_idx=0)
    kit.add_cylinder(bm, 0.015, 0.015, 0.22, 6, (0, -0.48, 2.12), mat_idx=1)
    kit.add_cylinder(bm, 0.12, 0.15, 0.26, 6, (0, -0.48, 1.88), mat_idx=2)
    kit.add_cylinder(bm, 0.02, 0.18, 0.12, 6, (0, -0.48, 2.05), mat_idx=1)
    kit.bmesh_to_object(bm, "LanternPost", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_fence_segment(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"]]
    bm = bmesh.new()
    kit.add_wooden_fence_run(bm, (-1.0, 0.0, 0.0), (1.0, 0.0, 0.0), mat_post=0, mat_rail=1, height=0.92, post_spacing=1.0)
    kit.bmesh_to_object(bm, "FenceSegment", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_stone_wall_segment(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_cobble"], pal["stone_dark"]]
    bm = bmesh.new()
    for row in range(3):
        z = 0.14 + row * 0.26
        for i in range(4):
            x = -0.75 + i * 0.50 + (0.08 if row % 2 else -0.08)
            kit.add_box(bm, (0.46, 0.42, 0.25), (x, 0, z), mat_idx=(i + row) % 2, bevel=0.04)
    kit.bmesh_to_object(bm, "StoneWallSegment", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_bench_wood(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"]]
    bm = bmesh.new()
    kit.add_box(bm, (1.45, 0.46, 0.07), (0, 0, 0.45), mat_idx=1, bevel=0.012)
    for sx in (-0.58, 0.58):
        kit.add_box(bm, (0.10, 0.42, 0.44), (sx, 0, 0.22), mat_idx=0, bevel=0.01)
    kit.bmesh_to_object(bm, "BenchWood", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_notice_board(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["roof_tile_a"], pal["awning_cream"]]
    bm = bmesh.new()
    for sx in (-0.55, 0.55):
        kit.add_box(bm, (0.12, 0.12, 1.85), (sx, 0, 0.925), mat_idx=0, bevel=0.01)
    kit.add_box(bm, (1.05, 0.08, 0.78), (0, 0, 1.25), mat_idx=1, bevel=0.01)
    for sy in (-0.28, 0.28):
        kit.add_box(bm, (1.35, 0.48, 0.07), (0, sy * 0.5, 1.88), (-sy * 0.55, 0, 0), mat_idx=2, bevel=0.01)
    for px, pz, rz in ((-0.28, 1.32, 0.05), (0.04, 1.22, -0.04), (0.30, 1.30, 0.08)):
        kit.add_box(bm, (0.22, 0.02, 0.28), (px, -0.05, pz), (0, rz, 0), mat_idx=3)
    kit.bmesh_to_object(bm, "NoticeBoard", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_hay_bale(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wheat_gold"], pal["wheat_stalk"], pal["oak_dark"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.48, 0.48, 0.92, 16, (0, 0, 0.48), (math.pi * 0.5, 0, 0), mat_idx=0, smooth=True)
    kit.add_cylinder(bm, 0.46, 0.46, 0.93, 14, (0, 0, 0.48), (math.pi * 0.5, 0, 0), mat_idx=1)
    for by in (-0.24, 0.24):
        kit.add_cylinder(bm, 0.495, 0.495, 0.035, 16, (0, by, 0.48), (math.pi * 0.5, 0, 0), mat_idx=2)
    kit.bmesh_to_object(bm, "HayBale", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_laundry_line(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["sack_linen"], pal["awning_cream"], pal["tunic_blue"]]
    bm = bmesh.new()
    for sx in (-1.35, 1.35):
        kit.add_cylinder(bm, 0.06, 0.05, 1.95, 8, (sx, 0, 0.975), mat_idx=0)
    # Sagging rope segments
    segs = 8
    for i in range(segs):
        t0, t1 = i / segs, (i + 1) / segs
        x0, x1 = -1.35 + t0 * 2.7, -1.35 + t1 * 2.7
        z0 = 1.85 - math.sin(t0 * math.pi) * 0.22
        z1 = 1.85 - math.sin(t1 * math.pi) * 0.22
        kit.add_branch_segment(bm, Vector((x0, 0, z0)), Vector((x1, 0, z1)), 0.012, 0.012, segs=5, mat_idx=0)
    for cx, cz, m, h in ((-0.72, 1.44, 2, 0.52), (0.0, 1.38, 3, 0.50), (0.68, 1.44, 1, 0.48)):
        kit.add_box(bm, (0.44, 0.04, h), (cx, 0, cz), mat_idx=m, bevel=0.01)
    kit.bmesh_to_object(bm, "LaundryLine", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_flower_bed_box(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["soil_dark"], pal["foliage_a"], pal["flower_red"], pal["flower_yellow"], pal["flower_white"]]
    bm = bmesh.new()
    kit.add_box(bm, (1.75, 0.72, 0.22), (0, 0, 0.11), mat_idx=0, bevel=0.015)
    kit.add_box(bm, (1.60, 0.58, 0.08), (0, 0, 0.21), mat_idx=1)
    for i in range(6):
        x = -0.62 + i * 0.25
        kit.add_icosphere(bm, 0.12, 1, (x, 0.0, 0.30), (1.1, 1.0, 0.8), jitter=0.12, seed=i + 40, mat_idx=2, smooth=True)
        kit.add_icosphere(bm, 0.055, 1, (x + 0.03, -0.06, 0.38), (1, 1, 0.8), mat_idx=3 + (i % 3), smooth=True)
    kit.bmesh_to_object(bm, "FlowerBedBox", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_bread_basket(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["oak_dark"], pal["bread_crust"], pal["apple_red"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.20, 0.26, 0.16, 12, (0, 0, 0.08), mat_idx=0)
    kit.add_cylinder(bm, 0.27, 0.27, 0.03, 12, (0, 0, 0.16), mat_idx=1)
    for bx, by in ((-0.08, -0.05), (0.08, -0.04), (0.0, 0.07)):
        kit.add_icosphere(bm, 0.085, 2, (bx, by, 0.19), (1.15, 0.85, 0.68), mat_idx=2, smooth=True)
    kit.add_icosphere(bm, 0.05, 1, (-0.11, 0.06, 0.20), (1, 1, 1), mat_idx=3, smooth=True)
    kit.bmesh_to_object(bm, "BreadBasket", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_axe_tool(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["iron_dark"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.020, 0.024, 0.56, 8, (0, 0, 0.28), mat_idx=0)
    kit.add_box(bm, (0.04, 0.16, 0.11), (0, 0.06, 0.51), mat_idx=1, bevel=0.008)
    kit.bmesh_to_object(bm, "AxeTool", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_scythe_tool(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["wood_warm"], pal["iron_dark"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.018, 0.020, 1.15, 8, (0, 0, 0.575), mat_idx=0)
    kit.add_box(bm, (0.025, 0.42, 0.06), (0.08, 0.18, 1.08), (0.0, 0.0, -0.35), mat_idx=1, bevel=0.005)
    kit.bmesh_to_object(bm, "ScytheTool", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_umbrella_prop(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["tunic_blue"], pal["awning_cream"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.016, 0.016, 0.72, 8, (0, 0, 0.36), mat_idx=0)
    kit.add_cylinder(bm, 0.46, 0.02, 0.18, 10, (0, 0, 0.68), mat_idx=1)
    kit.add_cylinder(bm, 0.465, 0.43, 0.03, 10, (0, 0, 0.60), mat_idx=2)
    kit.bmesh_to_object(bm, "UmbrellaProp", mats)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "props")
    os.makedirs(out_dir, exist_ok=True)
    build_crate_goods(os.path.join(out_dir, "crate_goods.glb"))
    build_wheelbarrow(os.path.join(out_dir, "wheelbarrow.glb"))
    build_flour_sack(os.path.join(out_dir, "flour_sack.glb"))
    build_log_bundle(os.path.join(out_dir, "log_bundle.glb"))
    build_hammer_tool(os.path.join(out_dir, "hammer_tool.glb"))
    build_lantern_post(os.path.join(out_dir, "lantern_post.glb"))
    build_fence_segment(os.path.join(out_dir, "fence_segment.glb"))
    build_stone_wall_segment(os.path.join(out_dir, "stone_wall_segment.glb"))
    build_bench_wood(os.path.join(out_dir, "bench_wood.glb"))
    build_notice_board(os.path.join(out_dir, "notice_board.glb"))
    build_hay_bale(os.path.join(out_dir, "hay_bale.glb"))
    build_laundry_line(os.path.join(out_dir, "laundry_line.glb"))
    build_flower_bed_box(os.path.join(out_dir, "flower_bed_box.glb"))
    build_bread_basket(os.path.join(out_dir, "bread_basket.glb"))
    build_axe_tool(os.path.join(out_dir, "axe_tool.glb"))
    build_scythe_tool(os.path.join(out_dir, "scythe_tool.glb"))
    build_umbrella_prop(os.path.join(out_dir, "umbrella_prop.glb"))
