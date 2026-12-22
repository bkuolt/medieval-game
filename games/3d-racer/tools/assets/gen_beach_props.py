"""Procedural Blender 5.x generator for all 15 Coral Coast Loop beach props -> games/3d-racer/assets/models/beach/*.glb.

All assets satisfy validate_racer_glb.mjs:
- Factor-only PBR, triangulated meshes, NORMAL + TEXCOORD_0
- Y-up after glTF export, origin at ground (min.y == 0.000)
- Foliage materials named with 'leaf'/'foliage'/'bush' for automatic GPU wind sway in pbr.wgsl
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "models", "beach")
sys.path.insert(0, SCRIPT_DIR)

from normalize_glb import make_pbr_mat, prepare_and_export_glb, reset_scene


def new_mesh_obj(name: str, materials: list):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for m in materials:
        obj.data.materials.append(m)
    return obj, mesh


def add_box(bm, center, size, mat_idx=0, rot_euler=None, smooth=False):
    ret = bmesh.ops.create_cube(bm, size=1.0)
    verts = ret["verts"]
    m = Matrix.Translation(center)
    if rot_euler is not None:
        m = m @ Matrix.Rotation(rot_euler[2], 4, "Z") @ Matrix.Rotation(rot_euler[1], 4, "Y") @ Matrix.Rotation(rot_euler[0], 4, "X")
    m = m @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    bmesh.ops.transform(bm, matrix=m, verts=verts)
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx
        f.smooth = smooth
    return verts


def add_cone(bm, center, r1, r2, depth, segments=10, mat_idx=0, rot_euler=None, smooth=True):
    ret = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=True, segments=segments, radius1=r1, radius2=r2, depth=depth)
    verts = ret["verts"]
    m = Matrix.Translation(center)
    if rot_euler is not None:
        m = m @ Matrix.Rotation(rot_euler[2], 4, "Z") @ Matrix.Rotation(rot_euler[1], 4, "Y") @ Matrix.Rotation(rot_euler[0], 4, "X")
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


def build_palm(filename: str, height: float, bend_x: float, frond_count: int):
    reset_scene()
    mat_trunk = make_pbr_mat("Palm_Bark", "#8A6542", roughness=0.86)
    mat_leaf = make_pbr_mat("Palm_Leaf_Foliage", "#2E7D28", roughness=0.58, double_sided=True)
    mat_coconut = make_pbr_mat("Palm_Coconut", "#5C3D22", roughness=0.75)

    obj, mesh = new_mesh_obj("Palm", [mat_trunk, mat_leaf, mat_coconut])
    bm = bmesh.new()

    segs = 8
    prev_ring = None
    top_pos = Vector((0.0, 0.0, 0.0))
    for i in range(segs + 1):
        t = i / segs
        cx = bend_x * (t ** 1.7)
        cy = 0.25 * math.sin(t * math.pi)
        cz = t * height
        r = 0.26 * (1.0 - 0.55 * t)
        ring = []
        for k in range(7):
            a = (k / 7.0) * math.tau
            ring.append(bm.verts.new((cx + math.cos(a) * r, cy + math.sin(a) * r, cz)))
        if prev_ring is not None:
            for k in range(7):
                kn = (k + 1) % 7
                f = bm.faces.new((prev_ring[k], prev_ring[kn], ring[kn], ring[k]))
                f.material_index = 0
                f.smooth = False
        prev_ring = ring
        top_pos = Vector((cx, cy, cz))

    # Coconuts cluster
    for ci in range(3):
        a = ci * (math.tau / 3.0)
        add_cone(bm, top_pos + Vector((math.cos(a) * 0.22, math.sin(a) * 0.22, -0.18)), 0.12, 0.08, 0.24, segments=6, mat_idx=2)

    # Arching fan fronds
    for fi in range(frond_count):
        az = (fi / frond_count) * math.tau + (0.2 if fi % 2 else 0.0)
        pitch = 0.22 if (fi % 2 == 0) else 0.52
        f_len = 2.6 + (fi % 3) * 0.35
        dir_xy = Vector((math.cos(az), math.sin(az), 0.0))
        side_xy = Vector((-math.sin(az), math.cos(az), 0.0))
        pts = []
        for si in range(5):
            u = si / 4.0
            rad_xy = u * f_len
            z_off = math.sin(u * math.pi * 0.72) * (0.95 + pitch) - (u ** 2.2) * (1.15 + 0.35 * pitch)
            w = math.sin(u * math.pi) * 0.52 + 0.05 * (1.0 - u)
            p_c = top_pos + dir_xy * rad_xy + Vector((0.0, 0.0, z_off))
            v_l = bm.verts.new(p_c - side_xy * w + Vector((0.0, 0.0, -0.06 * w)))
            v_m = bm.verts.new(p_c + Vector((0.0, 0.0, 0.04)))
            v_r = bm.verts.new(p_c + side_xy * w + Vector((0.0, 0.0, -0.06 * w)))
            pts.append((v_l, v_m, v_r))
        for si in range(4):
            l0, m0, r0 = pts[si]
            l1, m1, r1 = pts[si + 1]
            for quad in ((l0, m0, m1, l1), (m0, r0, r1, m1)):
                f = bm.faces.new(quad)
                f.material_index = 1
                f.smooth = False

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_cliff(filename: str, sx: float, sy: float, sz: float, seed: float):
    reset_scene()
    mat_rock = make_pbr_mat("Cliff_Ochre", "#C28E5F", roughness=0.88)
    mat_grass = make_pbr_mat("Cliff_Grass_Top", "#4D8A34", roughness=0.82)
    obj, mesh = new_mesh_obj("Cliff", [mat_rock, mat_grass])
    bm = bmesh.new()
    ret = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.0)
    for v in ret["verts"]:
        p = v.co
        n1 = math.sin(p.x * 3.1 + seed) * math.cos(p.y * 2.7 - seed * 0.5)
        n2 = math.sin(p.z * 4.3 + p.x * 2.1 + seed)
        disp = 0.82 + 0.22 * n1 + 0.12 * n2
        v.co.x = p.x * sx * 0.5 * disp
        v.co.y = p.y * sy * 0.5 * disp
        v.co.z = max(-0.2, (p.z + 0.72) * sz * 0.55 * disp)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = False
        f.material_index = 1 if (f.normal.z > 0.72 and f.calc_center_median().z > sz * 0.45) else 0
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_lighthouse():
    reset_scene()
    mat_white = make_pbr_mat("Lighthouse_White", "#F0F2F5", roughness=0.45)
    mat_red = make_pbr_mat("Lighthouse_Red", "#D43B32", roughness=0.42)
    mat_dark = make_pbr_mat("Lighthouse_Roof", "#26303D", roughness=0.50, metallic=0.25)
    mat_glow = make_pbr_mat("Lighthouse_Lantern", "#FFF1B8", roughness=0.15, emissive_hex="#FFE89C", emissive_strength=2.6)
    obj, mesh = new_mesh_obj("Lighthouse", [mat_white, mat_red, mat_dark, mat_glow])
    bm = bmesh.new()
    # Tapered tower bands
    add_cone(bm, (0, 0, 3.0), 2.8, 2.4, 6.0, segments=14, mat_idx=0)
    add_cone(bm, (0, 0, 8.5), 2.4, 2.05, 5.0, segments=14, mat_idx=1)
    add_cone(bm, (0, 0, 14.0), 2.05, 1.72, 6.0, segments=14, mat_idx=0)
    add_cone(bm, (0, 0, 18.2), 1.72, 1.55, 2.4, segments=14, mat_idx=1)
    # Gallery ring
    add_cone(bm, (0, 0, 19.65), 2.15, 2.15, 0.5, segments=14, mat_idx=2)
    # Glowing lantern room + dark dome
    add_cone(bm, (0, 0, 21.0), 1.35, 1.35, 2.2, segments=12, mat_idx=3)
    add_cone(bm, (0, 0, 23.0), 1.55, 0.08, 2.0, segments=12, mat_idx=2)
    # Keeper house at base
    add_box(bm, (3.6, 0.0, 2.0), (4.4, 3.8, 4.0), mat_idx=0)
    add_cone(bm, (3.6, 0.0, 4.9), 3.2, 0.2, 1.8, segments=4, mat_idx=1, rot_euler=(0, 0, math.pi / 4))
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "lighthouse.glb"))


def build_umbrella(filename: str, color_a: str, color_b: str):
    reset_scene()
    mat_wood = make_pbr_mat("Umbrella_Pole", "#A87C4F", roughness=0.72)
    mat_a = make_pbr_mat("Umbrella_A", color_a, roughness=0.55, double_sided=True)
    mat_b = make_pbr_mat("Umbrella_B", color_b, roughness=0.55, double_sided=True)
    obj, mesh = new_mesh_obj("Umbrella", [mat_wood, mat_a, mat_b])
    bm = bmesh.new()
    add_cone(bm, (0, 0, 1.25), 0.045, 0.04, 2.5, segments=8, mat_idx=0)
    # 8-segment canopy alternating colors
    apex = bm.verts.new((0.0, 0.0, 2.55))
    rim = [bm.verts.new((math.cos(i * math.tau / 8.0) * 1.45, math.sin(i * math.tau / 8.0) * 1.45, 1.98)) for i in range(8)]
    for i in range(8):
        f = bm.faces.new((apex, rim[i], rim[(i + 1) % 8]))
        f.material_index = 1 if (i % 2 == 0) else 2
        f.smooth = False
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_lounger():
    reset_scene()
    mat_wood = make_pbr_mat("Lounger_Wood", "#C49562", roughness=0.70)
    mat_cloth = make_pbr_mat("Lounger_Cloth", "#F4F6F8", roughness=0.75)
    obj, mesh = new_mesh_obj("Lounger", [mat_wood, mat_cloth])
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 0.32), (0.76, 1.95, 0.08), mat_idx=0)
    add_box(bm, (0.0, 0.15, 0.40), (0.68, 1.35, 0.08), mat_idx=1)
    add_box(bm, (0.0, -0.68, 0.62), (0.68, 0.65, 0.08), mat_idx=1, rot_euler=(math.radians(34.0), 0, 0))
    for lx in (-0.32, 0.32):
        for ly in (-0.75, 0.75):
            add_box(bm, (lx, ly, 0.16), (0.06, 0.06, 0.32), mat_idx=0)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "lounger.glb"))


def build_pavilion():
    reset_scene()
    mat_wood = make_pbr_mat("Pavilion_Wood", "#B88A58", roughness=0.72)
    mat_roof = make_pbr_mat("Pavilion_Canopy", "#F5F7FA", roughness=0.58)
    mat_trim = make_pbr_mat("Pavilion_Cyan", "#16B5C8", roughness=0.45)
    obj, mesh = new_mesh_obj("Pavilion", [mat_wood, mat_roof, mat_trim])
    bm = bmesh.new()
    for px in (-1.8, 1.8):
        for py in (-1.8, 1.8):
            add_box(bm, (px, py, 1.35), (0.14, 0.14, 2.7), mat_idx=0)
    add_box(bm, (0, 0, 2.72), (4.0, 4.0, 0.18), mat_idx=2)
    add_cone(bm, (0, 0, 3.35), 2.95, 0.12, 1.15, segments=4, mat_idx=1, rot_euler=(0, 0, math.pi / 4), smooth=False)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "pavilion.glb"))


def build_coastal_house(filename: str, w: float, d: float, h: float, roof_hex: str):
    reset_scene()
    mat_wall = make_pbr_mat("House_Stucco", "#F2ECE1", roughness=0.76)
    mat_roof = make_pbr_mat("House_Roof", roof_hex, roughness=0.62)
    mat_win = make_pbr_mat("House_Window", "#294D6E", roughness=0.18, metallic=0.20)
    obj, mesh = new_mesh_obj("CoastalHouse", [mat_wall, mat_roof, mat_win])
    bm = bmesh.new()
    add_box(bm, (0, 0, h * 0.5), (w, d, h), mat_idx=0)
    add_box(bm, (0, 0, h + 0.35), (w + 0.4, d + 0.4, 0.7), mat_idx=1)
    # Windows on all 4 facades
    floors = max(1, int(h // 3.0))
    for fl in range(floors):
        wz = 1.6 + fl * 2.8
        for wx in (-w * 0.26, 0.0, w * 0.26):
            add_box(bm, (wx, d * 0.505, wz), (1.1, 0.08, 1.3), mat_idx=2)
            add_box(bm, (wx, -d * 0.505, wz), (1.1, 0.08, 1.3), mat_idx=2)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_chevron_sign():
    reset_scene()
    mat_post = make_pbr_mat("Chevron_Post", "#6E7782", roughness=0.55, metallic=0.45)
    mat_orange = make_pbr_mat("Chevron_Orange", "#E87A24", roughness=0.38)
    mat_white = make_pbr_mat("Chevron_White", "#F4F6F8", roughness=0.35)
    mat_black = make_pbr_mat("Chevron_Arrow", "#171A1F", roughness=0.45)
    obj, mesh = new_mesh_obj("ChevronSign", [mat_post, mat_orange, mat_white, mat_black])
    bm = bmesh.new()
    # Post
    add_box(bm, (0.0, 0.0, 0.75), (0.11, 0.11, 1.50), mat_idx=0)
    # Orange outer frame (faces Blender -Y -> glTF +Z so facing oncoming driver!)
    add_box(bm, (0.0, 0.0, 1.68), (1.28, 0.09, 1.04), mat_idx=1)
    # White inner board on both faces
    add_box(bm, (0.0, -0.05, 1.68), (1.10, 0.02, 0.86), mat_idx=2)
    add_box(bm, (0.0, 0.05, 1.68), (1.10, 0.02, 0.86), mat_idx=2)
    # Bold black '>' chevron arms on front face
    add_box(bm, (0.02, -0.068, 1.84), (0.56, 0.02, 0.16), mat_idx=3, rot_euler=(0.0, math.radians(32.0), 0.0))
    add_box(bm, (0.02, -0.068, 1.52), (0.56, 0.02, 0.16), mat_idx=3, rot_euler=(0.0, math.radians(-32.0), 0.0))
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "chevron_sign.glb"))


def build_streetlamp():
    reset_scene()
    mat_metal = make_pbr_mat("Lamp_Metal", "#7A838E", roughness=0.38, metallic=0.65)
    mat_glow = make_pbr_mat("Lamp_Head", "#FFF7DC", roughness=0.20, emissive_hex="#FFF0C4", emissive_strength=1.4)
    obj, mesh = new_mesh_obj("Streetlamp", [mat_metal, mat_glow])
    bm = bmesh.new()
    add_cone(bm, (0, 0, 3.0), 0.13, 0.08, 6.0, segments=8, mat_idx=0)
    add_box(bm, (0.95, 0.0, 6.18), (1.95, 0.10, 0.10), mat_idx=0, rot_euler=(0.0, math.radians(-10.0), 0.0))
    add_box(bm, (1.88, 0.0, 6.32), (0.48, 0.24, 0.12), mat_idx=0)
    add_box(bm, (1.88, 0.0, 6.24), (0.38, 0.18, 0.04), mat_idx=1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "streetlamp.glb"))


def build_start_arch():
    reset_scene()
    mat_white = make_pbr_mat("Arch_White", "#EDF2F7", roughness=0.35, metallic=0.12)
    mat_cyan = make_pbr_mat("Arch_Cyan", "#10B8D6", roughness=0.28, metallic=0.20)
    mat_dark = make_pbr_mat("Arch_Dark", "#1C232D", roughness=0.50, metallic=0.35)
    mat_led = make_pbr_mat("Arch_LED", "#1CEBFF", roughness=0.15, emissive_hex="#1CEBFF", emissive_strength=2.2)
    obj, mesh = new_mesh_obj("StartArch", [mat_white, mat_cyan, mat_dark, mat_led])
    bm = bmesh.new()
    # Left & Right pylons (clear span 16.4 m > 15 m road)
    for sx in (-8.5, 8.5):
        add_box(bm, (sx, 0.0, 3.4), (0.95, 1.35, 6.8), mat_idx=0)
        add_box(bm, (sx, 0.0, 1.2), (1.15, 1.55, 2.4), mat_idx=2)
        add_box(bm, (sx, 0.0, 4.6), (1.02, 1.42, 0.55), mat_idx=1)
    # Overhead truss banner
    add_box(bm, (0.0, 0.0, 6.65), (18.2, 1.10, 1.45), mat_idx=0)
    add_box(bm, (0.0, 0.0, 5.95), (17.2, 1.18, 0.22), mat_idx=3)
    add_box(bm, (0.0, -0.58, 6.68), (11.5, 0.08, 0.92), mat_idx=1)
    add_box(bm, (0.0, 0.58, 6.68), (11.5, 0.08, 0.92), mat_idx=1)
    # Start signal pods
    for lx in (-2.4, -0.8, 0.8, 2.4):
        add_box(bm, (lx, -0.62, 5.65), (0.42, 0.25, 0.42), mat_idx=2)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "start_arch.glb"))


def build_shrub_flower():
    reset_scene()
    mat_bush = make_pbr_mat("Shrub_Bush_Foliage", "#3D7E2B", roughness=0.72)
    mat_flower = make_pbr_mat("Shrub_Flower", "#F5B82E", roughness=0.55)
    obj, mesh = new_mesh_obj("ShrubFlower", [mat_bush, mat_flower])
    bm = bmesh.new()
    for i in range(5):
        a = i * (math.tau / 5.0)
        r = 0.35 if i > 0 else 0.0
        rad = 0.45 if i == 0 else 0.32
        ret = bmesh.ops.create_icosphere(bm, subdivisions=1, radius=rad)
        bmesh.ops.translate(bm, verts=ret["verts"], vec=(math.cos(a) * r, math.sin(a) * r, rad * 0.85))
        for f in {f for v in ret["verts"] for f in v.link_faces}:
            f.material_index = 0
            f.smooth = False
    for i in range(4):
        a = i * (math.tau / 4.0) + 0.4
        add_box(bm, (math.cos(a) * 0.36, math.sin(a) * 0.36, 0.72), (0.14, 0.14, 0.14), mat_idx=1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "shrub_flower.glb"))


def build_rock_islet():
    build_cliff("rock_islet.glb", sx=8.5, sy=7.0, sz=5.5, seed=7.3)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_palm("palm_a.glb", height=9.2, bend_x=1.45, frond_count=9)
    build_palm("palm_b.glb", height=7.2, bend_x=-1.10, frond_count=8)
    build_cliff("cliff_a.glb", sx=12.0, sy=9.5, sz=8.5, seed=1.4)
    build_cliff("cliff_b.glb", sx=17.5, sy=12.0, sz=11.0, seed=4.2)
    build_lighthouse()
    build_umbrella("umbrella_a.glb", "#E03E36", "#F7C839")
    build_umbrella("umbrella_b.glb", "#15B8D0", "#F4F6F8")
    build_lounger()
    build_pavilion()
    build_coastal_house("coastal_house_a.glb", w=9.0, d=7.5, h=8.5, roof_hex="#C85B38")
    build_coastal_house("coastal_house_b.glb", w=11.5, d=8.5, h=11.5, roof_hex="#3A7CA5")
    build_chevron_sign()
    build_streetlamp()
    build_start_arch()
    build_shrub_flower()
    build_rock_islet()
    print(f"Generated 16 Coral Coast beach props in {OUT_DIR}")


if __name__ == "__main__":
    main()
