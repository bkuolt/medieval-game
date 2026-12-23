"""High-Poly Soft Comic-PBR Blender 5.x generator for Bay Bridge Metro city/harbor props
-> games/3d-racer/assets/models/city/*.glb.

Props:
  - suspension_bridge.glb
  - skyscraper_a.glb / skyscraper_b.glb / skyscraper_c.glb
  - highway_gantry.glb
  - city_tree.glb
  - container_crane.glb
  - ferry_boat.glb
  - start_arch.glb
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "models", "city")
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


def build_suspension_bridge():
    """Monumental harbor suspension bridge (~240 m span) for Bay Bridge Metro backdrop."""
    reset_scene()
    mat_steel = make_pbr_mat("Bridge_Steel_Silver", "#D0D8E2", roughness=0.38, metallic=0.72)
    mat_deck = make_pbr_mat("Bridge_Deck_Concrete", "#646C76", roughness=0.78)
    mat_cable = make_pbr_mat("Bridge_Cable", "#8E98A6", roughness=0.34, metallic=0.80)
    mat_led = make_pbr_mat("Bridge_Beacon_LED", "#FFB840", roughness=0.18, emissive_hex="#FFA828", emissive_strength=3.6)
    obj, mesh = new_mesh_obj("SuspensionBridge", [mat_steel, mat_deck, mat_cable, mat_led])
    bm = bmesh.new()

    span = 260.0
    deck_z = 22.0
    tower_h = 84.0
    # Deck + side girders
    add_box(bm, (0.0, 0.0, deck_z), (span, 18.0, 2.2), mat_idx=1, bevel_w=0.18)
    for sy in (-8.6, 8.6):
        add_box(bm, (0.0, sy, deck_z + 1.4), (span, 0.9, 2.6), mat_idx=0, bevel_w=0.08)

    # 2 monumental H-towers
    for tx in (-72.0, 72.0):
        for sy in (-9.5, 9.5):
            add_box(bm, (tx, sy, tower_h * 0.5), (4.8, 4.4, tower_h), mat_idx=0, bevel_w=0.22)
            # Beacon at tower top
            add_box(bm, (tx, sy, tower_h + 1.4), (1.4, 1.4, 2.0), mat_idx=3, bevel_w=0.1)
        for cz in (12.0, 36.0, 56.0, 76.0):
            add_box(bm, (tx, 0.0, cz), (3.4, 16.5, 3.2), mat_idx=0, bevel_w=0.12)

    # Catenary main cables + vertical suspenders
    n_seg = 26
    for sy in (-9.0, 9.0):
        for i in range(n_seg):
            u0 = i / n_seg
            u1 = (i + 1) / n_seg
            x0 = -span * 0.5 + u0 * span
            x1 = -span * 0.5 + u1 * span

            def cable_z(x):
                ax = abs(x)
                if ax <= 72.0:
                    t = ax / 72.0
                    return deck_z + 7.0 + (tower_h - deck_z - 9.0) * (t * t)
                t = (ax - 72.0) / (span * 0.5 - 72.0)
                return tower_h - 2.0 - (tower_h - deck_z - 4.0) * (t ** 1.15)

            z0, z1 = cable_z(x0), cable_z(x1)
            mx, mz = 0.5 * (x0 + x1), 0.5 * (z0 + z1)
            ln = math.hypot(x1 - x0, z1 - z0)
            pitch = -math.atan2(z1 - z0, x1 - x0)
            add_box(bm, (mx, sy, mz), (ln + 0.5, 0.72, 0.72), mat_idx=2, rot_euler=(0.0, pitch, 0.0))
            if i % 2 == 1 and abs(mx) < span * 0.46:
                sus_h = max(1.0, mz - deck_z)
                add_cone(bm, (mx, sy, deck_z + sus_h * 0.5), 0.16, 0.16, sus_h, segments=8, mat_idx=2)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "suspension_bridge.glb"))


def build_skyscraper(filename: str, w: float, d: float, h: float, glass_hex: str, glow_hex: str, tiers: int = 2):
    """High-rise waterfront glass/concrete skyscraper with glowing night windows & rooftop spire."""
    reset_scene()
    mat_frame = make_pbr_mat("Skyscraper_Concrete", "#8C96A4", roughness=0.58, metallic=0.22)
    mat_glass = make_pbr_mat("Skyscraper_Glass", glass_hex, roughness=0.08, metallic=0.68, clearcoat=0.8)
    mat_win = make_pbr_mat("Skyscraper_Window_Glow", glow_hex, roughness=0.16, emissive_hex=glow_hex, emissive_strength=3.8)
    mat_beacon = make_pbr_mat("Skyscraper_Beacon", "#FF3038", roughness=0.20, emissive_hex="#FF3038", emissive_strength=4.2)
    obj, mesh = new_mesh_obj("Skyscraper", [mat_frame, mat_glass, mat_win, mat_beacon])
    bm = bmesh.new()

    cur_z = 0.0
    cur_w, cur_d = w, d
    tier_h = h / tiers
    for ti in range(tiers):
        add_box(bm, (0.0, 0.0, cur_z + tier_h * 0.5), (cur_w, cur_d, tier_h), mat_idx=1, bevel_w=0.25)
        # Corner concrete mullions
        for sx in (-1.0, 1.0):
            for sy in (-1.0, 1.0):
                add_box(bm, (sx * cur_w * 0.5, sy * cur_d * 0.5, cur_z + tier_h * 0.5), (1.1, 1.1, tier_h), mat_idx=0, bevel_w=0.12)
        # Horizontal floor bands + intermittent illuminated office strips
        n_bands = max(3, int(tier_h // 5.5))
        for bi in range(n_bands):
            bz = cur_z + 2.8 + bi * (tier_h - 4.0) / max(1, n_bands - 1)
            add_box(bm, (0.0, 0.0, bz), (cur_w + 0.35, cur_d + 0.35, 0.65), mat_idx=0)
            if (bi + ti) % 2 == 0:
                add_box(bm, (0.0, 0.0, bz + 1.5), (cur_w + 0.14, cur_d * 0.72, 1.45), mat_idx=2)
                add_box(bm, (0.0, 0.0, bz + 1.5), (cur_w * 0.72, cur_d + 0.14, 1.45), mat_idx=2)
        cur_z += tier_h
        cur_w *= 0.80
        cur_d *= 0.80

    # Rooftop mechanical penthouse & aviation spire
    add_box(bm, (0.0, 0.0, cur_z + 2.0), (cur_w * 0.55, cur_d * 0.55, 4.0), mat_idx=0, bevel_w=0.15)
    add_cone(bm, (0.0, 0.0, cur_z + 10.5), 0.35, 0.08, 14.0, segments=10, mat_idx=0)
    add_box(bm, (0.0, 0.0, cur_z + 17.6), (0.65, 0.65, 0.65), mat_idx=3)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_highway_gantry():
    """Green overhead highway gantry sign cleanly spanning wide city road (pylons at x = +-11.2 m)."""
    reset_scene()
    mat_steel = make_pbr_mat("Gantry_Steel", "#8A94A0", roughness=0.40, metallic=0.72)
    mat_green = make_pbr_mat("Gantry_Sign_Green", "#0D7A4C", roughness=0.38)
    mat_border = make_pbr_mat("Gantry_Sign_White", "#F4F7FA", roughness=0.35)
    mat_led = make_pbr_mat("Gantry_LED", "#7CFFF0", roughness=0.16, emissive_hex="#7CFFF0", emissive_strength=2.0)
    obj, mesh = new_mesh_obj("HighwayGantry", [mat_steel, mat_green, mat_border, mat_led])
    bm = bmesh.new()

    for sx in (-11.2, 11.2):
        add_cone(bm, (sx, 0.0, 3.8), 0.38, 0.32, 7.6, segments=14, mat_idx=0)
        add_box(bm, (sx, 0.0, 0.45), (1.1, 1.1, 0.9), mat_idx=0, bevel_w=0.06)
    add_box(bm, (0.0, 0.0, 7.4), (23.4, 0.72, 0.68), mat_idx=0, bevel_w=0.05)
    add_box(bm, (0.0, 0.0, 6.85), (23.4, 0.72, 0.32), mat_idx=0, bevel_w=0.04)
    # 2 green highway overhead signs
    for px in (-4.4, 4.4):
        add_box(bm, (px, -0.45, 7.2), (6.6, 0.16, 2.35), mat_idx=1, bevel_w=0.04)
        add_box(bm, (px, -0.54, 7.2), (6.2, 0.04, 1.98), mat_idx=2)
        add_box(bm, (px, -0.56, 7.2), (5.9, 0.04, 1.72), mat_idx=1)
        add_box(bm, (px, -0.59, 7.55), (4.2, 0.04, 0.32), mat_idx=2)
        add_box(bm, (px, -0.59, 6.85), (2.8, 0.04, 0.24), mat_idx=3)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "highway_gantry.glb"))


def build_city_tree():
    """Boulevard urban tree with textured bark, branching boughs & 44 curved alpha-MASK leaf cards."""
    reset_scene()
    mat_bark = make_textured_pbr_mat("City_Bark", get_tex_paths("bark_pine"), uv_scale=2.0)
    mat_leaf = make_textured_pbr_mat(
        "City_Tree_Leaf",
        get_tex_paths("leaf_card"),
        normal_strength=0.95,
        uv_scale=1.0,
        double_sided=True,
        alpha_mask_cutoff=0.45,
    )
    mat_planter = make_pbr_mat("City_Planter", "#7A828C", roughness=0.80)
    obj, mesh = new_mesh_obj("CityTree", [mat_bark, mat_leaf, mat_planter])
    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # Planter curb & flared trunk + 5 angled secondary branches
    add_box(bm, (0.0, 0.0, 0.25), (1.8, 1.8, 0.50), mat_idx=2, bevel_w=0.06)
    add_cone(bm, (0.0, 0.0, 2.2), 0.30, 0.14, 4.1, segments=12, mat_idx=0)
    branches = [
        ((0.0, 0.0, 3.6), (0.95, 0.35, 5.15)),
        ((0.0, 0.0, 3.5), (-0.90, 0.55, 4.95)),
        ((0.0, 0.0, 3.7), (0.30, -1.05, 5.20)),
        ((0.0, 0.0, 3.8), (-0.35, 0.95, 5.45)),
        ((0.0, 0.0, 4.0), (0.05, 0.05, 6.20)),
    ]
    for p0, p1 in branches:
        v0, v1 = Vector(p0), Vector(p1)
        d = v1 - v0
        mid = (v0 + v1) * 0.5
        quat = Vector((0.0, 0.0, 1.0)).rotation_difference(d.normalized())
        ret = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=True, segments=8, radius1=0.11, radius2=0.045, depth=d.length
        )
        m = Matrix.Translation(mid) @ quat.to_matrix().to_4x4()
        bmesh.ops.transform(bm, matrix=m, verts=ret["verts"])
        for f in {f for v in ret["verts"] for f in v.link_faces}:
            f.material_index = 0
            f.smooth = True

    def add_curved_leaf_card(origin: Vector, yaw: float, pitch: float, roll: float, width: float, length: float):
        rot = (
            Matrix.Rotation(yaw, 4, "Z")
            @ Matrix.Rotation(pitch, 4, "X")
            @ Matrix.Rotation(roll, 4, "Y")
        )
        cols = (-0.5, 0.0, 0.5)
        rows = (0.0, 0.52, 1.0)
        grid = []
        for ry in rows:
            row_v = []
            for cx in cols:
                arch_z = 0.24 * width * (1.0 - (cx * 2.0) ** 2) - 0.16 * length * (ry ** 2)
                local = Vector((cx * width, ry * length, arch_z))
                world = origin + (rot @ local)
                row_v.append((bm.verts.new(world), (cx + 0.5, ry)))
            grid.append(row_v)
        for r in range(2):
            for c in range(2):
                v00, uv00 = grid[r][c]
                v10, uv10 = grid[r][c + 1]
                v11, uv11 = grid[r + 1][c + 1]
                v01, uv01 = grid[r + 1][c]
                f = bm.faces.new((v00, v10, v11, v01))
                f.material_index = 1
                f.smooth = True
                for lp, uv in zip(f.loops, (uv00, uv10, uv11, uv01)):
                    lp[uv_layer].uv = uv

    card_anchors = [
        (0.0, 0.0, 5.75, 1.05),
        (0.95, 0.35, 5.05, 0.95),
        (-0.90, 0.55, 4.85, 0.95),
        (0.30, -1.05, 5.10, 0.95),
        (-0.35, 0.95, 5.30, 0.95),
        (0.05, 0.05, 6.45, 0.82),
        (0.60, -0.45, 4.45, 0.88),
        (-0.62, -0.48, 4.55, 0.88),
    ]
    for ai, (ax, ay, az, sc) in enumerate(card_anchors):
        origin = Vector((ax, ay, az))
        count = 6 if ai < 5 else 4
        for ci in range(count):
            yaw = (ci / count) * 2.0 * math.pi + ai * 0.73
            pitch = -0.35 + 0.52 * ((ci + ai) % 3) / 2.0
            roll = 0.25 * math.sin(ai * 1.9 + ci * 2.1)
            add_curved_leaf_card(origin, yaw, pitch, roll, 1.75 * sc, 1.95 * sc)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "city_tree.glb"))


def build_container_crane():
    """Tall port gantry crane silhouette for harbor bay skyline."""
    reset_scene()
    mat_red = make_pbr_mat("Crane_Red", "#DC4A2E", roughness=0.45, metallic=0.35)
    mat_white = make_pbr_mat("Crane_White", "#ECEFF4", roughness=0.46)
    mat_cab = make_pbr_mat("Crane_Beacon", "#FFC842", roughness=0.22, emissive_hex="#FFB828", emissive_strength=2.5)
    obj, mesh = new_mesh_obj("ContainerCrane", [mat_red, mat_white, mat_cab])
    bm = bmesh.new()

    for sx in (-6.5, 6.5):
        for sy in (-4.8, 4.8):
            add_box(bm, (sx, sy, 14.0), (1.1, 1.1, 28.0), mat_idx=0, bevel_w=0.06)
        add_box(bm, (sx, 0.0, 12.0), (1.0, 9.6, 1.0), mat_idx=0)
        add_box(bm, (sx, 0.0, 26.0), (1.0, 9.6, 1.0), mat_idx=0)
    add_box(bm, (0.0, 0.0, 26.0), (14.5, 1.2, 1.4), mat_idx=0)
    # Cantilevered harbor boom
    add_box(bm, (10.0, 0.0, 29.0), (42.0, 2.6, 1.8), mat_idx=1, bevel_w=0.08)
    add_box(bm, (-2.0, 0.0, 38.0), (2.0, 9.2, 16.0), mat_idx=0, bevel_w=0.08)
    add_box(bm, (18.0, 0.0, 26.5), (3.2, 2.6, 2.2), mat_idx=2, bevel_w=0.06)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "container_crane.glb"))


def build_ferry_boat():
    """Animated harbor commuter ferry with glowing passenger deck windows & nav lights."""
    reset_scene()
    mat_hull = make_pbr_mat("Ferry_Hull_White", "#F4F7FA", roughness=0.28, clearcoat=0.6)
    mat_stripe = make_pbr_mat("Ferry_Navy", "#1A4A7C", roughness=0.34)
    mat_win = make_pbr_mat("Ferry_Window_Glow", "#FFE6A0", roughness=0.18, emissive_hex="#FFD678", emissive_strength=2.6)
    mat_nav_g = make_pbr_mat("Ferry_Nav_Green", "#20FF68", roughness=0.18, emissive_hex="#20FF68", emissive_strength=3.2)
    mat_nav_r = make_pbr_mat("Ferry_Nav_Red", "#FF2E38", roughness=0.18, emissive_hex="#FF2E38", emissive_strength=3.2)
    obj, mesh = new_mesh_obj("FerryBoat", [mat_hull, mat_stripe, mat_win, mat_nav_g, mat_nav_r])
    bm = bmesh.new()

    add_box(bm, (0.0, 0.0, 1.5), (7.6, 26.0, 2.8), mat_idx=0, bevel_w=0.65, segments=3)
    add_box(bm, (0.0, 0.0, 2.1), (7.7, 25.4, 0.65), mat_idx=1, bevel_w=0.08)
    add_box(bm, (0.0, 0.0, 4.4), (6.4, 18.0, 2.8), mat_idx=0, bevel_w=0.25)
    add_box(bm, (0.0, 0.0, 4.5), (6.52, 15.6, 1.25), mat_idx=2)
    add_box(bm, (0.0, 2.2, 6.7), (4.6, 8.2, 1.9), mat_idx=0, bevel_w=0.20)
    add_box(bm, (0.0, 4.0, 6.9), (4.72, 3.8, 0.9), mat_idx=2)
    add_box(bm, (3.4, 4.2, 7.6), (0.38, 0.38, 0.38), mat_idx=3)
    add_box(bm, (-3.4, 4.2, 7.6), (0.38, 0.38, 0.38), mat_idx=4)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "ferry_boat.glb"))


def build_city_start_arch():
    """Metro start gantry (pylons at x = +-11.2 m, StartLamp_0..3, neon cyan/amber accents)."""
    reset_scene()
    mat_steel = make_pbr_mat("Arch_MetroSteel", "#283242", roughness=0.38, metallic=0.68)
    mat_white = make_pbr_mat("Arch_MetroWhite", "#F2F5FA", roughness=0.32, metallic=0.12)
    mat_cyan = make_pbr_mat("Arch_MetroCyan", "#0CC8F2", roughness=0.24, metallic=0.20)
    mat_led = make_pbr_mat("Arch_LED", "#1CEBFF", roughness=0.14, emissive_hex="#1CEBFF", emissive_strength=2.2)
    mat_lamp = make_pbr_mat("StartLamp_Mat", "#FF3B30", roughness=0.20, emissive_hex="#FF3B30", emissive_strength=1.6)
    mat_banner = make_pbr_mat("Arch_Banner_Foliage", "#FF4A8C", roughness=0.45, double_sided=True)

    root = bpy.data.objects.new("StartArch_Root", None)
    bpy.context.collection.objects.link(root)
    obj, mesh = new_mesh_obj("StartArch_Frame", [mat_steel, mat_white, mat_cyan, mat_led, mat_banner], parent=root)
    bm = bmesh.new()
    for sx in (-11.2, 11.2):
        add_box(bm, (sx, 0.0, 3.9), (1.15, 1.55, 7.8), mat_idx=0, bevel_w=0.06)
        add_box(bm, (sx, 0.0, 5.2), (1.22, 1.62, 0.62), mat_idx=2, bevel_w=0.04)
        add_cone(bm, (sx, 0.0, 8.9), 0.06, 0.04, 2.4, segments=10, mat_idx=0)
        add_box(bm, (sx + math.copysign(0.6, sx), 0.0, 9.4), (1.15, 0.04, 0.68), mat_idx=4, bevel_w=0.01)
    add_box(bm, (0.0, 0.0, 7.35), (23.6, 1.24, 1.48), mat_idx=1, bevel_w=0.06)
    add_box(bm, (0.0, 0.0, 6.56), (22.2, 1.28, 0.18), mat_idx=3, bevel_w=0.02)
    add_box(bm, (0.0, -0.64, 7.38), (14.4, 0.08, 0.96), mat_idx=2, bevel_w=0.02)
    for lx in (-2.4, -0.8, 0.8, 2.4):
        add_box(bm, (lx, -0.68, 6.15), (0.48, 0.28, 0.48), mat_idx=0, bevel_w=0.03)
    finish_mesh(bm, mesh)
    for li, lx in enumerate((-2.4, -0.8, 0.8, 2.4)):
        l_obj, l_mesh = new_mesh_obj(f"StartLamp_{li}", [mat_lamp], parent=root)
        bm_l = bmesh.new()
        add_cone(bm_l, (lx, -0.82, 6.15), 0.16, 0.16, 0.06, segments=16, mat_idx=0, rot_euler=(math.radians(90.0), 0.0, 0.0))
        finish_mesh(bm_l, l_mesh, ground_to_zero=False)
    prepare_and_export_glb(os.path.join(OUT_DIR, "start_arch.glb"))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    if "--only-tree" in sys.argv:
        build_city_tree()
        print("Rebuilt city_tree.glb with alpha-MASK foliage cards.")
        return
    build_suspension_bridge()
    build_skyscraper("skyscraper_a.glb", w=24.0, d=20.0, h=96.0, glass_hex="#285078", glow_hex="#FFE2A8", tiers=3)
    build_skyscraper("skyscraper_b.glb", w=30.0, d=22.0, h=72.0, glass_hex="#204260", glow_hex="#7CEAFF", tiers=2)
    build_skyscraper("skyscraper_c.glb", w=20.0, d=20.0, h=124.0, glass_hex="#305A84", glow_hex="#FFB8E4", tiers=4)
    build_highway_gantry()
    build_city_tree()
    build_container_crane()
    build_ferry_boat()
    build_city_start_arch()
    print(f"Generated 9 high-poly Bay Bridge Metro City props in {OUT_DIR}")


if __name__ == "__main__":
    main()
