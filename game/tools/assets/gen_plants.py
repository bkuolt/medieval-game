"""Generate stylized, textured medieval trees & plants -> assets/models/natur/*.glb."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector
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
    """Add crossed alpha leaf-card sprigs around outer tree canopy points to break smooth edges."""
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


def _export_bm(bm: bmesh.types.BMesh, name: str, mats: list, filename: str, uv_scale: float = 0.55, preserve_mat_idx: int = -1):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    _apply_box_uvs(bm, scale=uv_scale, preserve_mat_idx=preserve_mat_idx)
    obj = kit.bmesh_to_object(bm, name, mats)
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-4:
        for v in obj.data.vertices:
            v.co.z -= min_z
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, filename)
    kit.finalize_and_export(path, include_animations=False)
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    print(f"Exported {filename}: {tris} tris")


def _add_pine_tier_skirt(
    bm: bmesh.types.BMesh,
    z_base: float,
    z_top: float,
    radius_outer: float,
    lobes: int,
    mat_idx: int,
    phase: float,
    rng: random.Random,
):
    """Build one star-fluted conical needle skirt with drooping bough tips."""
    ring_outer = []
    ring_mid = []
    ring_bottom = []
    r_inner = radius_outer * 0.42
    r_bot_inner = radius_outer * 0.16
    z_mid = z_base + (z_top - z_base) * 0.45

    steps = lobes * 2
    for i in range(steps):
        ang = phase + i * (math.tau / steps)
        is_tip = (i % 2 == 0)
        r = (radius_outer * rng.uniform(0.92, 1.08)) if is_tip else (radius_outer * rng.uniform(0.58, 0.70))
        z_drop = (-0.18 if is_tip else -0.04) * (radius_outer * 0.45)
        c, s = math.cos(ang), math.sin(ang)
        ring_outer.append(bm.verts.new(Vector((c * r, s * r, z_base + z_drop))))
        ring_mid.append(bm.verts.new(Vector((c * r * 0.56, s * r * 0.56, z_mid))))
        ring_bottom.append(bm.verts.new(Vector((c * r_bot_inner, s * r_bot_inner, z_base + 0.08))))

    v_apex = bm.verts.new(Vector((0.0, 0.0, z_top)))
    for i in range(steps):
        ni = (i + 1) % steps
        f_top = bm.faces.new((ring_mid[i], ring_mid[ni], v_apex))
        f_top.material_index = mat_idx
        f_top.smooth = True
        f_skirt = bm.faces.new((ring_outer[i], ring_outer[ni], ring_mid[ni], ring_mid[i]))
        f_skirt.material_index = mat_idx
        f_skirt.smooth = True
        f_under = bm.faces.new((ring_bottom[i], ring_bottom[ni], ring_outer[ni], ring_outer[i]))
        f_under.material_index = mat_idx
        f_under.smooth = True


def _add_fern_frond(
    bm: bmesh.types.BMesh,
    angle: float,
    length: float,
    arch_h: float,
    max_width: float,
    mat_idx: int,
):
    """Build a crisp V-creased arching fern frond blade (5 segments, 20 tris per frond)."""
    dx, dy = math.cos(angle), math.sin(angle)
    px, py = -dy, dx
    segs = 6
    rows = []
    for s in range(segs + 1):
        t = s / segs
        r = t * length
        z = 0.04 + math.sin(t * math.pi * 0.72) * arch_h
        w = max_width * math.sin(min(1.0, t * 0.92 + 0.08) * math.pi)
        lift = w * 0.25
        v_l = bm.verts.new(Vector((dx * r - px * w, dy * r - py * w, z + lift)))
        v_c = bm.verts.new(Vector((dx * r, dy * r, z)))
        v_r = bm.verts.new(Vector((dx * r + px * w, dy * r + py * w, z + lift)))
        rows.append((v_l, v_c, v_r))

    for s in range(segs):
        l0, c0, r0 = rows[s]
        l1, c1, r1 = rows[s + 1]
        for verts in ((l0, c0, c1, l1), (c0, r0, r1, c1)):
            f = bm.faces.new(verts)
            f.material_index = mat_idx
            f.smooth = True


def gen_oak_tree():
    kit.reset_scene()
    bark = _make_tex_mat("mat_oak_bark_tex", "bark_oak.png", roughness=0.88)
    leaf_deep = _make_tex_mat("mat_leaf_deep_tex", "foliage_leaf_deep.png", roughness=0.78)
    leaf_mid = _make_tex_mat("mat_leaf_mid_tex", "foliage_leaf_canopy.png", roughness=0.76)
    leaf_warm = _make_tex_mat("mat_leaf_warm_tex", "foliage_leaf_warm.png", roughness=0.74)
    leaf_card = _make_alpha_card_mat("mat_oak_leaf_card", "foliage_leaf_card.png", roughness=0.76)
    mats = [bark, leaf_deep, leaf_mid, leaf_warm, leaf_card]
    bm = bmesh.new()

    trunk = [
        (Vector((0.0, 0.0, 0.0)), 0.46),
        (Vector((0.06, -0.04, 0.85)), 0.34),
        (Vector((0.10, 0.04, 1.85)), 0.27),
        (Vector((0.04, 0.05, 2.75)), 0.21),
        (Vector((0.0, 0.0, 3.45)), 0.14),
    ]
    for i in range(len(trunk) - 1):
        kit.add_branch_segment(bm, trunk[i][0], trunk[i + 1][0], trunk[i][1], trunk[i + 1][1], segs=12, mat_idx=0)

    for i in range(5):
        ang = i * (math.tau / 5.0) + 0.2
        kit.add_branch_segment(
            bm,
            Vector((math.cos(ang) * 0.22, math.sin(ang) * 0.22, 0.60)),
            Vector((math.cos(ang) * 0.78, math.sin(ang) * 0.78, 0.02)),
            0.18,
            0.05,
            segs=8,
            mat_idx=0,
        )

    limbs = [
        (Vector((0.06, 0.04, 2.35)), Vector((1.35, -0.75, 3.75)), 0.16, 0.06),
        (Vector((0.04, 0.03, 2.45)), Vector((-1.32, -0.62, 3.85)), 0.16, 0.06),
        (Vector((0.02, 0.05, 2.55)), Vector((0.55, 1.38, 3.95)), 0.15, 0.05),
        (Vector((-0.02, 0.04, 2.65)), Vector((-0.85, 1.15, 4.05)), 0.14, 0.05),
        (Vector((0.05, -0.02, 2.80)), Vector((0.15, -1.35, 3.85)), 0.14, 0.05),
        (Vector((0.0, 0.0, 3.25)), Vector((0.05, 0.12, 4.75)), 0.13, 0.05),
    ]
    for p0, p1, r0, r1 in limbs:
        kit.add_branch_segment(bm, p0, p1, r0, r1, segs=8, mat_idx=0)

    # 22 layered organic foliage puffs (deep inner/lower -> mid -> sunlit warm crown top)
    puffs = [
        ((0.0, 0.0, 4.10), 1.25, (1.15, 1.12, 0.85), 1, 201),
        ((1.30, -0.70, 3.65), 0.96, (1.12, 1.08, 0.82), 1, 202),
        ((-1.28, -0.60, 3.72), 0.98, (1.10, 1.12, 0.84), 1, 203),
        ((0.55, 1.32, 3.80), 0.95, (1.08, 1.10, 0.82), 1, 204),
        ((-0.88, 1.12, 3.90), 0.92, (1.10, 1.06, 0.84), 1, 205),
        ((0.15, -1.35, 3.72), 0.92, (1.12, 1.06, 0.84), 1, 206),
        ((1.75, 0.15, 4.15), 0.82, (1.05, 1.05, 0.86), 2, 207),
        ((-1.72, 0.25, 4.20), 0.84, (1.05, 1.05, 0.86), 2, 208),
        ((0.95, -1.25, 4.25), 0.80, (1.06, 1.06, 0.85), 2, 209),
        ((-0.95, -1.15, 4.28), 0.80, (1.06, 1.06, 0.85), 2, 210),
        ((1.15, 0.92, 4.38), 0.82, (1.08, 1.04, 0.84), 2, 211),
        ((-1.15, 0.85, 4.42), 0.82, (1.04, 1.08, 0.84), 2, 212),
        ((0.05, 1.55, 4.30), 0.78, (1.05, 1.05, 0.85), 2, 213),
        ((0.10, -0.05, 4.88), 1.05, (1.10, 1.10, 0.84), 2, 214),
        ((0.88, -0.45, 5.10), 0.84, (1.05, 1.05, 0.82), 3, 215),
        ((-0.82, -0.35, 5.15), 0.82, (1.05, 1.05, 0.82), 3, 216),
        ((0.35, 0.82, 5.18), 0.82, (1.04, 1.04, 0.82), 3, 217),
        ((-0.45, 0.75, 5.22), 0.78, (1.04, 1.04, 0.82), 3, 218),
        ((0.02, 0.08, 5.68), 0.88, (1.06, 1.06, 0.80), 3, 219),
        ((0.42, -0.52, 5.52), 0.62, (1.0, 1.0, 0.85), 3, 220),
        ((-0.52, 0.18, 5.55), 0.62, (1.0, 1.0, 0.85), 3, 221),
    ]
    for c, r, sc, m, s in puffs:
        kit.add_icosphere(bm, r, 2, c, sc, jitter=0.14, seed=s, mat_idx=m, smooth=True)
    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _, _, _ in puffs[6:]], card_size=1.05, mat_idx=4, seed=299)

    _export_bm(bm, "OakTree", mats, "oak_tree.glb", uv_scale=0.55, preserve_mat_idx=4)


def gen_oak_tree_tall():
    kit.reset_scene()
    bark = _make_tex_mat("mat_tall_oak_bark", "bark_oak.png", roughness=0.88)
    leaf_deep = _make_tex_mat("mat_tall_oak_deep", "foliage_leaf_deep.png", roughness=0.78)
    leaf_mid = _make_tex_mat("mat_tall_oak_mid", "foliage_leaf_canopy.png", roughness=0.76)
    leaf_warm = _make_tex_mat("mat_tall_oak_warm", "foliage_leaf_warm.png", roughness=0.74)
    leaf_card = _make_alpha_card_mat("mat_tall_oak_card", "foliage_leaf_card.png", roughness=0.76)
    mats = [bark, leaf_deep, leaf_mid, leaf_warm, leaf_card]
    bm = bmesh.new()

    trunk = [
        (Vector((0.0, 0.0, 0.0)), 0.50),
        (Vector((0.06, -0.05, 1.4)), 0.36),
        (Vector((-0.05, 0.04, 3.0)), 0.28),
        (Vector((0.04, 0.03, 4.4)), 0.20),
        (Vector((0.0, 0.0, 5.4)), 0.12),
    ]
    for i in range(len(trunk) - 1):
        kit.add_branch_segment(bm, trunk[i][0], trunk[i + 1][0], trunk[i][1], trunk[i + 1][1], segs=10, mat_idx=0)
    for i in range(5):
        ang = i * (math.tau / 5.0) + 0.4
        kit.add_branch_segment(bm, Vector((math.cos(ang) * 0.22, math.sin(ang) * 0.22, 0.65)),
                               Vector((math.cos(ang) * 0.85, math.sin(ang) * 0.85, 0.02)), 0.18, 0.05, segs=7, mat_idx=0)
    for dx, dy, z0, z1 in ((1.4, -0.8, 3.6, 5.4), (-1.4, -0.6, 3.8, 5.5), (0.6, 1.4, 3.9, 5.6), (-0.9, 1.1, 4.1, 5.7)):
        kit.add_branch_segment(bm, Vector((0, 0, z0)), Vector((dx, dy, z1)), 0.15, 0.05, segs=7, mat_idx=0)

    puffs = [
        ((0.0, 0.0, 5.8), 1.35, (1.18, 1.14, 0.88), 1, 801),
        ((1.35, -0.75, 5.3), 1.02, (1.10, 1.06, 0.85), 1, 802),
        ((-1.32, -0.62, 5.4), 1.02, (1.08, 1.10, 0.85), 1, 803),
        ((0.55, 1.35, 5.5), 0.98, (1.08, 1.08, 0.85), 2, 804),
        ((-0.88, 1.08, 5.6), 0.96, (1.08, 1.06, 0.85), 2, 805),
        ((0.15, -1.35, 5.4), 0.95, (1.10, 1.06, 0.85), 2, 806),
        ((1.1, 0.85, 6.2), 0.92, (1.05, 1.05, 0.84), 2, 807),
        ((-1.05, -0.85, 6.25), 0.92, (1.05, 1.05, 0.84), 2, 808),
        ((0.05, 0.05, 6.75), 1.12, (1.10, 1.10, 0.84), 3, 809),
        ((0.65, -0.45, 7.15), 0.84, (1.05, 1.05, 0.82), 3, 810),
        ((-0.55, 0.52, 7.20), 0.82, (1.05, 1.05, 0.82), 3, 811),
        ((0.0, 0.0, 7.65), 0.86, (1.05, 1.05, 0.82), 3, 812),
    ]
    for c, r, sc, m, s in puffs:
        kit.add_icosphere(bm, r, 2, c, sc, jitter=0.14, seed=s, mat_idx=m, smooth=True)
    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _, _, _ in puffs], card_size=1.15, mat_idx=4, seed=855)

    _export_bm(bm, "OakTreeTall", mats, "oak_tree_tall.glb", uv_scale=0.52, preserve_mat_idx=4)


def gen_pine_tree():
    kit.reset_scene()
    bark = _make_tex_mat("mat_pine_bark_tex", "bark_oak.png", roughness=0.88)
    pine_tex = _make_tex_mat("mat_pine_bough_tex", "foliage_pine_bough.png", roughness=0.80)
    pine_tip = _make_tex_mat("mat_pine_tip_tex", "foliage_leaf_deep.png", roughness=0.76)
    mats = [bark, pine_tex, pine_tip]
    bm = bmesh.new()

    kit.add_branch_segment(bm, Vector((0, 0, 0)), Vector((0, 0, 6.2)), 0.28, 0.04, segs=10, mat_idx=0)
    for i in range(5):
        ang = i * (math.tau / 5.0)
        kit.add_branch_segment(
            bm,
            Vector((math.cos(ang) * 0.16, math.sin(ang) * 0.16, 0.45)),
            Vector((math.cos(ang) * 0.52, math.sin(ang) * 0.52, 0.02)),
            0.12,
            0.04,
            segs=6,
            mat_idx=0,
        )

    rng = random.Random(303)
    tiers = [
        (1.35, 2.95, 1.95, 11, 1, 0.0),
        (2.25, 3.85, 1.68, 10, 1, 0.28),
        (3.15, 4.70, 1.40, 9, 1, 0.55),
        (4.00, 5.45, 1.12, 8, 2, 0.85),
        (4.80, 6.10, 0.82, 7, 2, 1.15),
        (5.55, 6.75, 0.52, 6, 2, 1.45),
    ]
    for z0, z1, rad, lobes, mat_i, phase in tiers:
        _add_pine_tier_skirt(bm, z0, z1, rad, lobes, mat_i, phase, rng)

    _export_bm(bm, "PineTree", mats, "pine_tree.glb", uv_scale=0.65)


def gen_birch_tree():
    kit.reset_scene()
    bark = _make_tex_mat("mat_birch_bark_tex", "bark_birch.png", roughness=0.82)
    leaf_birch = _make_tex_mat("mat_leaf_birch_tex", "foliage_birch_canopy.png", roughness=0.74)
    leaf_warm = _make_tex_mat("mat_birch_warm_tex", "foliage_leaf_warm.png", roughness=0.74)
    leaf_card = _make_alpha_card_mat("mat_birch_leaf_card", "foliage_leaf_card.png", roughness=0.74)
    mats = [bark, leaf_birch, leaf_warm, leaf_card]
    bm = bmesh.new()

    pts = [
        (Vector((0.0, 0.0, 0.0)), 0.20),
        (Vector((0.06, -0.02, 1.2)), 0.15),
        (Vector((-0.03, 0.04, 2.5)), 0.12),
        (Vector((0.04, 0.02, 3.8)), 0.08),
        (Vector((0.0, 0.0, 5.0)), 0.035),
    ]
    for i in range(len(pts) - 1):
        kit.add_branch_segment(bm, pts[i][0], pts[i + 1][0], pts[i][1], pts[i + 1][1], segs=12, mat_idx=0)

    limbs = [
        (Vector((0.0, 0.03, 2.65)), Vector((0.85, -0.45, 3.85)), 0.07, 0.025),
        (Vector((0.0, 0.03, 2.95)), Vector((-0.82, 0.35, 4.15)), 0.07, 0.025),
        (Vector((0.03, 0.02, 3.35)), Vector((0.45, 0.82, 4.65)), 0.06, 0.02),
        (Vector((0.02, 0.02, 3.65)), Vector((-0.55, -0.68, 4.95)), 0.055, 0.02),
    ]
    for p0, p1, r0, r1 in limbs:
        kit.add_branch_segment(bm, p0, p1, r0, r1, segs=7, mat_idx=0)

    puffs = [
        ((0.0, 0.0, 4.65), 0.72, (1.05, 1.05, 0.92), 1, 410),
        ((0.88, -0.45, 4.00), 0.62, (1.08, 1.02, 0.88), 1, 411),
        ((-0.85, 0.38, 4.25), 0.64, (1.05, 1.08, 0.90), 2, 412),
        ((0.48, 0.85, 4.68), 0.60, (1.02, 1.05, 0.92), 1, 413),
        ((-0.58, -0.68, 4.95), 0.58, (1.05, 1.02, 0.90), 2, 414),
        ((0.55, -0.15, 5.15), 0.54, (1.0, 1.0, 0.92), 1, 415),
        ((-0.38, -0.15, 5.20), 0.54, (1.0, 1.0, 0.92), 2, 416),
        ((0.18, 0.42, 5.45), 0.58, (1.0, 1.0, 0.94), 1, 417),
        ((-0.22, 0.38, 5.55), 0.55, (1.0, 1.0, 0.92), 2, 418),
        ((0.02, 0.02, 5.95), 0.56, (1.0, 1.0, 0.95), 1, 419),
        ((1.15, -0.15, 4.45), 0.46, (1.0, 1.0, 0.90), 2, 420),
        ((-1.05, 0.12, 4.60), 0.48, (1.0, 1.0, 0.90), 1, 421),
        ((0.15, -0.82, 4.48), 0.48, (1.0, 1.0, 0.90), 1, 422),
        ((0.08, 0.92, 5.05), 0.46, (1.0, 1.0, 0.90), 2, 423),
    ]
    for c, r, sc, m, s in puffs:
        kit.add_icosphere(bm, r, 2, c, sc, jitter=0.15, seed=s, mat_idx=m, smooth=True)
    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _, _, _ in puffs[3:]], card_size=0.82, mat_idx=3, seed=499)

    _export_bm(bm, "BirchTree", mats, "birch_tree.glb", uv_scale=0.65, preserve_mat_idx=3)


def gen_apple_tree_high_poly():
    kit.reset_scene()
    pal = kit.create_palette()
    bark = _make_tex_mat("mat_apple_bark_tex", "bark_oak.png", roughness=0.88)
    leaf_deep = _make_tex_mat("mat_apple_deep_tex", "foliage_leaf_deep.png", roughness=0.78)
    leaf_mid = _make_tex_mat("mat_apple_mid_tex", "foliage_leaf_canopy.png", roughness=0.76)
    leaf_warm = _make_tex_mat("mat_apple_warm_tex", "foliage_leaf_warm.png", roughness=0.74)
    leaf_card = _make_alpha_card_mat("mat_apple_leaf_card", "foliage_leaf_card.png", roughness=0.75)
    mats = [bark, leaf_deep, leaf_mid, leaf_warm, pal["apple_red"], pal["oak_dark"], leaf_card]
    bm = bmesh.new()

    trunk_pts = [
        (Vector((0.0, 0.0, 0.0)), 0.34),
        (Vector((0.05, -0.02, 0.72)), 0.26),
        (Vector((0.08, 0.03, 1.48)), 0.22),
        (Vector((0.02, 0.04, 2.15)), 0.18),
        (Vector((0.0, 0.0, 2.65)), 0.12),
    ]
    for i in range(len(trunk_pts) - 1):
        kit.add_branch_segment(bm, trunk_pts[i][0], trunk_pts[i + 1][0], trunk_pts[i][1], trunk_pts[i + 1][1], segs=12, mat_idx=0)
    for ang in (0.2, 1.75, 3.3, 4.85):
        kit.add_branch_segment(
            bm,
            Vector((math.cos(ang) * 0.18, math.sin(ang) * 0.18, 0.45)),
            Vector((math.cos(ang) * 0.54, math.sin(ang) * 0.54, 0.02)),
            0.14,
            0.04,
            segs=8,
            mat_idx=0,
        )
    for p0, p1, r0, r1 in [
        (Vector((0.04, 0.03, 1.98)), Vector((0.86, -0.42, 2.95)), 0.12, 0.05),
        (Vector((0.02, 0.03, 2.08)), Vector((-0.82, -0.34, 3.05)), 0.12, 0.05),
        (Vector((0.01, 0.04, 2.12)), Vector((0.26, 0.84, 3.15)), 0.11, 0.045),
        (Vector((0.0, 0.02, 2.25)), Vector((-0.30, 0.46, 3.45)), 0.10, 0.045),
    ]:
        kit.add_branch_segment(bm, p0, p1, r0, r1, segs=8, mat_idx=0)

    puffs = [
        ((0.0, 0.0, 3.35), 0.96, (1.15, 1.15, 0.86), 1, 101),
        ((0.88, -0.40, 3.05), 0.76, (1.10, 1.05, 0.84), 1, 102),
        ((-0.84, -0.36, 3.12), 0.78, (1.08, 1.08, 0.86), 1, 103),
        ((0.20, 0.84, 3.18), 0.76, (1.05, 1.10, 0.84), 1, 104),
        ((-0.44, 0.65, 3.30), 0.72, (1.05, 1.02, 0.88), 2, 105),
        ((0.14, -0.75, 3.15), 0.72, (1.10, 1.02, 0.84), 2, 106),
        ((1.25, 0.25, 3.45), 0.64, (1.04, 1.04, 0.85), 2, 107),
        ((-1.22, 0.18, 3.50), 0.64, (1.04, 1.04, 0.85), 2, 108),
        ((0.68, 0.78, 3.65), 0.66, (1.05, 1.05, 0.84), 2, 109),
        ((-0.68, -0.82, 3.55), 0.64, (1.05, 1.05, 0.84), 2, 110),
        ((0.65, -0.88, 3.52), 0.64, (1.05, 1.05, 0.84), 2, 111),
        ((-0.62, 0.72, 3.72), 0.62, (1.05, 1.05, 0.84), 3, 112),
        ((0.05, 0.05, 4.05), 0.86, (1.08, 1.08, 0.82), 3, 113),
        ((0.55, -0.25, 4.18), 0.58, (1.02, 1.02, 0.82), 3, 114),
        ((-0.52, -0.18, 4.22), 0.58, (1.02, 1.02, 0.82), 3, 115),
        ((0.12, 0.55, 4.25), 0.56, (1.02, 1.02, 0.82), 3, 116),
    ]
    for c, r, sc, m, s in puffs:
        kit.add_icosphere(bm, r, 2, c, sc, jitter=0.14, seed=s, mat_idx=m, smooth=True)

    _add_canopy_leaf_cards(bm, [(c, r) for c, r, _, _, _ in puffs[4:]], card_size=0.85, mat_idx=6, seed=199)

    # 16 plump red apples nestled cleanly onto outer canopy puffs (no floating)
    apples = [
        (1.08, -0.95, 2.95), (1.48, -0.35, 3.22), (0.55, -1.25, 3.10),
        (-0.95, -0.95, 3.02), (-1.42, -0.28, 3.30), (-0.38, -1.22, 3.38),
        (1.22, 0.38, 3.12), (0.82, 1.12, 3.18), (0.16, 1.42, 3.32),
        (-0.82, 1.15, 3.20), (-1.22, 0.52, 3.32), (0.52, -0.52, 4.02),
        (-0.58, -0.42, 4.00), (0.58, 0.56, 3.98), (-0.32, 0.72, 4.08),
        (0.08, -1.18, 2.95),
    ]
    for idx, (ax, ay, az) in enumerate(apples):
        kit.add_icosphere(bm, 0.088, 2, (ax, ay, az), (1.0, 1.0, 0.92), jitter=0.03, seed=idx + 500, mat_idx=4, smooth=True)
        kit.add_cylinder(bm, 0.009, 0.007, 0.045, 6, (ax, ay, az + 0.08), (0.15, -0.1, 0.0), mat_idx=5)

    _export_bm(bm, "AppleTree", mats, "apple_tree.glb", uv_scale=0.60, preserve_mat_idx=6)


def gen_wheat_field():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["soil_dark"], pal["wheat_stalk"], pal["wheat_gold"]]
    bm = bmesh.new()

    kit.add_box(bm, (4.0, 4.0, 0.08), (0, 0, 0.04), mat_idx=2, bevel=0.015)
    for row_x in range(-3, 4):
        kit.add_cylinder(bm, 0.14, 0.10, 3.7, 7, (row_x * 0.5, 0, 0.07), (math.pi * 0.5, 0, 0), mat_idx=2)
    for a, b in (((-2, -2, 0), (2, -2, 0)), ((2, -2, 0), (2, 2, 0)), ((2, 2, 0), (-2, 2, 0)), ((-2, 2, 0), (-2, -2, 0))):
        kit.add_wooden_fence_run(bm, a, b, 0, 1, height=0.62, post_spacing=1.33)

    rng = random.Random(505)
    for gx in range(12):
        for gy in range(12):
            cx = -1.68 + gx * 0.305 + rng.uniform(-0.04, 0.04)
            cy = -1.68 + gy * 0.305 + rng.uniform(-0.04, 0.04)
            h = rng.uniform(0.76, 1.06)
            lean_x, lean_y = rng.uniform(-0.18, 0.18), rng.uniform(-0.18, 0.18)
            p0 = Vector((cx, cy, 0.06))
            p1 = Vector((cx + lean_x * 0.5, cy + lean_y * 0.5, 0.06 + h * 0.65))
            p2 = Vector((cx + lean_x * 1.1, cy + lean_y * 1.1, 0.06 + h))
            kit.add_branch_segment(bm, p0, p1, 0.026, 0.018, segs=5, mat_idx=3)
            kit.add_branch_segment(bm, p1, p2, 0.044, 0.014, segs=6, mat_idx=4)

    _export_bm(bm, "WheatField", mats, "wheat_field.glb")


def gen_vegetable_patch():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["oak_dark"], pal["wood_warm"], pal["soil_dark"], pal["cabbage_outer"], pal["cabbage_inner"], pal["pumpkin_orange"], pal["foliage_a"]]
    bm = bmesh.new()

    kit.add_box(bm, (4.0, 4.0, 0.08), (0, 0, 0.04), mat_idx=2, bevel=0.015)
    for a, b in (((-2, -2, 0), (2, -2, 0)), ((2, -2, 0), (2, 2, 0)), ((2, 2, 0), (-2, 2, 0)), ((-2, 2, 0), (-2, -2, 0))):
        kit.add_wooden_fence_run(bm, a, b, 0, 1, height=0.60, post_spacing=1.33)

    for i in range(2):
        for j in range(4):
            cx, cy = -1.35 + i * 0.72, -1.25 + j * 0.82
            kit.add_icosphere(bm, 0.19, 2, (cx, cy, 0.18), (1.05, 1.05, 0.88), jitter=0.04, seed=i * 10 + j, mat_idx=4, smooth=True)
            for k in range(5):
                ang = k * (math.tau / 5.0) + i * 0.4
                lx, ly = cx + math.cos(ang) * 0.16, cy + math.sin(ang) * 0.16
                kit.add_icosphere(bm, 0.13, 2, (lx, ly, 0.16), (0.85, 1.15, 0.72), jitter=0.05, seed=k + 50, mat_idx=3, smooth=True)

    pumpkins = [(0.55, -1.15, 0.28), (1.25, -0.65, 0.34), (0.68, 0.15, 0.31), (1.28, 0.95, 0.26), (0.55, 1.25, 0.32)]
    for idx, (px, py, pr) in enumerate(pumpkins):
        for lobe in range(7):
            ang = lobe * (math.tau / 7.0)
            kit.add_icosphere(bm, pr * 0.76, 2, (px + math.cos(ang) * pr * 0.28, py + math.sin(ang) * pr * 0.28, pr * 0.75 + 0.06),
                              (0.85, 0.85, 0.88), mat_idx=5, smooth=True)
        kit.add_branch_segment(bm, Vector((px, py, pr * 1.4)), Vector((px + 0.04, py + 0.03, pr * 1.4 + 0.14)), 0.035, 0.015, segs=7, mat_idx=6)

    _export_bm(bm, "VegetablePatch", mats, "vegetable_patch.glb")


def gen_berry_bush():
    kit.reset_scene()
    pal = kit.create_palette()
    bark = _make_tex_mat("mat_bush_bark_tex", "bark_oak.png", roughness=0.88)
    leaf_deep = _make_tex_mat("mat_bush_deep_tex", "foliage_leaf_deep.png", roughness=0.78)
    leaf_mid = _make_tex_mat("mat_bush_mid_tex", "foliage_leaf_canopy.png", roughness=0.76)
    leaf_warm = _make_tex_mat("mat_bush_warm_tex", "foliage_leaf_warm.png", roughness=0.74)
    mats = [bark, leaf_deep, leaf_mid, leaf_warm, pal["berry_red"], pal["flower_white"]]
    bm = bmesh.new()

    rng = random.Random(606)
    for i in range(5):
        ang = i * (math.tau / 5.0)
        kit.add_branch_segment(bm, Vector((0, 0, 0)), Vector((math.cos(ang) * 0.42, math.sin(ang) * 0.42, 0.48)), 0.055, 0.018, segs=6, mat_idx=0)
    mounds = [
        ((0.0, 0.0, 0.48), 0.48, (1.15, 1.15, 0.85), 1, 61),
        ((0.40, -0.22, 0.40), 0.38, (1.05, 1.05, 0.88), 2, 62),
        ((-0.38, -0.20, 0.42), 0.40, (1.08, 1.02, 0.85), 1, 63),
        ((0.12, 0.40, 0.42), 0.38, (1.05, 1.08, 0.85), 2, 64),
        ((-0.26, 0.32, 0.44), 0.36, (1.02, 1.05, 0.90), 2, 65),
        ((0.32, 0.25, 0.56), 0.30, (1.0, 1.0, 0.86), 3, 66),
        ((-0.30, -0.05, 0.58), 0.30, (1.0, 1.0, 0.86), 3, 67),
        ((0.02, 0.02, 0.78), 0.36, (1.02, 1.02, 0.82), 3, 68),
    ]
    for c, r, sc, m, s in mounds:
        kit.add_icosphere(bm, r, 2, c, sc, jitter=0.14, seed=s, mat_idx=m, smooth=True)

    for i in range(28):
        ang = rng.uniform(0, math.tau)
        elev = rng.uniform(0.18, 1.1)
        rad = rng.uniform(0.46, 0.68) * math.cos(elev * 0.55)
        bx, by, bz = math.cos(ang) * rad, math.sin(ang) * rad, 0.34 + math.sin(elev) * 0.48
        is_blossom = (i % 5 == 0)
        kit.add_icosphere(bm, 0.038 if not is_blossom else 0.040, 1, (bx, by, bz), (1, 1, 0.9), mat_idx=5 if is_blossom else 4, smooth=True)

    _export_bm(bm, "BerryBush", mats, "berry_bush.glb", uv_scale=0.8)


def gen_wildflower_cluster():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["foliage_a"], pal["foliage_b"], pal["flower_red"], pal["flower_blue"], pal["flower_white"], pal["flower_yellow"]]
    bm = bmesh.new()

    rng = random.Random(707)
    for i in range(18):
        ang = rng.uniform(0, math.tau)
        dist = rng.uniform(0.04, 0.55)
        gx, gy = math.cos(ang) * dist, math.sin(ang) * dist
        h = rng.uniform(0.24, 0.44)
        kit.add_branch_segment(bm, Vector((gx, gy, 0.0)), Vector((gx + math.cos(ang) * 0.12, gy + math.sin(ang) * 0.12, h)),
                               0.024, 0.003, segs=4, mat_idx=0 if i % 2 == 0 else 1)

    for i in range(14):
        ang = i * (math.tau / 14.0) + rng.uniform(-0.15, 0.15)
        dist = rng.uniform(0.12, 0.54)
        fx, fy = math.cos(ang) * dist, math.sin(ang) * dist
        fz = rng.uniform(0.28, 0.50)
        kit.add_branch_segment(bm, Vector((fx, fy, 0.0)), Vector((fx, fy, fz)), 0.014, 0.008, segs=5, mat_idx=0)
        petal_mat = 2 + (i % 3)
        kit.add_icosphere(bm, 0.032, 1, (fx, fy, fz + 0.01), (1, 1, 0.6), mat_idx=5, smooth=True)
        for p in range(6):
            pa = p * (math.tau / 6.0)
            kit.add_icosphere(bm, 0.040, 1, (fx + math.cos(pa) * 0.048, fy + math.sin(pa) * 0.048, fz),
                              (1.1, 0.75, 0.35), mat_idx=petal_mat, smooth=True)

    _export_bm(bm, "WildflowerCluster", mats, "wildflower_cluster.glb")


def gen_forest_fern():
    kit.reset_scene()
    leaf_deep = _make_tex_mat("mat_fern_deep_tex", "foliage_leaf_deep.png", roughness=0.76)
    leaf_mid = _make_tex_mat("mat_fern_mid_tex", "foliage_leaf_canopy.png", roughness=0.74)
    leaf_warm = _make_tex_mat("mat_fern_warm_tex", "foliage_leaf_warm.png", roughness=0.72)
    mats = [leaf_deep, leaf_mid, leaf_warm]
    bm = bmesh.new()

    rng = random.Random(808)
    for f in range(12):
        ang = f * (math.tau / 12.0) + rng.uniform(-0.12, 0.12)
        frond_len = rng.uniform(0.68, 0.96)
        arch_h = rng.uniform(0.36, 0.56)
        mat_i = f % 3
        _add_fern_frond(bm, ang, frond_len, arch_h, max_width=0.16, mat_idx=mat_i)
    for f in range(5):
        ang = f * (math.tau / 5.0) + 0.3
        _add_fern_frond(bm, ang, length=0.45, arch_h=0.42, max_width=0.12, mat_idx=2)

    _export_bm(bm, "ForestFern", mats, "forest_fern.glb", uv_scale=1.1)


def gen_river_reeds():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["stone_cobble"], pal["foliage_a"], pal["foliage_b"], pal["reed_head"]]
    bm = bmesh.new()

    rng = random.Random(909)
    for p in range(6):
        ang = p * (math.tau / 6.0)
        kit.add_icosphere(bm, rng.uniform(0.10, 0.17), 2, (math.cos(ang) * 0.26, math.sin(ang) * 0.26, 0.06),
                          (1.2, 0.9, 0.65), jitter=0.14, seed=p + 90, mat_idx=0, smooth=False)
    for i in range(24):
        ang = rng.uniform(0, math.tau)
        dist = rng.uniform(0.05, 0.42)
        rx, ry = math.cos(ang) * dist, math.sin(ang) * dist
        h = rng.uniform(0.90, 1.45)
        bend = Vector((math.cos(ang) * 0.20, math.sin(ang) * 0.20, 0))
        p0 = Vector((rx, ry, 0.02))
        p1 = Vector((rx, ry, h * 0.55)) + bend * 0.35
        p2 = Vector((rx, ry, h)) + bend
        kit.add_branch_segment(bm, p0, p1, 0.022, 0.015, segs=6, mat_idx=1 if i % 2 == 0 else 2)
        kit.add_branch_segment(bm, p1, p2, 0.015, 0.004, segs=6, mat_idx=1 if i % 2 == 0 else 2)
        if i < 9:
            c0 = p1.lerp(p2, 0.35)
            c1 = p1.lerp(p2, 0.72)
            kit.add_branch_segment(bm, c0, c1, 0.040, 0.036, segs=8, mat_idx=3)

    _export_bm(bm, "RiverReeds", mats, "river_reeds.glb")


def gen_sunflower_clump():
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [pal["foliage_a"], pal["foliage_b"], pal["sunflower_petal"], pal["sunflower_center"]]
    bm = bmesh.new()

    rng = random.Random(1010)
    for i in range(7):
        ang = i * (math.tau / 7.0) + 0.2
        dist = 0.08 if i == 0 else rng.uniform(0.22, 0.44)
        sx, sy = math.cos(ang) * dist, math.sin(ang) * dist
        h = rng.uniform(1.15, 1.65)
        kit.add_branch_segment(bm, Vector((sx, sy, 0.0)), Vector((sx * 1.12, sy * 1.12, h)), 0.034, 0.020, segs=7, mat_idx=0)
        for lz in (h * 0.35, h * 0.62):
            la = ang + lz * 2.0
            kit.add_icosphere(bm, 0.14, 1, (sx + math.cos(la) * 0.12, sy + math.sin(la) * 0.12, lz),
                              (1.25, 0.85, 0.25), mat_idx=1, smooth=True)
        hx, hy, hz = sx * 1.12, sy * 1.12, h + 0.04
        kit.add_icosphere(bm, 0.14, 2, (hx, hy - 0.03, hz), (1.0, 0.45, 1.0), mat_idx=3, smooth=True)
        for p in range(12):
            pa = p * (math.tau / 12.0)
            px = hx + math.cos(pa) * 0.18
            pz = hz + math.sin(pa) * 0.18
            kit.add_icosphere(bm, 0.068, 1, (px, hy - 0.04, pz), (1.2, 0.35, 0.65), mat_idx=2, smooth=True)

    _export_bm(bm, "SunflowerClump", mats, "sunflower_clump.glb")


if __name__ == "__main__":
    gen_oak_tree()
    gen_oak_tree_tall()
    gen_pine_tree()
    gen_birch_tree()
    gen_apple_tree_high_poly()
    gen_wheat_field()
    gen_vegetable_patch()
    gen_berry_bush()
    gen_wildflower_cluster()
    gen_forest_fern()
    gen_river_reeds()
    gen_sunflower_clump()
