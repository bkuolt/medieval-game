"""Generate 9 additional high-poly trees, bushes & flowering shrubs -> game/assets/models/natur/*.glb."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Vector
import medieval_kit as kit

OUT_DIR = os.path.join(ROOT_DIR, "assets", "models", "natur")
TEX_DIR = os.path.join(ROOT_DIR, "assets", "textures")


def _make_tex_mat(name: str, tex_file: str, roughness: float = 0.78) -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(TEX_DIR, tex_file))
    tex.image.colorspace_settings.name = "sRGB"
    bsdf.inputs["Roughness"].default_value = roughness
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def _make_alpha_card_mat(name: str, tex_file: str, roughness: float = 0.78) -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.blend_method = "CLIP"
    if hasattr(mat, "alpha_threshold"):
        mat.alpha_threshold = 0.42
    mat.use_backface_culling = False
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(TEX_DIR, tex_file))
    tex.image.colorspace_settings.name = "sRGB"
    bsdf.inputs["Roughness"].default_value = roughness
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def _apply_box_uvs(bm: bmesh.types.BMesh, scale: float = 0.55, preserve_mat_idx: int = -1):
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        if preserve_mat_idx >= 0 and f.material_index == preserve_mat_idx:
            continue
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            p = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv_layer].uv = (p.x * scale, p.y * scale)
            elif ax >= ay:
                loop[uv_layer].uv = (p.y * scale, p.z * scale)
            else:
                loop[uv_layer].uv = (p.x * scale, p.z * scale)


def _add_canopy_leaf_cards(bm: bmesh.types.BMesh, anchors: list, card_size: float, mat_idx: int, seed: int):
    uv_layer = bm.loops.layers.uv.verify()
    rng = random.Random(seed)
    half = card_size * 0.5
    for center, rad in anchors:
        px, py, pz = center
        ang = rng.uniform(0, math.tau)
        ox = px + math.cos(ang) * (rad * 0.72)
        oy = py + math.sin(ang) * (rad * 0.72)
        oz = pz + rng.uniform(-rad * 0.15, rad * 0.45)
        for plane_idx in range(2):
            pa = ang + plane_idx * (math.pi * 0.5)
            dx, dy = math.cos(pa) * half, math.sin(pa) * half
            tilt = 0.12 if plane_idx == 0 else -0.12
            v0 = bm.verts.new(Vector((ox - dx, oy - dy, oz - half)))
            v1 = bm.verts.new(Vector((ox + dx, oy + dy, oz - half)))
            v2 = bm.verts.new(Vector((ox + dx + tilt, oy + dy, oz + half)))
            v3 = bm.verts.new(Vector((ox - dx + tilt, oy - dy, oz + half)))
            f = bm.faces.new((v0, v1, v2, v3))
            f.material_index = mat_idx
            f.smooth = True
            for loop, uv in zip(f.loops, ((0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0))):
                loop[uv_layer].uv = uv


def _add_trunk_with_roots(bm: bmesh.types.BMesh, height: float, r_bot: float, r_top: float,
                          n_roots: int, n_branches: int, branch_z: float, mat_bark: int, seed: int):
    rng = random.Random(seed)
    kit.add_cylinder(bm, r_top, r_bot, height, 18, (0, 0, height * 0.5), mat_idx=mat_bark, smooth=True)
    for i in range(n_roots):
        ang = i * math.tau / n_roots + rng.uniform(-0.18, 0.18)
        kit.add_cylinder(bm, r_top * 0.45, r_bot * 0.75, 0.55, 10,
                         (math.cos(ang) * r_bot * 0.90, math.sin(ang) * r_bot * 0.90, 0.28),
                         (math.sin(ang) * 0.55, -math.cos(ang) * 0.55, 0.0), mat_idx=mat_bark, smooth=True)
    for i in range(n_branches):
        ang = i * math.tau / n_branches + rng.uniform(-0.2, 0.2)
        kit.add_cylinder(bm, r_top * 0.45, r_top * 0.85, height * 0.45, 10,
                         (math.cos(ang) * 0.52, math.sin(ang) * 0.52, branch_z),
                         (math.sin(ang) * 0.68, -math.cos(ang) * 0.68, 0.0), mat_idx=mat_bark, smooth=True)


def build_pear_tree(out_path: str):
    kit.reset_scene()
    m_bark = _make_tex_mat("mat_bark_oak", "bark_oak.png", roughness=0.90)
    m_leaf_a = _make_tex_mat("mat_foliage_canopy", "foliage_leaf_canopy.png", roughness=0.76)
    m_leaf_b = _make_tex_mat("mat_foliage_warm", "foliage_leaf_warm.png", roughness=0.74)
    m_pear = kit.make_pbr_material("mat_pear_gold", "#D9B93B", roughness=0.38)
    m_card = _make_alpha_card_mat("mat_leaf_card", "foliage_leaf_card.png", roughness=0.76)
    mats = [m_bark, m_leaf_a, m_leaf_b, m_pear, m_card]

    bm = bmesh.new()
    _add_trunk_with_roots(bm, 2.35, 0.28, 0.16, 4, 4, 2.25, 0, 201)
    clusters = [
        ((0.0, 0.0, 3.65), 1.15, 1),
        ((0.82, 0.40, 3.15), 0.90, 2),
        ((-0.80, 0.48, 3.22), 0.92, 1),
        ((0.35, -0.78, 3.10), 0.88, 2),
        ((-0.55, -0.65, 3.25), 0.85, 1),
        ((0.0, 0.15, 4.35), 0.85, 2),
    ]
    for i, (center, rad, m_idx) in enumerate(clusters):
        kit.add_icosphere(bm, rad, 3, center, (1.06, 1.04, 0.88), jitter=0.12, seed=210 + i, mat_idx=m_idx, smooth=True)

    rng = random.Random(215)
    for i in range(18):
        ang = rng.uniform(0, math.tau)
        r = rng.uniform(0.85, 1.45)
        pz = rng.uniform(2.65, 3.95)
        kit.add_icosphere(bm, 0.075, 2, (math.cos(ang) * r, math.sin(ang) * r, pz),
                          (0.88, 0.88, 1.25), mat_idx=3, smooth=True)

    _apply_box_uvs(bm, 0.55)
    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _ in clusters], 0.85, 4, 219)
    kit.bmesh_to_object(bm, "PearTree", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_autumn_maple_tree(out_path: str):
    kit.reset_scene()
    m_bark = _make_tex_mat("mat_bark_oak", "bark_oak.png", roughness=0.90)
    m_amber = kit.make_pbr_material("mat_maple_amber", "#C97A2B", roughness=0.76, noise_scale=8.0)
    m_gold = kit.make_pbr_material("mat_maple_gold", "#DF9D35", roughness=0.74, noise_scale=8.0)
    m_russet = kit.make_pbr_material("mat_maple_russet", "#A84E24", roughness=0.78, noise_scale=8.0)
    mats = [m_bark, m_amber, m_gold, m_russet]

    bm = bmesh.new()
    _add_trunk_with_roots(bm, 2.75, 0.34, 0.19, 5, 5, 2.55, 0, 221)
    clusters = [
        ((0.0, 0.0, 4.10), 1.35, 1),
        ((1.05, 0.55, 3.60), 1.05, 2),
        ((-1.00, 0.60, 3.65), 1.08, 3),
        ((0.45, -1.00, 3.55), 1.02, 2),
        ((-0.75, -0.82, 3.70), 0.98, 1),
        ((0.25, 0.35, 4.85), 1.02, 2),
        ((-0.45, 0.15, 4.75), 0.95, 3),
    ]
    for i, (center, rad, m_idx) in enumerate(clusters):
        kit.add_icosphere(bm, rad, 3, center, (1.10, 1.06, 0.84), jitter=0.14, seed=230 + i, mat_idx=m_idx, smooth=True)
    _apply_box_uvs(bm, 0.55)
    kit.bmesh_to_object(bm, "AutumnMapleTree", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_linden_tree(out_path: str):
    kit.reset_scene()
    m_bark = _make_tex_mat("mat_bark_oak", "bark_oak.png", roughness=0.90)
    m_deep = _make_tex_mat("mat_foliage_deep", "foliage_leaf_deep.png", roughness=0.78)
    m_canopy = _make_tex_mat("mat_foliage_canopy", "foliage_leaf_canopy.png", roughness=0.76)
    m_card = _make_alpha_card_mat("mat_leaf_card", "foliage_leaf_card.png", roughness=0.76)
    mats = [m_bark, m_deep, m_canopy, m_card]

    bm = bmesh.new()
    _add_trunk_with_roots(bm, 2.90, 0.38, 0.21, 6, 5, 2.65, 0, 241)
    clusters = [
        ((0.0, 0.0, 4.35), 1.55, 1),
        ((1.20, 0.55, 3.85), 1.18, 2),
        ((-1.15, 0.65, 3.90), 1.20, 1),
        ((0.55, -1.15, 3.80), 1.12, 2),
        ((-0.85, -0.95, 3.95), 1.10, 1),
        ((0.0, 0.10, 5.35), 1.18, 2),
    ]
    for i, (center, rad, m_idx) in enumerate(clusters):
        kit.add_icosphere(bm, rad, 3, center, (1.12, 1.08, 0.88), jitter=0.13, seed=250 + i, mat_idx=m_idx, smooth=True)
    _apply_box_uvs(bm, 0.55)
    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _ in clusters], 0.95, 3, 259)
    kit.bmesh_to_object(bm, "LindenTree", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_pine_tree_tall(out_path: str):
    kit.reset_scene()
    m_bark = _make_tex_mat("mat_bark_oak", "bark_oak.png", roughness=0.92)
    m_pine = _make_tex_mat("mat_pine_bough", "foliage_pine_bough.png", roughness=0.80)
    m_deep = _make_tex_mat("mat_foliage_deep", "foliage_leaf_deep.png", roughness=0.82)
    mats = [m_bark, m_pine, m_deep]

    bm = bmesh.new()
    _add_trunk_with_roots(bm, 7.60, 0.30, 0.06, 5, 0, 2.0, 0, 261)
    # 7 tiered bough whorls
    for tier in range(7):
        tz = 2.15 + tier * 1.02
        rad = 1.95 - tier * 0.24
        count = max(4, 8 - tier // 2)
        for bi in range(count):
            ang = bi * math.tau / count + tier * 0.45
            bx = math.cos(ang) * rad * 0.55
            by = math.sin(ang) * rad * 0.55
            kit.add_icosphere(bm, rad * 0.48, 2, (bx, by, tz), (1.25, 0.92, 0.52),
                              jitter=0.16, seed=270 + tier * 10 + bi, mat_idx=1 if tier % 2 == 0 else 2, smooth=True)
    kit.add_icosphere(bm, 0.48, 2, (0, 0, 9.05), (0.75, 0.75, 1.45), jitter=0.12, seed=299, mat_idx=1, smooth=True)
    _apply_box_uvs(bm, 0.6)
    kit.bmesh_to_object(bm, "PineTreeTall", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_young_sapling(out_path: str):
    kit.reset_scene()
    m_bark = _make_tex_mat("mat_bark_birch", "bark_birch.png", roughness=0.84)
    m_canopy = _make_tex_mat("mat_foliage_warm", "foliage_leaf_warm.png", roughness=0.74)
    m_card = _make_alpha_card_mat("mat_leaf_card", "foliage_leaf_card.png", roughness=0.76)
    mats = [m_bark, m_canopy, m_card]

    bm = bmesh.new()
    _add_trunk_with_roots(bm, 1.55, 0.08, 0.04, 3, 2, 1.35, 0, 301)
    clusters = [
        ((0.0, 0.0, 2.05), 0.58, 1),
        ((0.32, 0.18, 1.85), 0.42, 1),
        ((-0.28, -0.15, 1.92), 0.40, 1),
    ]
    for i, (center, rad, m_idx) in enumerate(clusters):
        kit.add_icosphere(bm, rad, 3, center, (1.0, 1.0, 0.92), jitter=0.12, seed=310 + i, mat_idx=m_idx, smooth=True)
    _apply_box_uvs(bm, 0.75)
    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _ in clusters], 0.52, 2, 319)
    kit.bmesh_to_object(bm, "YoungSapling", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def _build_bush_base(bm: bmesh.types.BMesh, seed: int, mat_leaf_a: int, mat_leaf_b: int,
                     mat_accent: int, accent_count: int, accent_rad: float):
    rng = random.Random(seed)
    # Woody stems at base
    for i in range(4):
        ang = i * math.tau / 4.0 + 0.3
        kit.add_cylinder(bm, 0.025, 0.04, 0.45, 8, (math.cos(ang) * 0.12, math.sin(ang) * 0.12, 0.22),
                         (math.sin(ang) * 0.4, -math.cos(ang) * 0.4, 0), mat_idx=0, smooth=True)
    lobes = [
        ((0.0, 0.0, 0.42), 0.42, mat_leaf_a),
        ((0.28, 0.18, 0.34), 0.32, mat_leaf_b),
        ((-0.26, 0.20, 0.35), 0.33, mat_leaf_a),
        ((0.15, -0.26, 0.32), 0.30, mat_leaf_b),
        ((-0.22, -0.20, 0.33), 0.31, mat_leaf_a),
    ]
    for i, (center, rad, m_idx) in enumerate(lobes):
        kit.add_icosphere(bm, rad, 3, center, (1.12, 1.08, 0.85), jitter=0.14, seed=seed + 10 + i, mat_idx=m_idx, smooth=True)

    for i in range(accent_count):
        ang = rng.uniform(0, math.tau)
        r = rng.uniform(0.24, 0.50)
        az = rng.uniform(0.22, 0.65)
        kit.add_icosphere(bm, accent_rad, 2, (math.cos(ang) * r, math.sin(ang) * r, az),
                          (1.0, 1.0, 0.9), mat_idx=mat_accent, smooth=True)


def build_flowering_bush(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    m_leaf_a = _make_tex_mat("mat_foliage_canopy", "foliage_leaf_canopy.png", roughness=0.76)
    m_leaf_b = _make_tex_mat("mat_foliage_warm", "foliage_leaf_warm.png", roughness=0.74)
    m_blossom_pink = kit.make_pbr_material("mat_blossom_pink", "#E67B96", roughness=0.60)
    mats = [pal["bark_brown"], m_leaf_a, m_leaf_b, m_blossom_pink, pal["flower_white"]]

    bm = bmesh.new()
    _build_bush_base(bm, 321, 1, 2, 3, 24, 0.042)
    rng = random.Random(325)
    for i in range(14):
        ang = rng.uniform(0, math.tau)
        r = rng.uniform(0.22, 0.48)
        kit.add_icosphere(bm, 0.036, 2, (math.cos(ang) * r, math.sin(ang) * r, rng.uniform(0.25, 0.62)),
                          mat_idx=4, smooth=True)
    _apply_box_uvs(bm, 0.9)
    kit.bmesh_to_object(bm, "FloweringBush", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_blackberry_bush(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    m_deep = _make_tex_mat("mat_foliage_deep", "foliage_leaf_deep.png", roughness=0.78)
    m_canopy = _make_tex_mat("mat_foliage_canopy", "foliage_leaf_canopy.png", roughness=0.76)
    m_blackberry = kit.make_pbr_material("mat_blackberry", "#261B36", roughness=0.28)
    mats = [pal["bark_brown"], m_deep, m_canopy, m_blackberry]

    bm = bmesh.new()
    _build_bush_base(bm, 331, 1, 2, 3, 34, 0.032)
    _apply_box_uvs(bm, 0.9)
    kit.bmesh_to_object(bm, "BlackberryBush", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_lavender_bush(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    m_sage = kit.make_pbr_material("mat_sage_leaf", "#5A7D54", roughness=0.80, noise_scale=12.0)
    m_lavender = kit.make_pbr_material("mat_lavender", "#7A5BB5", roughness=0.62)
    m_lavender_hi = kit.make_pbr_material("mat_lavender_hi", "#9A7CD1", roughness=0.58)
    mats = [pal["bark_brown"], m_sage, m_lavender, m_lavender_hi]

    bm = bmesh.new()
    kit.add_icosphere(bm, 0.34, 3, (0, 0, 0.22), (1.15, 1.15, 0.65), jitter=0.12, seed=341, mat_idx=1, smooth=True)
    rng = random.Random(345)
    for i in range(28):
        ang = rng.uniform(0, math.tau)
        r = rng.uniform(0.06, 0.36)
        sx, sy = math.cos(ang) * r, math.sin(ang) * r
        h = rng.uniform(0.32, 0.56)
        kit.add_cylinder(bm, 0.012, 0.016, h, 6, (sx, sy, h * 0.5 + 0.08),
                         (rng.uniform(-0.18, 0.18), rng.uniform(-0.18, 0.18), 0), mat_idx=1)
        kit.add_icosphere(bm, 0.036, 2, (sx, sy, h + 0.08), (0.75, 0.75, 1.65),
                          mat_idx=2 if i % 2 == 0 else 3, smooth=True)
    kit.bmesh_to_object(bm, "LavenderBush", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_meadow_shrub(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    m_leaf_a = _make_tex_mat("mat_foliage_canopy", "foliage_leaf_canopy.png", roughness=0.76)
    m_leaf_b = _make_tex_mat("mat_foliage_warm", "foliage_leaf_warm.png", roughness=0.74)
    m_card = _make_alpha_card_mat("mat_leaf_card", "foliage_leaf_card.png", roughness=0.76)
    mats = [pal["bark_brown"], m_leaf_a, m_leaf_b, pal["flower_yellow"], m_card]

    bm = bmesh.new()
    _build_bush_base(bm, 351, 1, 2, 3, 12, 0.030)
    _apply_box_uvs(bm, 0.9)
    _add_canopy_leaf_cards(bm, [((0.0, 0.0, 0.42), 0.40), ((0.22, 0.15, 0.34), 0.32)], 0.45, 4, 359)
    kit.bmesh_to_object(bm, "MeadowShrub", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_pear_tree(os.path.join(OUT_DIR, "pear_tree.glb"))
    build_autumn_maple_tree(os.path.join(OUT_DIR, "autumn_maple_tree.glb"))
    build_linden_tree(os.path.join(OUT_DIR, "linden_tree.glb"))
    build_pine_tree_tall(os.path.join(OUT_DIR, "pine_tree_tall.glb"))
    build_young_sapling(os.path.join(OUT_DIR, "young_sapling.glb"))
    build_flowering_bush(os.path.join(OUT_DIR, "flowering_bush.glb"))
    build_blackberry_bush(os.path.join(OUT_DIR, "blackberry_bush.glb"))
    build_lavender_bush(os.path.join(OUT_DIR, "lavender_bush.glb"))
    build_meadow_shrub(os.path.join(OUT_DIR, "meadow_shrub.glb"))
    print("Generated 9 extra tree/bush GLBs ->", OUT_DIR)


if __name__ == "__main__":
    main()
