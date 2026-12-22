"""High-Poly Soft Comic-PBR Blender 5.0.1 generator for Coral Coast Loop beach & ocean props
-> games/3d-racer/assets/models/beach/*.glb.

Conventions:
- Y-up after glTF export, min.y == 0.000
- Foliage/grass/umbrella/banner/sail materials contain leaf/foliage/bush/grass/flower/fern (never bark/trunk)
- Beveled rocks/buildings & wide blades (>= 5 cm) for zero-aliasing Comic-PBR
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


def add_cone(bm, center, r1, r2, depth, segments=16, mat_idx=0, rot_euler=None, smooth=True):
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


def build_palm(filename: str, height: float, bend_x: float, frond_count: int):
    """High-poly palm (~4,000-5,000 tris): 24-seg ringed trunk + 16-20 pinnate fronds with double leaflets."""
    reset_scene()
    mat_trunk = make_textured_pbr_mat("Palm_Bark", get_tex_paths("bark_palm"), normal_strength=1.2, uv_scale=2.0)
    mat_leaf = make_pbr_mat("Palm_Leaf_Foliage", "#2E8A28", roughness=0.52, double_sided=True)
    mat_coconut = make_pbr_mat("Palm_Coconut", "#5C3D22", roughness=0.72)

    obj, mesh = new_mesh_obj("Palm", [mat_trunk, mat_leaf, mat_coconut])
    bm = bmesh.new()

    segs = 24
    ring_sides = 18
    prev_ring = None
    top_pos = Vector((0.0, 0.0, 0.0))
    for i in range(segs + 1):
        t = i / segs
        cx = bend_x * (t ** 1.65)
        cy = 0.28 * math.sin(t * math.pi)
        cz = t * height
        # Enhanced bark ridge rings (2 extra undulation harmonics)
        ridge = 1.0 + 0.09 * math.sin(t * segs * math.pi) + 0.035 * math.cos(t * (segs + 4) * math.pi)
        r = 0.28 * (1.0 - 0.56 * t) * ridge
        ring = []
        for k in range(ring_sides):
            a = (k / ring_sides) * math.tau
            ring.append(bm.verts.new((cx + math.cos(a) * r, cy + math.sin(a) * r, cz)))
        if prev_ring is not None:
            for k in range(ring_sides):
                kn = (k + 1) % ring_sides
                f = bm.faces.new((prev_ring[k], prev_ring[kn], ring[kn], ring[k]))
                f.material_index = 0
                f.smooth = True
        prev_ring = ring
        top_pos = Vector((cx, cy, cz))

    # Coconuts cluster
    for ci in range(5):
        a = ci * (math.tau / 5.0) + 0.3
        sph = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.14)
        bmesh.ops.translate(bm, verts=sph["verts"], vec=top_pos + Vector((math.cos(a) * 0.22, math.sin(a) * 0.22, -0.20)))
        for f in {f for v in sph["verts"] for f in v.link_faces}:
            f.material_index = 2
            f.smooth = True

    # 16-20 arching pinnate fronds with spine + 12 segments & double-layered wide leaflets
    for fi in range(frond_count):
        az = (fi / frond_count) * math.tau + (0.17 if fi % 2 else 0.0)
        tier = fi % 3
        pitch = 0.15 + tier * 0.22
        f_len = 2.7 + (fi % 3) * 0.42
        dir_xy = Vector((math.cos(az), math.sin(az), 0.0))
        side_xy = Vector((-math.sin(az), math.cos(az), 0.0))

        n_seg = 12
        rib_pts = []
        for si in range(n_seg + 1):
            u = si / n_seg
            rad_xy = u * f_len
            z_off = math.sin(u * math.pi * 0.72) * (0.95 + pitch) - (u ** 2.15) * (1.25 + 0.35 * pitch)
            rib_pts.append(top_pos + dir_xy * rad_xy + Vector((0.0, 0.0, z_off)))

        for si in range(n_seg):
            p0, p1 = rib_pts[si], rib_pts[si + 1]
            u0 = si / n_seg
            w0 = 0.055 * (1.0 - 0.55 * u0)
            v0 = bm.verts.new(p0 - side_xy * w0)
            v1 = bm.verts.new(p0 + side_xy * w0)
            v2 = bm.verts.new(p1 + side_xy * (w0 * 0.85))
            v3 = bm.verts.new(p1 - side_xy * (w0 * 0.85))
            f = bm.faces.new((v0, v1, v2, v3))
            f.material_index = 1
            f.smooth = True

            if 1 <= si <= n_seg - 1:
                env = math.sin(u0 * math.pi)
                lf_len = (0.36 + 0.50 * env)
                lf_w = 0.082  # >= 8 cm wide for zero-aliasing
                mid_p = (p0 + p1) * 0.5
                fwd_dir = (p1 - p0).normalized()
                for sgn in (-1.0, 1.0):
                    out_dir = (side_xy * sgn * 0.86 + fwd_dir * 0.38 + Vector((0.0, 0.0, -0.32))).normalized()
                    tip_p = mid_p + out_dir * lf_len
                    mid_leaf = mid_p + out_dir * (lf_len * 0.55) + Vector((0.0, 0.0, 0.04))
                    a0 = bm.verts.new(mid_p - fwd_dir * lf_w)
                    a1 = bm.verts.new(mid_p + fwd_dir * lf_w)
                    b0 = bm.verts.new(mid_leaf - fwd_dir * (lf_w * 0.8))
                    b1 = bm.verts.new(mid_leaf + fwd_dir * (lf_w * 0.8))
                    tp = bm.verts.new(tip_p)
                    f1 = bm.faces.new((a0, a1, b1, b0))
                    f2 = bm.faces.new((b0, b1, tp))
                    f1.material_index = 1
                    f2.material_index = 1
                    f1.smooth = True
                    f2.smooth = True

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_cliff(filename: str, sx: float, sy: float, sz: float, seed: float, subdivisions: int = 3):
    """High-poly terraced coastal cliff (~5k-8k tris) with rounded grass cap."""
    reset_scene()
    mat_rock = make_textured_pbr_mat("Cliff_Ochre", get_tex_paths("cliff_strata"), tint_hex="#DCAD80", normal_strength=1.35, uv_scale=2.5)
    mat_strata = make_textured_pbr_mat("Cliff_Strata_Warm", get_tex_paths("cliff_strata"), tint_hex="#BD8456", normal_strength=1.45, uv_scale=2.0)
    mat_grass = make_pbr_mat("Cliff_Grass_Top", "#4E9434", roughness=0.78)
    obj, mesh = new_mesh_obj("Cliff", [mat_rock, mat_strata, mat_grass])
    bm = bmesh.new()
    ret = bmesh.ops.create_icosphere(bm, subdivisions=subdivisions, radius=1.0)
    for v in ret["verts"]:
        p = v.co
        n1 = math.sin(p.x * 3.1 + seed) * math.cos(p.y * 2.7 - seed * 0.5)
        n2 = math.sin(p.z * 4.3 + p.x * 2.1 + seed)
        # Terraced sedimentary strata ledges
        strata = 0.06 * math.sin(p.z * 11.0 + seed)
        disp = 0.84 + 0.18 * n1 + 0.09 * n2 + strata
        v.co.x = p.x * sx * 0.5 * disp
        v.co.y = p.y * sy * 0.5 * disp
        v.co.z = max(-0.15, (p.z + 0.72) * sz * 0.55 * disp)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True
        cz = f.calc_center_median().z
        if f.normal.z > 0.68 and cz > sz * 0.44:
            f.material_index = 2
        elif math.sin(cz * 1.4 + seed) > 0.35:
            f.material_index = 1
        else:
            f.material_index = 0
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_coastal_boulder_cluster():
    reset_scene()
    mat_rock = make_pbr_mat("Boulder_Coastal", "#B8946E", roughness=0.84)
    mat_moss = make_pbr_mat("Boulder_Grass_Moss", "#528E3A", roughness=0.78)
    obj, mesh = new_mesh_obj("CoastalBoulderCluster", [mat_rock, mat_moss])
    bm = bmesh.new()
    specs = [
        ((0.0, 0.0, 0.9), (2.2, 1.8, 1.4), 1.1),
        ((1.5, 0.8, 0.6), (1.4, 1.3, 1.0), 2.7),
        ((-1.4, 0.7, 0.5), (1.2, 1.1, 0.9), 4.3),
        ((0.4, -1.3, 0.4), (1.1, 0.9, 0.7), 6.1),
    ]
    for pos, sc, sd in specs:
        ret = bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
        for v in ret["verts"]:
            p = v.co
            d = 0.86 + 0.14 * math.sin(p.x * 3.4 + sd) * math.cos(p.y * 2.9 - sd)
            v.co = Vector((pos[0] + p.x * sc[0] * d, pos[1] + p.y * sc[1] * d, max(0.0, pos[2] + p.z * sc[2] * d)))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True
        f.material_index = 1 if (f.normal.z > 0.76 and f.calc_center_median().z > 1.2) else 0
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "coastal_boulder_cluster.glb"))


def build_beach_grass_clump():
    """24 arching 5-segment dune grass blades (>= 6 cm wide, GPU wind foliage material)."""
    reset_scene()
    mat_grass = make_pbr_mat("Beach_Grass_Foliage", "#4C9C34", roughness=0.62, double_sided=True)
    mat_tip = make_pbr_mat("Beach_Grass_Tip_Leaf", "#89B842", roughness=0.58, double_sided=True)
    obj, mesh = new_mesh_obj("BeachGrassClump", [mat_grass, mat_tip])
    bm = bmesh.new()
    for bi in range(24):
        az = (bi / 24.0) * math.tau + (bi % 3) * 0.15
        r0 = 0.08 + (bi % 4) * 0.14
        h = 0.65 + (bi % 5) * 0.12
        lean = 0.35 + (bi % 3) * 0.18
        dx, dy = math.cos(az), math.sin(az)
        sx, sy = -dy, dx
        base = Vector((dx * r0, dy * r0, 0.0))
        prev = None
        for si in range(6):
            u = si / 5.0
            w = max(0.032, 0.068 * (1.0 - 0.55 * u))  # >= 6 cm wide
            p = base + Vector((dx * lean * (u ** 1.8), dy * lean * (u ** 1.8), h * math.sin(u * math.pi * 0.65)))
            v0 = bm.verts.new(p - Vector((sx * w, sy * w, 0.0)))
            v1 = bm.verts.new(p + Vector((sx * w, sy * w, 0.0)))
            if prev is not None:
                f = bm.faces.new((prev[0], prev[1], v1, v0))
                f.material_index = 1 if si >= 4 else 0
                f.smooth = True
            prev = (v0, v1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "beach_grass_clump.glb"))


def build_hibiscus_bush():
    reset_scene()
    mat_leaf = make_pbr_mat("Hibiscus_Bush_Leaf", "#2E8428", roughness=0.56, double_sided=True)
    mat_flower = make_pbr_mat("Hibiscus_Flower_Leaf", "#F04868", roughness=0.45, double_sided=True)
    mat_stamen = make_pbr_mat("Hibiscus_Flower_Gold", "#FFD038", roughness=0.45)
    obj, mesh = new_mesh_obj("HibiscusBush", [mat_leaf, mat_flower, mat_stamen])
    bm = bmesh.new()
    for i in range(7):
        a = i * (math.tau / 7.0)
        r = 0.45 if i > 0 else 0.0
        rad = 0.55 if i == 0 else 0.38
        sph = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=rad)
        bmesh.ops.translate(bm, verts=sph["verts"], vec=(math.cos(a) * r, math.sin(a) * r, rad * 0.85))
        for f in {f for v in sph["verts"] for f in v.link_faces}:
            f.material_index = 0
            f.smooth = True
    # 9 bright hibiscus blossoms
    for i in range(9):
        a = i * (math.tau / 9.0) + 0.25
        r = 0.38 + (i % 2) * 0.22
        z = 0.62 + (i % 3) * 0.14
        pos = Vector((math.cos(a) * r, math.sin(a) * r, z))
        for pi in range(5):
            pa = pi * (math.tau / 5.0)
            add_box(bm, pos + Vector((math.cos(pa) * 0.08, math.sin(pa) * 0.08, 0.02)), (0.11, 0.09, 0.03), mat_idx=1, rot_euler=(0.25, 0.0, pa), bevel_w=0.01, segments=1)
        add_box(bm, pos + Vector((0.0, 0.0, 0.05)), (0.05, 0.05, 0.07), mat_idx=2)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "hibiscus_bush.glb"))


def build_fern_cluster():
    reset_scene()
    mat_fern = make_pbr_mat("Coastal_Fern_Leaf", "#378C2C", roughness=0.58, double_sided=True)
    obj, mesh = new_mesh_obj("FernCluster", [mat_fern])
    bm = bmesh.new()
    for fi in range(12):
        az = (fi / 12.0) * math.tau + (fi % 2) * 0.18
        f_len = 1.05 + (fi % 3) * 0.18
        dx, dy = math.cos(az), math.sin(az)
        sx, sy = -dy, dx
        prev = None
        for si in range(6):
            u = si / 5.0
            w = max(0.05, math.sin(u * math.pi) * 0.24 + 0.05 * (1.0 - u))
            p = Vector((dx * u * f_len, dy * u * f_len, 0.10 + math.sin(u * math.pi * 0.78) * 0.55 - (u ** 2.2) * 0.30))
            v0 = bm.verts.new(p - Vector((sx * w, sy * w, 0.02)))
            v1 = bm.verts.new(p + Vector((sx * w, sy * w, 0.02)))
            if prev is not None:
                f = bm.faces.new((prev[0], prev[1], v1, v0))
                f.material_index = 0
                f.smooth = True
            prev = (v0, v1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "fern_cluster.glb"))


def build_start_arch():
    """High-poly start gantry: pylons at x = +-10.2 m (zero barrier clipping!), truss, StartLamp_0..3, Arch_LED, flags."""
    reset_scene()
    mat_white = make_pbr_mat("Arch_White", "#EDF2F7", roughness=0.34, metallic=0.14)
    mat_cyan = make_pbr_mat("Arch_Cyan", "#0FB8DC", roughness=0.26, metallic=0.22)
    mat_dark = make_pbr_mat("Arch_Dark", "#1C232D", roughness=0.46, metallic=0.38)
    mat_led = make_pbr_mat("Arch_LED", "#1CEBFF", roughness=0.14, emissive_hex="#1CEBFF", emissive_strength=1.35)
    mat_lamp = make_pbr_mat("StartLamp_Mat", "#FF3B30", roughness=0.20, emissive_hex="#FF3B30", emissive_strength=1.4)
    mat_banner = make_pbr_mat("Arch_Banner_Foliage", "#12C4E8", roughness=0.45, double_sided=True)

    root = bpy.data.objects.new("StartArch_Root", None)
    bpy.context.collection.objects.link(root)

    obj, mesh = new_mesh_obj("StartArch_Frame", [mat_white, mat_cyan, mat_dark, mat_led, mat_banner], parent=root)
    bm = bmesh.new()

    # Left & right pylons cleanly outside road & barriers at x = +-10.2 m
    for sx in (-10.2, 10.2):
        add_box(bm, (sx, 0.0, 3.6), (1.05, 1.45, 7.2), mat_idx=0, bevel_w=0.06)
        add_box(bm, (sx, 0.0, 1.25), (1.28, 1.65, 2.5), mat_idx=2, bevel_w=0.06)
        add_box(bm, (sx, 0.0, 4.8), (1.14, 1.52, 0.58), mat_idx=1, bevel_w=0.04)
        # Diagonal truss braces
        for bz in (2.8, 4.2, 5.6):
            add_box(bm, (sx - math.copysign(0.65, sx), 0.0, bz), (0.14, 0.14, 1.25), mat_idx=2, rot_euler=(0.0, math.copysign(0.55, sx), 0.0))

    # Overhead truss span (21.6 m total)
    add_box(bm, (0.0, 0.0, 6.85), (21.6, 1.12, 1.40), mat_idx=0, bevel_w=0.06)
    add_box(bm, (0.0, 0.0, 6.12), (20.2, 1.18, 0.16), mat_idx=3, bevel_w=0.02)
    add_box(bm, (0.0, -0.58, 6.88), (13.2, 0.08, 0.92), mat_idx=1, bevel_w=0.02)
    add_box(bm, (0.0, 0.58, 6.88), (13.2, 0.08, 0.92), mat_idx=1, bevel_w=0.02)

    # 2 swaying coastal flags on top of pylons (Arch_Banner_Foliage -> GPU wind!)
    for sx in (-10.2, 10.2):
        add_cone(bm, (sx, 0.0, 8.3), 0.05, 0.04, 2.2, segments=10, mat_idx=2)
        add_box(bm, (sx + math.copysign(0.55, sx), 0.0, 8.85), (1.05, 0.04, 0.65), mat_idx=4, bevel_w=0.01)

    # Signal pod housings
    for lx in (-2.4, -0.8, 0.8, 2.4):
        add_box(bm, (lx, -0.62, 5.75), (0.48, 0.28, 0.48), mat_idx=2, bevel_w=0.03)

    finish_mesh(bm, mesh)

    # 4 separate StartLamp_0..3 sub-meshes for live countdown light control
    for li, lx in enumerate((-2.4, -0.8, 0.8, 2.4)):
        l_obj, l_mesh = new_mesh_obj(f"StartLamp_{li}", [mat_lamp], parent=root)
        bm_l = bmesh.new()
        add_cone(bm_l, (lx, -0.76, 5.75), 0.16, 0.16, 0.06, segments=16, mat_idx=0, rot_euler=(math.radians(90.0), 0.0, 0.0))
        finish_mesh(bm_l, l_mesh, ground_to_zero=False)

    prepare_and_export_glb(os.path.join(OUT_DIR, "start_arch.glb"))


def build_lighthouse():
    reset_scene()
    mat_white = make_pbr_mat("Lighthouse_White", "#F2F4F8", roughness=0.42)
    mat_red = make_pbr_mat("Lighthouse_Red", "#DC3B32", roughness=0.40)
    mat_dark = make_pbr_mat("Lighthouse_Roof", "#26303D", roughness=0.46, metallic=0.28)
    mat_glow = make_pbr_mat("Lighthouse_Lantern", "#FFF1B8", roughness=0.14, emissive_hex="#FFE89C", emissive_strength=2.4)
    obj, mesh = new_mesh_obj("Lighthouse", [mat_white, mat_red, mat_dark, mat_glow])
    bm = bmesh.new()
    add_cone(bm, (0, 0, 3.0), 2.85, 2.42, 6.0, segments=36, mat_idx=0)
    add_cone(bm, (0, 0, 8.5), 2.42, 2.05, 5.0, segments=36, mat_idx=1)
    add_cone(bm, (0, 0, 14.0), 2.05, 1.72, 6.0, segments=36, mat_idx=0)
    add_cone(bm, (0, 0, 18.2), 1.72, 1.55, 2.4, segments=36, mat_idx=1)
    add_cone(bm, (0, 0, 19.65), 2.25, 2.25, 0.55, segments=36, mat_idx=2)
    # Gallery railing posts + top rail segments + tower windows
    for ri in range(24):
        a = ri * (math.tau / 24.0)
        an = (ri + 1) * (math.tau / 24.0)
        add_cone(bm, (math.cos(a) * 2.10, math.sin(a) * 2.10, 20.35), 0.045, 0.045, 0.9, segments=10, mat_idx=2)
        mid_a = 0.5 * (a + an)
        add_box(bm, (math.cos(mid_a) * 2.10, math.sin(mid_a) * 2.10, 20.80), (0.58, 0.06, 0.06), mat_idx=2, rot_euler=(0, 0, mid_a + math.pi * 0.5), bevel_w=0.01)
    for wz, wr in ((5.5, 2.48), (11.5, 2.12), (16.5, 1.80)):
        add_box(bm, (0.0, -wr, wz), (0.62, 0.14, 0.92), mat_idx=2, bevel_w=0.02)
        add_box(bm, (0.0, -wr - 0.06, wz), (0.42, 0.06, 0.68), mat_idx=3)
    add_cone(bm, (0, 0, 21.0), 1.38, 1.38, 2.2, segments=36, mat_idx=3)
    add_cone(bm, (0, 0, 23.0), 1.62, 0.08, 2.1, segments=36, mat_idx=2)
    add_box(bm, (3.6, 0.0, 2.0), (4.4, 3.8, 4.0), mat_idx=0, bevel_w=0.10, segments=3)
    add_cone(bm, (3.6, 0.0, 4.9), 3.3, 0.2, 1.9, segments=4, mat_idx=1, rot_euler=(0, 0, math.pi / 4), smooth=False)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "lighthouse.glb"))


def build_umbrella(filename: str, color_a: str, color_b: str):
    reset_scene()
    mat_wood = make_pbr_mat("Umbrella_Pole", "#A87C4F", roughness=0.70)
    mat_a = make_pbr_mat("Umbrella_Canopy_Leaf_A", color_a, roughness=0.52, double_sided=True)
    mat_b = make_pbr_mat("Umbrella_Canopy_Leaf_B", color_b, roughness=0.52, double_sided=True)
    obj, mesh = new_mesh_obj("Umbrella", [mat_wood, mat_a, mat_b])
    bm = bmesh.new()
    add_cone(bm, (0, 0, 1.28), 0.048, 0.042, 2.56, segments=14, mat_idx=0)
    n_seg = 12
    apex = bm.verts.new((0.0, 0.0, 2.62))
    mid = [bm.verts.new((math.cos(i * math.tau / n_seg) * 0.92, math.sin(i * math.tau / n_seg) * 0.92, 2.40)) for i in range(n_seg)]
    rim = [bm.verts.new((math.cos(i * math.tau / n_seg) * 1.52, math.sin(i * math.tau / n_seg) * 1.52, 1.98)) for i in range(n_seg)]
    for i in range(n_seg):
        inext = (i + 1) % n_seg
        mi = 1 if (i % 2 == 0) else 2
        f1 = bm.faces.new((apex, mid[i], mid[inext]))
        f2 = bm.faces.new((mid[i], rim[i], rim[inext], mid[inext]))
        f1.material_index = mi
        f2.material_index = mi
        f1.smooth = True
        f2.smooth = True
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_lounger():
    reset_scene()
    mat_wood = make_pbr_mat("Lounger_Wood", "#C49562", roughness=0.68)
    mat_cloth = make_pbr_mat("Lounger_Cloth", "#F4F6F8", roughness=0.72)
    obj, mesh = new_mesh_obj("Lounger", [mat_wood, mat_cloth])
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 0.32), (0.78, 1.98, 0.08), mat_idx=0, bevel_w=0.015)
    add_box(bm, (0.0, 0.16, 0.40), (0.68, 1.38, 0.08), mat_idx=1, bevel_w=0.02)
    add_box(bm, (0.0, -0.68, 0.62), (0.68, 0.66, 0.08), mat_idx=1, rot_euler=(math.radians(34.0), 0, 0), bevel_w=0.02)
    for lx in (-0.32, 0.32):
        for ly in (-0.75, 0.75):
            add_box(bm, (lx, ly, 0.16), (0.06, 0.06, 0.32), mat_idx=0, bevel_w=0.01)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "lounger.glb"))


def build_pavilion():
    reset_scene()
    mat_wood = make_pbr_mat("Pavilion_Wood", "#B88A58", roughness=0.70)
    mat_roof = make_pbr_mat("Pavilion_Canopy_Leaf", "#F5F7FA", roughness=0.55)
    mat_trim = make_pbr_mat("Pavilion_Cyan", "#16B5C8", roughness=0.42)
    obj, mesh = new_mesh_obj("Pavilion", [mat_wood, mat_roof, mat_trim])
    bm = bmesh.new()
    for px in (-1.8, 1.8):
        for py in (-1.8, 1.8):
            add_box(bm, (px, py, 1.35), (0.16, 0.16, 2.7), mat_idx=0, bevel_w=0.02)
    add_box(bm, (0, 0, 2.72), (4.05, 4.05, 0.20), mat_idx=2, bevel_w=0.03)
    add_cone(bm, (0, 0, 3.35), 2.98, 0.12, 1.18, segments=4, mat_idx=1, rot_euler=(0, 0, math.pi / 4), smooth=False)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "pavilion.glb"))


def build_palm_cabana_bar():
    reset_scene()
    mat_wood = make_pbr_mat("Cabana_Wood", "#9C6E42", roughness=0.74)
    mat_thatch = make_pbr_mat("Cabana_Thatch_Leaf", "#D4B062", roughness=0.78)
    mat_counter = make_pbr_mat("Cabana_Counter", "#F0E8D8", roughness=0.45)
    mat_neon = make_pbr_mat("Cabana_Sign_Glow", "#22E0FF", roughness=0.20, emissive_hex="#22E0FF", emissive_strength=1.5)
    obj, mesh = new_mesh_obj("PalmCabanaBar", [mat_wood, mat_thatch, mat_counter, mat_neon])
    bm = bmesh.new()
    # Deck + counter
    add_box(bm, (0, 0, 0.12), (4.6, 3.4, 0.24), mat_idx=0, bevel_w=0.03)
    add_box(bm, (0, -1.2, 0.72), (4.0, 0.72, 1.05), mat_idx=0, bevel_w=0.03)
    add_box(bm, (0, -1.2, 1.28), (4.2, 0.88, 0.10), mat_idx=2, bevel_w=0.02)
    for px in (-2.0, 2.0):
        for py in (-1.4, 1.4):
            add_cone(bm, (px, py, 1.6), 0.10, 0.09, 3.0, segments=12, mat_idx=0)
    # Layered thatch roof
    add_cone(bm, (0, 0, 3.55), 3.6, 0.45, 1.45, segments=8, mat_idx=1, smooth=True)
    add_box(bm, (0, -1.55, 2.85), (2.2, 0.10, 0.28), mat_idx=3, bevel_w=0.02)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "palm_cabana_bar.glb"))


def build_lifeguard_tower():
    reset_scene()
    mat_wood = make_pbr_mat("Tower_Wood", "#C49A6C", roughness=0.74)
    mat_white = make_pbr_mat("Tower_White", "#F2F5F8", roughness=0.44)
    mat_red = make_pbr_mat("Tower_Red", "#E03830", roughness=0.38)
    mat_win = make_pbr_mat("Tower_Glass", "#265278", roughness=0.14, metallic=0.22)
    obj, mesh = new_mesh_obj("LifeguardTower", [mat_wood, mat_white, mat_red, mat_win])
    bm = bmesh.new()
    for sx in (-1.05, 1.05):
        for sy in (-1.05, 1.05):
            add_box(bm, (sx, sy, 1.35), (0.16, 0.16, 2.75), mat_idx=0, rot_euler=(sy * 0.06, -sx * 0.06, 0), bevel_w=0.02)
    add_box(bm, (0, 0, 2.65), (2.9, 2.9, 0.18), mat_idx=0, bevel_w=0.03)
    add_box(bm, (0, 0, 3.85), (2.2, 2.2, 2.2), mat_idx=1, bevel_w=0.05)
    add_box(bm, (0, 0, 4.10), (2.26, 1.5, 0.85), mat_idx=3)
    add_box(bm, (0, 0, 4.10), (1.5, 2.26, 0.85), mat_idx=3)
    add_box(bm, (0, 0, 5.15), (2.75, 2.75, 0.32), mat_idx=2, bevel_w=0.05)
    # Ramp
    add_box(bm, (0, -2.25, 1.35), (1.05, 2.8, 0.12), mat_idx=0, rot_euler=(math.radians(38.0), 0, 0), bevel_w=0.02)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "lifeguard_tower.glb"))


def build_surfboard_rack():
    reset_scene()
    mat_wood = make_pbr_mat("Rack_Wood", "#A87B4C", roughness=0.72)
    mat_b1 = make_pbr_mat("Board_Cyan", "#12C4E8", roughness=0.22, clearcoat=0.9)
    mat_b2 = make_pbr_mat("Board_Coral", "#F25848", roughness=0.22, clearcoat=0.9)
    mat_b3 = make_pbr_mat("Board_Sun", "#F5C428", roughness=0.22, clearcoat=0.9)
    obj, mesh = new_mesh_obj("SurfboardRack", [mat_wood, mat_b1, mat_b2, mat_b3])
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.06), (2.2, 0.85, 0.12), mat_idx=0, bevel_w=0.02)
    add_box(bm, (-1.0, 0, 0.65), (0.10, 0.10, 1.2), mat_idx=0, bevel_w=0.01)
    add_box(bm, (1.0, 0, 0.65), (0.10, 0.10, 1.2), mat_idx=0, bevel_w=0.01)
    add_box(bm, (0, 0, 1.15), (2.15, 0.10, 0.10), mat_idx=0, bevel_w=0.01)
    for bi, bx in enumerate((-0.62, 0.0, 0.62)):
        add_box(bm, (bx, 0.06, 1.05), (0.48, 0.07, 1.98), mat_idx=1 + bi, rot_euler=(0.14, 0.0, 0.0), bevel_w=0.03)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "surfboard_rack.glb"))


def build_beach_towel_set():
    reset_scene()
    mat_t1 = make_pbr_mat("Towel_Cyan", "#16BCE0", roughness=0.82)
    mat_t2 = make_pbr_mat("Towel_Coral", "#F06248", roughness=0.82)
    mat_ball = make_pbr_mat("Beach_Ball", "#F8CE28", roughness=0.30)
    obj, mesh = new_mesh_obj("BeachTowelSet", [mat_t1, mat_t2, mat_ball])
    bm = bmesh.new()
    add_box(bm, (-0.55, 0.0, 0.02), (0.85, 1.85, 0.035), mat_idx=0, rot_euler=(0, 0, 0.12), bevel_w=0.01)
    add_box(bm, (0.55, 0.15, 0.02), (0.85, 1.85, 0.035), mat_idx=1, rot_euler=(0, 0, -0.08), bevel_w=0.01)
    sph = bmesh.ops.create_uvsphere(bm, u_segments=16, v_segments=12, radius=0.26)
    bmesh.ops.translate(bm, verts=sph["verts"], vec=(0.0, 1.25, 0.26))
    for f in {f for v in sph["verts"] for f in v.link_faces}:
        f.material_index = 2
        f.smooth = True
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "beach_towel_set.glb"))


def build_wooden_pier():
    """28 m coastal wooden pier with pilings, crossbeams, deck planks, and mooring bollards."""
    reset_scene()
    mat_deck = make_textured_pbr_mat("Pier_Deck_Wood", get_tex_paths("wood_plank"), tint_hex="#D2A97A", normal_strength=1.25, uv_scale=3.0)
    mat_piling = make_pbr_mat("Pier_Piling_Dark", "#6B4E34", roughness=0.85)
    mat_post = make_pbr_mat("Pier_Post", "#D6B080", roughness=0.70)
    obj, mesh = new_mesh_obj("WoodenPier", [mat_deck, mat_piling, mat_post])
    bm = bmesh.new()
    # Deck planks along +X (0..28 m)
    add_box(bm, (14.0, 0.0, 2.2), (28.0, 4.6, 0.26), mat_idx=0, bevel_w=0.04)
    # 8 pairs of pilings + side mooring posts
    for pi in range(8):
        px = 1.5 + pi * 3.6
        for sy in (-2.05, 2.05):
            add_cone(bm, (px, sy, 1.15), 0.20, 0.18, 2.4, segments=12, mat_idx=1)
            add_cone(bm, (px, sy, 2.75), 0.15, 0.14, 0.95, segments=12, mat_idx=2)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "wooden_pier.glb"))


def build_sailboat():
    reset_scene()
    mat_hull = make_pbr_mat("Sailboat_Hull", "#F4F7FA", roughness=0.24, clearcoat=0.8)
    mat_stripe = make_pbr_mat("Sailboat_Cyan", "#10AEE0", roughness=0.28)
    mat_mast = make_pbr_mat("Sailboat_Mast", "#C4CCD6", roughness=0.35, metallic=0.75)
    mat_sail = make_pbr_mat("Sailboat_Sail_Leaf", "#FAFBFD", roughness=0.52, double_sided=True)
    obj, mesh = new_mesh_obj("Sailboat", [mat_hull, mat_stripe, mat_mast, mat_sail])
    bm = bmesh.new()
    # Sculpted hull
    add_box(bm, (0.0, 0.0, 0.65), (2.2, 7.6, 1.15), mat_idx=0, bevel_w=0.32, segments=3)
    add_box(bm, (0.0, 0.0, 0.95), (2.25, 7.4, 0.18), mat_idx=1, bevel_w=0.04)
    # Mast + boom
    add_cone(bm, (0.0, 0.4, 5.2), 0.09, 0.05, 8.6, segments=12, mat_idx=2)
    add_cone(bm, (0.0, -1.2, 2.1), 0.06, 0.05, 3.4, segments=10, mat_idx=2, rot_euler=(math.radians(90.0), 0, 0))
    # Main sail & jib (Sailboat_Sail_Leaf -> gentle wind sway!)
    v0 = bm.verts.new((0.0, 0.32, 2.15))
    v1 = bm.verts.new((0.28, -2.75, 2.15))
    v2 = bm.verts.new((0.0, 0.32, 9.1))
    f_main = bm.faces.new((v0, v1, v2))
    f_main.material_index = 3
    f_main.smooth = True
    j0 = bm.verts.new((0.0, 0.55, 2.15))
    j1 = bm.verts.new((-0.18, 3.4, 1.65))
    j2 = bm.verts.new((0.0, 0.45, 8.2))
    f_jib = bm.faces.new((j0, j1, j2))
    f_jib.material_index = 3
    f_jib.smooth = True
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "sailboat.glb"))


def build_yacht():
    reset_scene()
    mat_hull = make_pbr_mat("Yacht_White", "#F4F7FA", roughness=0.20, clearcoat=0.9)
    mat_navy = make_pbr_mat("Yacht_Navy", "#1A426E", roughness=0.28)
    mat_glass = make_pbr_mat("Yacht_Glass", "#12263A", roughness=0.08, metallic=0.3)
    mat_teak = make_pbr_mat("Yacht_Teak", "#B88450", roughness=0.68)
    obj, mesh = new_mesh_obj("Yacht", [mat_hull, mat_navy, mat_glass, mat_teak])
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.95), (3.8, 12.5, 1.8), mat_idx=0, bevel_w=0.45, segments=3)
    add_box(bm, (0, 0, 1.25), (3.86, 12.2, 0.35), mat_idx=1, bevel_w=0.06)
    add_box(bm, (0, -0.8, 1.92), (3.3, 10.2, 0.12), mat_idx=3, bevel_w=0.04)
    add_box(bm, (0, -0.4, 2.85), (2.9, 6.2, 1.65), mat_idx=0, bevel_w=0.22)
    add_box(bm, (0, 0.2, 3.05), (2.98, 4.8, 0.72), mat_idx=2, bevel_w=0.08)
    add_box(bm, (0, -1.1, 4.05), (2.3, 3.4, 0.75), mat_idx=0, bevel_w=0.14)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "yacht_a.glb"))


def build_buoy():
    reset_scene()
    mat_red = make_pbr_mat("Buoy_Red", "#E84234", roughness=0.35)
    mat_white = make_pbr_mat("Buoy_White", "#F4F7FA", roughness=0.35)
    mat_glow = make_pbr_mat("Buoy_Beacon", "#FFE468", roughness=0.18, emissive_hex="#FFE468", emissive_strength=2.0)
    obj, mesh = new_mesh_obj("Buoy", [mat_red, mat_white, mat_glow])
    bm = bmesh.new()
    add_cone(bm, (0, 0, 0.55), 0.75, 0.65, 1.1, segments=18, mat_idx=0)
    add_cone(bm, (0, 0, 1.35), 0.55, 0.32, 0.65, segments=18, mat_idx=1)
    add_cone(bm, (0, 0, 2.05), 0.14, 0.10, 0.85, segments=12, mat_idx=0)
    sph = bmesh.ops.create_uvsphere(bm, u_segments=12, v_segments=8, radius=0.18)
    bmesh.ops.translate(bm, verts=sph["verts"], vec=(0, 0, 2.60))
    for f in {f for v in sph["verts"] for f in v.link_faces}:
        f.material_index = 2
        f.smooth = True
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "buoy.glb"))


def build_seagull():
    """Animated coastal seagull with separate Wing_L / Wing_R child nodes for live flapping."""
    reset_scene()
    mat_white = make_pbr_mat("Seagull_White", "#F5F7FA", roughness=0.55)
    mat_tip = make_pbr_mat("Seagull_WingTip", "#3A4452", roughness=0.55)
    mat_beak = make_pbr_mat("Seagull_Beak", "#F2A828", roughness=0.45)

    root = bpy.data.objects.new("Seagull_Root", None)
    bpy.context.collection.objects.link(root)

    body_obj, body_mesh = new_mesh_obj("Seagull_Body", [mat_white, mat_beak], parent=root)
    bm = bmesh.new()
    add_box(bm, (0, 0, 0.09), (0.20, 0.62, 0.18), mat_idx=0, bevel_w=0.06)
    add_box(bm, (0, -0.36, 0.11), (0.24, 0.22, 0.04), mat_idx=0, bevel_w=0.01)
    add_cone(bm, (0, 0.38, 0.09), 0.04, 0.008, 0.16, segments=8, mat_idx=1, rot_euler=(math.radians(-90.0), 0, 0))
    finish_mesh(bm, body_mesh, ground_to_zero=False)

    for tag, sx in (("L", -1.0), ("R", 1.0)):
        w_obj, w_mesh = new_mesh_obj(f"Wing_{tag}", [mat_white, mat_tip], parent=root)
        w_obj.location = (sx * 0.09, 0.02, 0.13)
        bm_w = bmesh.new()
        add_box(bm_w, (sx * 0.34, 0.0, 0.04), (0.68, 0.26, 0.05), mat_idx=0, rot_euler=(0.0, -sx * 0.12, -sx * 0.08), bevel_w=0.015)
        add_box(bm_w, (sx * 0.82, -0.08, 0.01), (0.44, 0.20, 0.04), mat_idx=1, rot_euler=(0.0, sx * 0.12, -sx * 0.20), bevel_w=0.01)
        finish_mesh(bm_w, w_mesh, ground_to_zero=False)

    prepare_and_export_glb(os.path.join(OUT_DIR, "seagull.glb"))


def build_ferris_wheel():
    """Illuminated coastal skyline Ferris Wheel with separate Wheel_Rotor node for rotation."""
    reset_scene()
    mat_white = make_pbr_mat("Ferris_White", "#F4F7FA", roughness=0.35, metallic=0.35)
    mat_cyan = make_pbr_mat("Ferris_LED_Cyan", "#28E8FF", roughness=0.18, emissive_hex="#28E8FF", emissive_strength=3.8)
    mat_pink = make_pbr_mat("Ferris_LED_Pink", "#FF4CC8", roughness=0.18, emissive_hex="#FF4CC8", emissive_strength=3.6)
    mat_pod = make_pbr_mat("Ferris_Gondola", "#F8C832", roughness=0.30)

    root = bpy.data.objects.new("FerrisWheel_Root", None)
    bpy.context.collection.objects.link(root)

    base_obj, base_mesh = new_mesh_obj("Ferris_Base", [mat_white], parent=root)
    bm_b = bmesh.new()
    add_box(bm_b, (0.0, 0.0, 0.8), (22.0, 14.0, 1.6), mat_idx=0, bevel_w=0.15)
    for sy in (-3.2, 3.2):
        add_box(bm_b, (-7.2, sy, 14.5), (1.3, 1.3, 29.0), mat_idx=0, rot_euler=(0.0, math.radians(-22.0), 0.0), bevel_w=0.08)
        add_box(bm_b, (7.2, sy, 14.5), (1.3, 1.3, 29.0), mat_idx=0, rot_euler=(0.0, math.radians(22.0), 0.0), bevel_w=0.08)
    finish_mesh(bm_b, base_mesh, ground_to_zero=False)

    rotor_obj, rotor_mesh = new_mesh_obj("Wheel_Rotor", [mat_white, mat_cyan, mat_pink, mat_pod], parent=root)
    rotor_obj.location = (0.0, 0.0, 27.5)
    bm_r = bmesh.new()
    n_spokes = 16
    rad = 22.0
    for i in range(n_spokes):
        a = (i / n_spokes) * math.tau
        an = ((i + 1) / n_spokes) * math.tau
        mid_a = 0.5 * (a + an)
        seg_len = 2.0 * rad * math.sin(math.pi / n_spokes) + 0.35
        for sy in (-2.0, 2.0):
            add_box(bm_r, (math.cos(mid_a) * rad, sy, math.sin(mid_a) * rad), (seg_len, 0.45, 0.65), mat_idx=1 if i % 2 == 0 else 2, rot_euler=(0.0, -mid_a + math.pi * 0.5, 0.0))
            add_cone(bm_r, (math.cos(a) * rad * 0.5, sy, math.sin(a) * rad * 0.5), 0.16, 0.16, rad, segments=8, mat_idx=0, rot_euler=(0.0, -a + math.pi * 0.5, 0.0))
        add_box(bm_r, (math.cos(a) * (rad + 0.4), 0.0, math.sin(a) * (rad + 0.4)), (1.9, 2.6, 2.1), mat_idx=3, bevel_w=0.22)
    finish_mesh(bm_r, rotor_mesh, ground_to_zero=False)
    prepare_and_export_glb(os.path.join(OUT_DIR, "ferris_wheel.glb"))


def build_cruise_ship():
    """Illuminated ocean cruise liner for Coral Coast bay horizon."""
    reset_scene()
    mat_hull = make_pbr_mat("Cruise_Hull_White", "#F4F8FC", roughness=0.28, clearcoat=0.6)
    mat_navy = make_pbr_mat("Cruise_Navy", "#18385E", roughness=0.35)
    mat_win = make_pbr_mat("Cruise_Window_Glow", "#FFE6A0", roughness=0.16, emissive_hex="#FFD878", emissive_strength=3.6)
    mat_nav = make_pbr_mat("Cruise_Beacon", "#FF3838", roughness=0.20, emissive_hex="#FF3838", emissive_strength=4.0)
    obj, mesh = new_mesh_obj("CruiseShip", [mat_hull, mat_navy, mat_win, mat_nav])
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 3.2), (16.0, 74.0, 6.4), mat_idx=1, bevel_w=1.8, segments=3)
    for deck in range(4):
        dz = 7.4 + deck * 3.1
        dl = 62.0 - deck * 5.0
        dw = 15.2 - deck * 0.8
        add_box(bm, (0.0, -1.0, dz), (dw, dl, 2.7), mat_idx=0, bevel_w=0.45)
        add_box(bm, (0.0, -1.0, dz), (dw + 0.22, dl * 0.88, 0.95), mat_idx=2)
    add_box(bm, (0.0, -8.0, 22.0), (5.5, 9.0, 6.5), mat_idx=1, bevel_w=0.4)
    add_box(bm, (0.0, 18.0, 21.0), (2.2, 2.2, 6.0), mat_idx=0)
    add_box(bm, (0.0, 18.0, 24.4), (0.8, 0.8, 0.8), mat_idx=3)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "cruise_ship.glb"))


def build_grandstand():
    """Spectator grandstand with tiered seats, canopy roof & waving flags."""
    reset_scene()
    mat_conc = make_pbr_mat("Grandstand_Concrete", "#B8C0C8", roughness=0.72)
    mat_roof = make_pbr_mat("Grandstand_Roof", "#F0F4F8", roughness=0.42)
    mat_cyan = make_pbr_mat("Grandstand_Accent", "#12BCE4", roughness=0.35)
    mat_flag = make_pbr_mat("Grandstand_Banner_Foliage", "#F24C60", roughness=0.45, double_sided=True)
    obj, mesh = new_mesh_obj("Grandstand", [mat_conc, mat_roof, mat_cyan, mat_flag])
    bm = bmesh.new()
    # 5 stepped seating tiers
    for ti in range(5):
        add_box(bm, (0.0, ti * 1.15, 0.6 + ti * 0.85), (26.0, 1.35, 0.85), mat_idx=0 if ti % 2 == 0 else 2, bevel_w=0.04)
    # Canopy pillars & overhanging roof
    for px in (-12.0, -4.0, 4.0, 12.0):
        add_box(bm, (px, 5.2, 4.8), (0.55, 0.55, 9.6), mat_idx=0, bevel_w=0.05)
    add_box(bm, (0.0, 2.8, 9.4), (27.5, 8.8, 0.55), mat_idx=1, rot_euler=(math.radians(8.0), 0.0, 0.0), bevel_w=0.08)
    for fx in (-10.0, 0.0, 10.0):
        add_cone(bm, (fx, 6.2, 11.2), 0.06, 0.05, 3.2, segments=8, mat_idx=0)
        add_box(bm, (fx + 0.7, 6.2, 12.2), (1.4, 0.05, 0.8), mat_idx=3)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "grandstand.glb"))


def build_drone_cam():
    """Animated broadcast quadcopter drone with separate Rotor_0..3 child nodes."""
    reset_scene()
    mat_body = make_pbr_mat("Drone_Carbon", "#1E242E", roughness=0.35, metallic=0.45)
    mat_led = make_pbr_mat("Drone_LED_Red", "#FF2E38", roughness=0.18, emissive_hex="#FF2E38", emissive_strength=3.5)
    mat_prop = make_pbr_mat("Drone_Rotor", "#C4D0DC", roughness=0.28, metallic=0.72)

    root = bpy.data.objects.new("Drone_Root", None)
    bpy.context.collection.objects.link(root)

    body_obj, body_mesh = new_mesh_obj("Drone_Body", [mat_body, mat_led], parent=root)
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 0.22), (0.65, 0.75, 0.22), mat_idx=0, bevel_w=0.05)
    add_box(bm, (0.0, 0.36, 0.08), (0.20, 0.24, 0.16), mat_idx=0, bevel_w=0.03)
    add_box(bm, (0.0, 0.48, 0.08), (0.09, 0.04, 0.09), mat_idx=1)
    offsets = [(-0.75, 0.65), (0.75, 0.65), (-0.75, -0.65), (0.75, -0.65)]
    for ox, oy in offsets:
        add_box(bm, (ox * 0.5, oy * 0.5, 0.26), (math.hypot(ox, oy), 0.10, 0.08), mat_idx=0, rot_euler=(0.0, 0.0, math.atan2(oy, ox)))
    finish_mesh(bm, body_mesh, ground_to_zero=False)

    for ri, (ox, oy) in enumerate(offsets):
        r_obj, r_mesh = new_mesh_obj(f"Rotor_{ri}", [mat_prop], parent=root)
        r_obj.location = (ox, oy, 0.36)
        bm_r = bmesh.new()
        add_box(bm_r, (0.0, 0.0, 0.0), (0.95, 0.09, 0.025), mat_idx=0, bevel_w=0.005)
        add_box(bm_r, (0.0, 0.0, 0.0), (0.09, 0.95, 0.025), mat_idx=0, bevel_w=0.005)
        finish_mesh(bm_r, r_mesh, ground_to_zero=False)

    prepare_and_export_glb(os.path.join(OUT_DIR, "drone_cam.glb"))


def build_coastal_house(filename: str, w: float, d: float, h: float, roof_hex: str):
    reset_scene()
    mat_wall = make_pbr_mat("House_Stucco", "#F4EEE3", roughness=0.72)
    mat_roof = make_pbr_mat("House_Roof", roof_hex, roughness=0.58)
    mat_win = make_pbr_mat("House_Window", "#295276", roughness=0.16, metallic=0.22)
    mat_trim = make_pbr_mat("House_Trim", "#FFFFFF", roughness=0.55)
    obj, mesh = new_mesh_obj("CoastalHouse", [mat_wall, mat_roof, mat_win, mat_trim])
    bm = bmesh.new()
    add_box(bm, (0, 0, h * 0.5), (w, d, h), mat_idx=0, bevel_w=0.12)
    add_box(bm, (0, 0, h + 0.38), (w + 0.55, d + 0.55, 0.78), mat_idx=1, bevel_w=0.10)
    floors = max(1, int(h // 3.0))
    for fl in range(floors):
        wz = 1.65 + fl * 2.85
        for wx in (-w * 0.28, 0.0, w * 0.28):
            add_box(bm, (wx, d * 0.505, wz), (1.15, 0.10, 1.35), mat_idx=2, bevel_w=0.02)
            add_box(bm, (wx, -d * 0.505, wz), (1.15, 0.10, 1.35), mat_idx=2, bevel_w=0.02)
            add_box(bm, (wx, d * 0.515, wz - 0.72), (1.32, 0.16, 0.12), mat_idx=3, bevel_w=0.02)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_chevron_sign():
    reset_scene()
    mat_post = make_pbr_mat("Chevron_Post", "#6E7782", roughness=0.50, metallic=0.48)
    mat_orange = make_pbr_mat("Chevron_Orange", "#EC7E22", roughness=0.35)
    mat_white = make_pbr_mat("Chevron_White", "#F4F6F8", roughness=0.32)
    mat_black = make_pbr_mat("Chevron_Arrow", "#171A1F", roughness=0.42)
    obj, mesh = new_mesh_obj("ChevronSign", [mat_post, mat_orange, mat_white, mat_black])
    bm = bmesh.new()
    add_box(bm, (0.0, 0.0, 0.75), (0.11, 0.11, 1.50), mat_idx=0, bevel_w=0.015)
    add_box(bm, (0.0, 0.0, 1.68), (1.28, 0.09, 1.04), mat_idx=1, bevel_w=0.02)
    add_box(bm, (0.0, -0.05, 1.68), (1.10, 0.02, 0.86), mat_idx=2)
    add_box(bm, (0.0, 0.05, 1.68), (1.10, 0.02, 0.86), mat_idx=2)
    add_box(bm, (0.02, -0.068, 1.84), (0.56, 0.02, 0.16), mat_idx=3, rot_euler=(0.0, math.radians(32.0), 0.0))
    add_box(bm, (0.02, -0.068, 1.52), (0.56, 0.02, 0.16), mat_idx=3, rot_euler=(0.0, math.radians(-32.0), 0.0))
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "chevron_sign.glb"))


def build_streetlamp():
    reset_scene()
    mat_metal = make_pbr_mat("Lamp_Metal", "#7A838E", roughness=0.35, metallic=0.68)
    mat_glow = make_pbr_mat("Lamp_Head", "#FFF7DC", roughness=0.18, emissive_hex="#FFF0C4", emissive_strength=1.5)
    obj, mesh = new_mesh_obj("Streetlamp", [mat_metal, mat_glow])
    bm = bmesh.new()
    add_cone(bm, (0, 0, 3.0), 0.14, 0.08, 6.0, segments=14, mat_idx=0)
    add_box(bm, (0.95, 0.0, 6.18), (1.95, 0.10, 0.10), mat_idx=0, rot_euler=(0.0, math.radians(-10.0), 0.0), bevel_w=0.02)
    add_box(bm, (1.88, 0.0, 6.32), (0.52, 0.26, 0.12), mat_idx=0, bevel_w=0.02)
    add_box(bm, (1.88, 0.0, 6.24), (0.40, 0.20, 0.04), mat_idx=1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "streetlamp.glb"))


def build_shrub_flower():
    build_hibiscus_bush()
    # Also export as shrub_flower.glb for backwards compatibility
    prepare_and_export_glb(os.path.join(OUT_DIR, "shrub_flower.glb"))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_palm("palm_a.glb", height=9.6, bend_x=1.55, frond_count=18)
    build_palm("palm_b.glb", height=7.6, bend_x=-1.20, frond_count=16)
    build_palm("palm_c.glb", height=11.4, bend_x=0.85, frond_count=20)
    build_cliff("cliff_a.glb", sx=13.0, sy=10.0, sz=9.0, seed=1.4, subdivisions=4)
    build_cliff("cliff_b.glb", sx=18.5, sy=12.5, sz=11.5, seed=4.2, subdivisions=4)
    build_cliff("cliff_c.glb", sx=15.0, sy=11.0, sz=13.5, seed=9.1, subdivisions=4)
    build_cliff("rock_islet.glb", sx=9.0, sy=7.5, sz=6.0, seed=7.3, subdivisions=4)
    build_coastal_boulder_cluster()
    build_beach_grass_clump()
    build_hibiscus_bush()
    build_shrub_flower()
    build_fern_cluster()
    build_start_arch()
    build_lighthouse()
    build_coastal_house("coastal_house_a.glb", w=9.2, d=7.6, h=8.6, roof_hex="#C85B38")
    build_coastal_house("coastal_house_b.glb", w=11.8, d=8.6, h=11.8, roof_hex="#3A7CA5")
    build_palm_cabana_bar()
    build_lifeguard_tower()
    build_umbrella("umbrella_a.glb", "#E03E36", "#F7C839")
    build_umbrella("umbrella_b.glb", "#15B8D0", "#F4F6F8")
    build_lounger()
    build_pavilion()
    build_surfboard_rack()
    build_beach_towel_set()
    build_wooden_pier()
    build_sailboat()
    build_yacht()
    build_buoy()
    build_seagull()
    build_ferris_wheel()
    build_cruise_ship()
    build_grandstand()
    build_drone_cam()
    build_chevron_sign()
    build_streetlamp()
    print(f"Generated 35 high-poly Beach & Ocean props in {OUT_DIR}")


if __name__ == "__main__":
    main()
