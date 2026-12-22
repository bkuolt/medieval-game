"""High-Poly Soft Comic-PBR Blender 5.0.1 generator for Alpine Ridge biome props
-> games/3d-racer/assets/models/alpine/*.glb.
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "models", "alpine")
sys.path.insert(0, SCRIPT_DIR)

from normalize_glb import make_pbr_mat, make_textured_pbr_mat, prepare_and_export_glb, reset_scene
from tex_gen import get_tex_paths


def new_mesh_obj(name: str, materials: list, parent=None):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    if parent is not None:
        obj.parent = parent
    for m in materials:
        obj.data.materials.append(m)
    return obj, mesh


def add_box(bm, center, size, mat_idx=0, rot_euler=None, bevel_w=0.0, segments=2, smooth=True):
    ret = bmesh.ops.create_cube(bm, size=1.0)
    verts = ret["verts"]
    m = Matrix.Translation(center)
    if rot_euler is not None:
        m = (
            m
            @ Matrix.Rotation(rot_euler[2], 4, "Z")
            @ Matrix.Rotation(rot_euler[1], 4, "Y")
            @ Matrix.Rotation(rot_euler[0], 4, "X")
        )
    m = m @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.transform(bm, matrix=m, verts=verts)
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx
        f.smooth = smooth
    if bevel_w > 0.0:
        edges = list({e for v in verts for e in v.link_edges})
        res = bmesh.ops.bevel(bm, geom=edges, offset=bevel_w, segments=segments, affect="EDGES", clamp_overlap=True)
        for f in res.get("faces", []):
            f.material_index = mat_idx
            f.smooth = smooth
    return verts


def add_cone(bm, center, r1, r2, depth, segments=14, mat_idx=0, rot_euler=None, smooth=True):
    ret = bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=True, segments=segments, radius1=r1, radius2=r2, depth=depth
    )
    verts = ret["verts"]
    m = Matrix.Translation(center)
    if rot_euler is not None:
        m = (
            m
            @ Matrix.Rotation(rot_euler[2], 4, "Z")
            @ Matrix.Rotation(rot_euler[1], 4, "Y")
            @ Matrix.Rotation(rot_euler[0], 4, "X")
        )
    bmesh.ops.transform(bm, matrix=m, verts=verts)
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx
        f.smooth = smooth
    return verts


def finish_mesh(bm, mesh, ground_to_zero=True):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    if ground_to_zero and bm.verts:
        min_z = min(v.co.z for v in bm.verts)
        if abs(min_z) > 1e-5:
            bmesh.ops.translate(bm, verts=bm.verts[:], vec=(0.0, 0.0, -min_z))
    bm.to_mesh(mesh)
    bm.free()


def build_pine(filename: str, height: float, tiers: int, radius_base: float, leaf_hex: str):
    """High-poly alpine spruce/pine (3.0k-4.8k tris): 16-seg trunk + dense layered bough fans (Pine_Leaf_Foliage)."""
    reset_scene()
    mat_trunk = make_textured_pbr_mat("Pine_Bark", get_tex_paths("bark_pine"), normal_strength=1.25, uv_scale=2.0)
    mat_leaf = make_pbr_mat("Pine_Leaf_Foliage", leaf_hex, roughness=0.60, double_sided=True)
    obj, mesh = new_mesh_obj("Pine", [mat_trunk, mat_leaf])
    bm = bmesh.new()

    add_cone(bm, (0.0, 0.0, height * 0.45), 0.34, 0.06, height * 0.90, segments=16, mat_idx=0)

    for ti in range(tiers):
        u = ti / max(1, tiers - 1)
        z_base = height * (0.16 + 0.74 * u)
        tier_h = (height * 0.27) * (1.0 - 0.44 * u)
        rad = radius_base * (1.0 - 0.66 * u)
        n_boughs = 12 if ti < 3 else (10 if ti < 5 else 8)
        add_cone(bm, (0.0, 0.0, z_base + tier_h * 0.45), rad * 0.78, rad * 0.14, tier_h, segments=16, mat_idx=1)
        # Double-layered dense star-like bough fans + lateral needle sub-sprigs (>= 6 cm wide against moire)
        for sub_layer in (0, 1):
            layer_z = z_base + sub_layer * (tier_h * 0.34)
            layer_r = rad * (1.16 if sub_layer == 0 else 0.88)
            for bi in range(n_boughs):
                az = (bi / n_boughs) * math.tau + ti * 0.45 + sub_layer * (math.pi / n_boughs)
                dx, dy = math.cos(az), math.sin(az)
                sx, sy = -dy, dx
                p0 = Vector((dx * rad * 0.14, dy * rad * 0.14, layer_z + tier_h * 0.48))
                p1 = Vector((dx * layer_r * 0.56, dy * layer_r * 0.56, layer_z + tier_h * 0.12))
                p2 = Vector((dx * layer_r, dy * layer_r, layer_z - 0.18))
                w0 = max(0.08, rad * 0.22)
                w1 = max(0.10, rad * 0.30)
                v0 = bm.verts.new(p0 - Vector((sx * w0, sy * w0, 0)))
                v1 = bm.verts.new(p0 + Vector((sx * w0, sy * w0, 0)))
                v2 = bm.verts.new(p1 + Vector((sx * w1, sy * w1, -0.05)))
                v3 = bm.verts.new(p1 - Vector((sx * w1, sy * w1, -0.05)))
                vt = bm.verts.new(p2)
                f1 = bm.faces.new((v0, v1, v2, v3))
                f2 = bm.faces.new((v3, v2, vt))
                f1.material_index = 1
                f2.material_index = 1
                f1.smooth = True
                f2.smooth = True
                # 3 pairs of angled needle tufts per bough for lush volumetric silhouette
                for sp_u in (0.35, 0.62, 0.82):
                    base_sp = p0.lerp(p2, sp_u)
                    sp_len = max(0.24, layer_r * (0.42 - 0.18 * sp_u))
                    sp_w = max(0.055, sp_len * 0.34)
                    for sgn in (-1.0, 1.0):
                        od = Vector((dx * 0.55 + sx * sgn * 0.82, dy * 0.55 + sy * sgn * 0.82, -0.26)).normalized()
                        mid_sp = base_sp + od * (sp_len * 0.55) + Vector((0.0, 0.0, 0.03))
                        tip_sp = base_sp + od * sp_len
                        fwd = Vector((dx, dy, -0.15)).normalized()
                        a0 = bm.verts.new(base_sp - fwd * sp_w)
                        a1 = bm.verts.new(base_sp + fwd * sp_w)
                        b0 = bm.verts.new(mid_sp - fwd * (sp_w * 0.72))
                        b1 = bm.verts.new(mid_sp + fwd * (sp_w * 0.72))
                        tp = bm.verts.new(tip_sp)
                        fa = bm.faces.new((a0, a1, b1, b0))
                        fb = bm.faces.new((b0, b1, tp))
                        fa.material_index = 1
                        fb.material_index = 1
                        fa.smooth = True
                        fb.smooth = True

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_alpine_grass_clump():
    reset_scene()
    mat_grass = make_pbr_mat("Alpine_Grass_Foliage", "#3D8E32", roughness=0.62, double_sided=True)
    obj, mesh = new_mesh_obj("AlpineGrassClump", [mat_grass])
    bm = bmesh.new()
    for bi in range(22):
        az = (bi / 22.0) * math.tau + (bi % 3) * 0.12
        r0 = 0.06 + (bi % 4) * 0.12
        h = 0.55 + (bi % 4) * 0.12
        lean = 0.25 + (bi % 3) * 0.14
        dx, dy = math.cos(az), math.sin(az)
        sx, sy = -dy, dx
        prev = None
        for si in range(5):
            u = si / 4.0
            w = max(0.032, 0.065 * (1.0 - 0.5 * u))
            p = Vector((dx * (r0 + lean * u * u), dy * (r0 + lean * u * u), h * math.sin(u * math.pi * 0.62)))
            v0 = bm.verts.new(p - Vector((sx * w, sy * w, 0)))
            v1 = bm.verts.new(p + Vector((sx * w, sy * w, 0)))
            if prev is not None:
                f = bm.faces.new((prev[0], prev[1], v1, v0))
                f.material_index = 0
                f.smooth = True
            prev = (v0, v1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "alpine_grass_clump.glb"))


def build_alpine_wildflower_patch():
    reset_scene()
    mat_leaf = make_pbr_mat("Alpine_Flower_Foliage", "#429636", roughness=0.60, double_sided=True)
    mat_y = make_pbr_mat("Alpine_Flower_Yellow", "#F6D432", roughness=0.45)
    mat_b = make_pbr_mat("Alpine_Flower_Blue", "#4A8BF5", roughness=0.45)
    mat_w = make_pbr_mat("Alpine_Flower_White", "#F8FAFC", roughness=0.45)
    obj, mesh = new_mesh_obj("AlpineWildflowerPatch", [mat_leaf, mat_y, mat_b, mat_w])
    bm = bmesh.new()
    for i in range(18):
        a = i * 2.39996
        r = 0.22 * math.sqrt(i + 1)
        x, y = math.cos(a) * r, math.sin(a) * r
        h = 0.34 + (i % 4) * 0.08
        add_box(bm, (x, y, h * 0.5), (0.05, 0.05, h), mat_idx=0)
        add_box(bm, (x, y, h + 0.05), (0.14, 0.14, 0.07), mat_idx=1 + (i % 3), bevel_w=0.02, segments=1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "alpine_wildflower_patch.glb"))


def build_fern_mountain():
    reset_scene()
    mat_fern = make_pbr_mat("Mountain_Fern_Leaf", "#2E7E32", roughness=0.58, double_sided=True)
    obj, mesh = new_mesh_obj("FernMountain", [mat_fern])
    bm = bmesh.new()
    for fi in range(12):
        az = (fi / 12.0) * math.tau
        dx, dy = math.cos(az), math.sin(az)
        sx, sy = -dy, dx
        prev = None
        for si in range(6):
            u = si / 5.0
            w = max(0.05, math.sin(u * math.pi) * 0.22 + 0.05 * (1.0 - u))
            p = Vector((dx * u * 1.15, dy * u * 1.15, 0.10 + math.sin(u * math.pi * 0.78) * 0.50 - (u ** 2.2) * 0.25))
            v0 = bm.verts.new(p - Vector((sx * w, sy * w, 0.02)))
            v1 = bm.verts.new(p + Vector((sx * w, sy * w, 0.02)))
            if prev is not None:
                f = bm.faces.new((prev[0], prev[1], v1, v0))
                f.material_index = 0
                f.smooth = True
            prev = (v0, v1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "fern_mountain.glb"))


def build_alpine_cliff(filename: str, sx: float, sy: float, sz: float, seed: float, snow_thresh: float = 0.52):
    reset_scene()
    mat_granite = make_textured_pbr_mat("Alpine_Granite", get_tex_paths("cliff_strata"), tint_hex="#929BA8", normal_strength=1.35, uv_scale=2.5)
    mat_dark = make_textured_pbr_mat("Alpine_Slate", get_tex_paths("cliff_strata"), tint_hex="#687280", normal_strength=1.40, uv_scale=2.0)
    mat_snow = make_pbr_mat("Alpine_Snow", "#F2F6FC", roughness=0.45)
    obj, mesh = new_mesh_obj("AlpineCliff", [mat_granite, mat_dark, mat_snow])
    bm = bmesh.new()
    ret = bmesh.ops.create_icosphere(bm, subdivisions=4, radius=1.0)
    for v in ret["verts"]:
        p = v.co
        ridge = abs(math.sin(p.x * 3.2 + seed) * math.cos(p.y * 2.8 - seed))
        strata = 0.05 * math.sin(p.z * 12.0 + seed)
        disp = 0.78 + 0.28 * ridge + 0.10 * math.sin(p.z * 5.0 + seed) + strata
        v.co.x = p.x * sx * 0.5 * disp
        v.co.y = p.y * sy * 0.5 * disp
        v.co.z = max(-0.15, (p.z + 0.78) * sz * 0.58 * disp)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True
        cz = f.calc_center_median().z
        if f.normal.z > 0.58 and cz > sz * snow_thresh:
            f.material_index = 2
        elif f.normal.z < 0.25:
            f.material_index = 1
        else:
            f.material_index = 0
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_wooden_fence():
    reset_scene()
    mat_wood = make_pbr_mat("Alpine_Fence_Wood", "#8C6239", roughness=0.80)
    obj, mesh = new_mesh_obj("WoodenFence", [mat_wood])
    bm = bmesh.new()
    for px in (-2.0, 0.0, 2.0):
        add_box(bm, (px, 0.0, 0.58), (0.14, 0.14, 1.16), mat_idx=0, bevel_w=0.02)
    add_box(bm, (0.0, 0.0, 0.88), (4.35, 0.08, 0.14), mat_idx=0, bevel_w=0.015)
    add_box(bm, (0.0, 0.0, 0.48), (4.35, 0.08, 0.14), mat_idx=0, bevel_w=0.015)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "wooden_fence.glb"))


def build_chalet():
    reset_scene()
    mat_stone = make_pbr_mat("Chalet_Stone", "#848A92", roughness=0.85)
    mat_wood = make_textured_pbr_mat("Chalet_Timber", get_tex_paths("wood_plank"), tint_hex="#A87444", normal_strength=1.2, uv_scale=2.5)
    mat_roof = make_pbr_mat("Chalet_SnowRoof", "#EDF4FA", roughness=0.48)
    mat_glow = make_pbr_mat("Chalet_Window", "#FFD484", roughness=0.20, emissive_hex="#FFC868", emissive_strength=1.2)
    obj, mesh = new_mesh_obj("Chalet", [mat_stone, mat_wood, mat_roof, mat_glow])
    bm = bmesh.new()
    add_box(bm, (0, 0, 1.5), (9.0, 7.6, 3.0), mat_idx=0, bevel_w=0.10)
    add_box(bm, (0, 0, 4.4), (9.4, 8.0, 2.8), mat_idx=1, bevel_w=0.10)
    # Pitched snow roof
    add_box(bm, (-2.6, 0, 6.8), (6.0, 9.2, 0.45), mat_idx=2, rot_euler=(0, math.radians(-30.0), 0), bevel_w=0.08)
    add_box(bm, (2.6, 0, 6.8), (6.0, 9.2, 0.45), mat_idx=2, rot_euler=(0, math.radians(30.0), 0), bevel_w=0.08)
    for wx in (-2.4, 0.0, 2.4):
        add_box(bm, (wx, 4.02, 4.3), (1.1, 0.12, 1.25), mat_idx=3)
        add_box(bm, (wx, -4.02, 4.3), (1.1, 0.12, 1.25), mat_idx=3)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "chalet_a.glb"))


def build_waterfall_ribbon():
    reset_scene()
    mat_water = make_pbr_mat("Waterfall_Foam_Leaf", "#D8F6FF", roughness=0.18, emissive_hex="#88E4FF", emissive_strength=0.65, double_sided=True)
    obj, mesh = new_mesh_obj("WaterfallRibbon", [mat_water])
    bm = bmesh.new()
    prev = None
    for i in range(16):
        u = i / 15.0
        z = (1.0 - u) * 24.0
        y = 2.8 * (u ** 1.4)
        w = 2.4 + u * 1.8
        v0 = bm.verts.new((-w, y, z))
        v1 = bm.verts.new((w, y, z))
        if prev is not None:
            f = bm.faces.new((prev[0], prev[1], v1, v0))
            f.material_index = 0
            f.smooth = True
        prev = (v0, v1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "waterfall_ribbon.glb"))


def build_hawk():
    """Animated alpine hawk with separate Wing_L / Wing_R child nodes for live flapping."""
    reset_scene()
    mat_body = make_pbr_mat("Hawk_Brown", "#5A3C24", roughness=0.62)
    mat_tip = make_pbr_mat("Hawk_Dark", "#2A1C12", roughness=0.65)
    root = bpy.data.objects.new("Hawk_Root", None)
    bpy.context.collection.objects.link(root)

    body_obj, body_mesh = new_mesh_obj("Hawk_Body", [mat_body, mat_tip], parent=root)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.10), (0.24, 0.78, 0.20), mat_idx=0, bevel_w=0.06)
    add_box(bm, (0, -0.44, 0.10), (0.30, 0.26, 0.05), mat_idx=1, bevel_w=0.015)
    finish_mesh(bm, body_mesh, ground_to_zero=False)

    for tag, sx in (("L", -1.0), ("R", 1.0)):
        w_obj, w_mesh = new_mesh_obj(f"Wing_{tag}", [mat_body, mat_tip], parent=root)
        w_obj.location = (sx * 0.11, 0.04, 0.14)
        bm_w = bmesh.new()
        add_box(bm_w, (sx * 0.48, 0.0, 0.04), (0.95, 0.34, 0.06), mat_idx=0, rot_euler=(0, -sx * 0.10, -sx * 0.08), bevel_w=0.02)
        add_box(bm_w, (sx * 1.08, -0.09, 0.02), (0.48, 0.26, 0.05), mat_idx=1, rot_euler=(0, sx * 0.08, -sx * 0.18), bevel_w=0.015)
        finish_mesh(bm_w, w_mesh, ground_to_zero=False)

    prepare_and_export_glb(os.path.join(OUT_DIR, "hawk.glb"))


def build_alpine_gondola_tower():
    reset_scene()
    mat_steel = make_pbr_mat("Gondola_Tower_Steel", "#76808C", roughness=0.42, metallic=0.72)
    mat_red = make_pbr_mat("Gondola_Tower_Red", "#D8382C", roughness=0.38)
    obj, mesh = new_mesh_obj("AlpineGondolaTower", [mat_steel, mat_red])
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 1.0), (4.4, 4.4, 2.0), mat_idx=0, bevel_w=0.12)
    add_cone(bm, (0.0, 0.0, 13.5), 1.05, 0.52, 25.0, segments=14, mat_idx=0)
    add_box(bm, (0.0, 0.0, 24.5), (9.8, 1.1, 1.0), mat_idx=1, bevel_w=0.08)
    for sx in (-4.4, 4.4):
        add_cone(bm, (sx, 0.0, 25.4), 0.72, 0.72, 0.45, segments=16, mat_idx=0, rot_euler=(0.0, math.radians(90.0), 0.0))
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "alpine_gondola_tower.glb"))


def build_cable_car():
    reset_scene()
    mat_red = make_pbr_mat("CableCar_Red", "#E02E2E", roughness=0.25, clearcoat=0.8)
    mat_glass = make_pbr_mat("CableCar_Glass", "#1C3A56", roughness=0.10, metallic=0.35)
    mat_steel = make_pbr_mat("CableCar_Steel", "#8E98A4", roughness=0.35, metallic=0.78)
    obj, mesh = new_mesh_obj("CableCar", [mat_red, mat_glass, mat_steel])
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 1.2), (2.6, 4.2, 2.3), mat_idx=0, bevel_w=0.28, segments=3)
    add_box(bm, (0.0, 0.0, 1.45), (2.68, 3.6, 1.05), mat_idx=1, bevel_w=0.05)
    add_box(bm, (0.0, 0.0, 3.35), (0.35, 0.45, 2.2), mat_idx=2)
    add_box(bm, (0.0, 0.0, 4.55), (0.55, 1.65, 0.45), mat_idx=2, bevel_w=0.05)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "cable_car.glb"))


def build_alpine_start_arch():
    reset_scene()
    mat_wood = make_pbr_mat("Arch_Timber", "#6B4526", roughness=0.72)
    mat_white = make_pbr_mat("Arch_SnowWhite", "#EFF4F8", roughness=0.38)
    mat_cyan = make_pbr_mat("Arch_AlpineBlue", "#1A9EE8", roughness=0.28, metallic=0.18)
    mat_led = make_pbr_mat("Arch_LED", "#52D8FF", roughness=0.14, emissive_hex="#52D8FF", emissive_strength=1.35)
    mat_lamp = make_pbr_mat("StartLamp_Mat", "#FF3B30", roughness=0.20, emissive_hex="#FF3B30", emissive_strength=1.4)
    mat_banner = make_pbr_mat("Arch_Banner_Foliage", "#E84838", roughness=0.45, double_sided=True)

    root = bpy.data.objects.new("StartArch_Root", None)
    bpy.context.collection.objects.link(root)
    obj, mesh = new_mesh_obj("StartArch_Frame", [mat_wood, mat_white, mat_cyan, mat_led, mat_banner], parent=root)
    bm = bmesh.new()
    for sx in (-10.2, 10.2):
        add_box(bm, (sx, 0.0, 3.6), (1.05, 1.45, 7.2), mat_idx=0, bevel_w=0.06)
        add_box(bm, (sx, 0.0, 4.8), (1.14, 1.52, 0.58), mat_idx=2, bevel_w=0.04)
        add_cone(bm, (sx, 0.0, 8.3), 0.05, 0.04, 2.2, segments=10, mat_idx=0)
        add_box(bm, (sx + math.copysign(0.55, sx), 0.0, 8.85), (1.05, 0.04, 0.65), mat_idx=4, bevel_w=0.01)
    add_box(bm, (0.0, 0.0, 6.85), (21.6, 1.12, 1.40), mat_idx=1, bevel_w=0.06)
    add_box(bm, (0.0, 0.0, 6.12), (20.2, 1.18, 0.16), mat_idx=3, bevel_w=0.02)
    add_box(bm, (0.0, -0.58, 6.88), (13.2, 0.08, 0.92), mat_idx=2, bevel_w=0.02)
    for lx in (-2.4, -0.8, 0.8, 2.4):
        add_box(bm, (lx, -0.62, 5.75), (0.48, 0.28, 0.48), mat_idx=0, bevel_w=0.03)
    finish_mesh(bm, mesh)
    for li, lx in enumerate((-2.4, -0.8, 0.8, 2.4)):
        l_obj, l_mesh = new_mesh_obj(f"StartLamp_{li}", [mat_lamp], parent=root)
        bm_l = bmesh.new()
        add_cone(bm_l, (lx, -0.76, 5.75), 0.16, 0.16, 0.06, segments=16, mat_idx=0, rot_euler=(math.radians(90.0), 0.0, 0.0))
        finish_mesh(bm_l, l_mesh, ground_to_zero=False)
    prepare_and_export_glb(os.path.join(OUT_DIR, "start_arch.glb"))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_pine("pine_a.glb", height=11.5, tiers=6, radius_base=3.0, leaf_hex="#246E36")
    build_pine("pine_b.glb", height=8.8, tiers=5, radius_base=2.5, leaf_hex="#2E7C3E")
    build_pine("pine_c.glb", height=14.2, tiers=7, radius_base=3.4, leaf_hex="#1E6030")
    build_alpine_grass_clump()
    build_alpine_wildflower_patch()
    build_fern_mountain()
    build_alpine_cliff("alpine_cliff_a.glb", sx=16.0, sy=12.0, sz=14.0, seed=2.1, snow_thresh=0.52)
    build_alpine_cliff("alpine_cliff_b.glb", sx=22.0, sy=15.0, sz=19.0, seed=5.8, snow_thresh=0.48)
    build_alpine_cliff("snow_peak_distant.glb", sx=68.0, sy=58.0, sz=62.0, seed=8.4, snow_thresh=0.35)
    build_alpine_cliff("alpine_boulder.glb", sx=3.6, sy=3.1, sz=2.4, seed=3.3, snow_thresh=0.95)
    build_wooden_fence()
    build_chalet()
    build_waterfall_ribbon()
    build_hawk()
    build_alpine_gondola_tower()
    build_cable_car()
    build_alpine_start_arch()
    print(f"Generated 17 high-poly Alpine props in {OUT_DIR}")


if __name__ == "__main__":
    main()
