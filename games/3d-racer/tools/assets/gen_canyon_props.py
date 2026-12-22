"""High-Poly Soft Comic-PBR Blender 5.0.1 generator for Red Rock Canyon biome props
-> games/3d-racer/assets/models/canyon/*.glb.
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
OUT_DIR = os.path.join(GAME_DIR, "assets", "models", "canyon")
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


def build_rock_arch():
    """Hero sandstone rock arch (~7k tris): 22 m clear width x 14 m height over the track!"""
    reset_scene()
    mat_red = make_textured_pbr_mat("Canyon_Sandstone_Red", get_tex_paths("cliff_strata"), tint_hex="#DC6842", normal_strength=1.45, uv_scale=3.0)
    mat_ochre = make_textured_pbr_mat("Canyon_Sandstone_Ochre", get_tex_paths("cliff_strata"), tint_hex="#EE9D62", normal_strength=1.35, uv_scale=2.5)
    obj, mesh = new_mesh_obj("RockArch", [mat_red, mat_ochre])
    bm = bmesh.new()

    n_arc = 28
    n_prof = 20
    rings = []
    # Arch spans X in [-15, +15] (clear inner width >= 22 m, inner height >= 14.2 m)
    for ai in range(n_arc + 1):
        t = ai / n_arc
        ang = math.pi * t  # 0 (right base) -> pi (left base)
        cx = math.cos(ang) * 14.8
        cz = math.sin(ang) * 17.5
        # Tangential frame
        tx = -math.sin(ang) * 14.8
        tz = math.cos(ang) * 17.5
        t_len = math.hypot(tx, tz)
        nx, nz = tz / t_len, -tx / t_len  # Outward radial normal

        # Thicker abutments at bases, sculpted bridge span at top
        base_thick = 1.0 + 0.55 * (abs(math.cos(ang)) ** 2.2)
        rx = 2.95 * base_thick
        ry = 3.45 * base_thick
        ring = []
        for pi in range(n_prof):
            pa = (pi / n_prof) * math.tau
            strata = 1.0 + 0.12 * math.sin(cz * 1.1 + pa * 2.0) + 0.08 * math.cos(ang * 7.0 + pa * 3.0)
            lx = math.cos(pa) * rx * strata
            ly = math.sin(pa) * ry * strata
            px = cx + nx * lx
            pz = max(0.0, cz + nz * lx)
            ring.append(bm.verts.new((px, ly, pz)))
        rings.append(ring)

    for ai in range(n_arc):
        r0, r1 = rings[ai], rings[ai + 1]
        for pi in range(n_prof):
            pn = (pi + 1) % n_prof
            f = bm.faces.new((r0[pi], r0[pn], r1[pn], r1[pi]))
            f.smooth = True
            cz = f.calc_center_median().z
            f.material_index = 1 if (math.sin(cz * 0.85) > 0.25) else 0

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(mesh)
    bm.free()
    sub = obj.modifiers.new(name="Subsurf", type="SUBSURF")
    sub.levels = 1
    sub.render_levels = 1
    deps = bpy.context.evaluated_depsgraph_get()
    eval_obj = obj.evaluated_get(deps)
    smesh = bpy.data.meshes.new_from_object(eval_obj, preserve_all_data_layers=True, depsgraph=deps)
    old_m = obj.data
    obj.modifiers.clear()
    obj.data = smesh
    bpy.data.meshes.remove(old_m)
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-5:
        for v in obj.data.vertices:
            v.co.z -= min_z
    obj.data.update()
    prepare_and_export_glb(os.path.join(OUT_DIR, "rock_arch.glb"))


def build_mesa(filename: str, sx: float, sy: float, sz: float, seed: float):
    """Terraced red sandstone mesa / canyon cliff."""
    reset_scene()
    mat_red = make_textured_pbr_mat("Mesa_RedRock", get_tex_paths("cliff_strata"), tint_hex="#D4603C", normal_strength=1.45, uv_scale=2.5)
    mat_band = make_textured_pbr_mat("Mesa_OchreBand", get_tex_paths("cliff_strata"), tint_hex="#F09D60", normal_strength=1.35, uv_scale=2.0)
    mat_top = make_pbr_mat("Mesa_Cap", "#A64426", roughness=0.88)
    obj, mesh = new_mesh_obj("Mesa", [mat_red, mat_band, mat_top])
    bm = bmesh.new()
    ret = bmesh.ops.create_icosphere(bm, subdivisions=4, radius=1.0)
    for v in ret["verts"]:
        p = v.co
        # Flat-topped mesa silhouette with terraced horizontal strata
        z_norm = max(0.0, min(1.0, (p.z + 0.72) / 1.55))
        step_z = z_norm - 0.05 * math.sin(z_norm * math.pi * 8.0)
        taper = 1.0 - 0.35 * (z_norm ** 1.4)
        crag = 0.86 + 0.16 * math.sin(math.atan2(p.y, p.x) * 5.0 + seed) * math.cos(z_norm * 4.0 + seed)
        v.co.x = p.x * sx * 0.5 * taper * crag
        v.co.y = p.y * sy * 0.5 * taper * crag
        v.co.z = step_z * sz
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    for f in bm.faces:
        f.smooth = True
        cz = f.calc_center_median().z
        if f.normal.z > 0.72 and cz > sz * 0.75:
            f.material_index = 2
        elif math.sin(cz * 0.75 + seed) > 0.25:
            f.material_index = 1
        else:
            f.material_index = 0
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_saguaro(filename: str, height: float, arm_count: int):
    """24-seg ribbed Saguaro cactus with arms and crown blossoms."""
    reset_scene()
    mat_cactus = make_pbr_mat("Saguaro_Green", "#3D7E38", roughness=0.68)
    mat_flower = make_pbr_mat("Saguaro_Flower_Leaf", "#FFF2B2", roughness=0.45)
    obj, mesh = new_mesh_obj("Saguaro", [mat_cactus, mat_flower])
    bm = bmesh.new()

    def add_ribbed_column(base_pos, col_h, r_base, r_top, tilt_x=0.0):
        segs_z = 12
        segs_r = 24
        prev = None
        for zi in range(segs_z + 1):
            u = zi / segs_z
            r = (r_base + (r_top - r_base) * u) * (1.0 - 0.45 * max(0.0, u - 0.85) / 0.15)
            cx = base_pos[0] + tilt_x * u
            cy = base_pos[1]
            cz = base_pos[2] + col_h * u
            ring = []
            for ri in range(segs_r):
                a = (ri / segs_r) * math.tau
                rib = 1.0 + 0.08 * math.cos(a * 12.0)
                ring.append(bm.verts.new((cx + math.cos(a) * r * rib, cy + math.sin(a) * r * rib, cz)))
            if prev is not None:
                for ri in range(segs_r):
                    rn = (ri + 1) % segs_r
                    f = bm.faces.new((prev[ri], prev[rn], ring[rn], ring[ri]))
                    f.material_index = 0
                    f.smooth = True
            prev = ring
        top_v = bm.verts.new((base_pos[0] + tilt_x, base_pos[1], base_pos[2] + col_h + 0.08))
        for ri in range(segs_r):
            rn = (ri + 1) % segs_r
            f = bm.faces.new((prev[ri], prev[rn], top_v))
            f.material_index = 0
            f.smooth = True

    add_ribbed_column((0, 0, 0), height, 0.34, 0.28)
    # Crown blossoms
    for fi in range(5):
        a = fi * (math.tau / 5.0)
        add_box(bm, (math.cos(a) * 0.16, math.sin(a) * 0.16, height + 0.06), (0.12, 0.12, 0.10), mat_idx=1, bevel_w=0.02, segments=1)

    for ai in range(arm_count):
        sgn = 1.0 if (ai % 2 == 0) else -1.0
        az = height * (0.38 + ai * 0.16)
        add_cone(bm, (sgn * 0.52, 0, az), 0.22, 0.20, 0.90, segments=16, mat_idx=0, rot_euler=(0, math.radians(90.0), 0))
        add_ribbed_column((sgn * 0.88, 0, az), height * (0.34 - ai * 0.04), 0.22, 0.19)

    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, filename))


def build_prickly_pear():
    reset_scene()
    mat_pad = make_pbr_mat("PricklyPear_Green", "#488C3E", roughness=0.68)
    mat_fruit = make_pbr_mat("PricklyPear_Flower", "#E84468", roughness=0.45)
    obj, mesh = new_mesh_obj("PricklyPear", [mat_pad, mat_fruit])
    bm = bmesh.new()
    pads = [
        ((0.0, 0.0, 0.32), (0.55, 0.12, 0.65), (0.0, 0.0, 0.0)),
        ((0.35, 0.10, 0.72), (0.45, 0.10, 0.52), (0.15, 0.35, 0.25)),
        ((-0.34, -0.08, 0.68), (0.44, 0.10, 0.50), (-0.10, -0.32, -0.20)),
        ((0.10, 0.28, 0.45), (0.42, 0.10, 0.48), (0.28, 0.05, 0.85)),
    ]
    for pos, sc, rot in pads:
        add_box(bm, pos, sc, mat_idx=0, rot_euler=rot, bevel_w=0.05, segments=2)
    for fp in ((0.42, 0.12, 1.02), (-0.40, -0.10, 0.96), (0.0, 0.0, 0.68)):
        add_box(bm, fp, (0.11, 0.11, 0.14), mat_idx=1, bevel_w=0.03, segments=1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "prickly_pear_cactus.glb"))


def build_desert_agave():
    reset_scene()
    mat_agave = make_pbr_mat("Desert_Agave_Leaf", "#4E8E72", roughness=0.58, double_sided=True)
    obj, mesh = new_mesh_obj("DesertAgave", [mat_agave])
    bm = bmesh.new()
    for li in range(18):
        az = (li / 18.0) * math.tau + (li % 2) * 0.15
        pitch = 0.28 + (li % 3) * 0.28
        length = 0.85 + (li % 2) * 0.25
        add_box(
            bm,
            (math.cos(az) * length * 0.45, math.sin(az) * length * 0.45, 0.18 + math.sin(pitch) * length * 0.45),
            (length, 0.18, 0.05),
            mat_idx=0,
            rot_euler=(0.0, -pitch, az),
            bevel_w=0.015,
            segments=1,
        )
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "desert_agave.glb"))


def build_desert_shrub():
    reset_scene()
    mat_shrub = make_pbr_mat("Desert_Bush_Foliage", "#6E8242", roughness=0.74)
    obj, mesh = new_mesh_obj("DesertShrub", [mat_shrub])
    bm = bmesh.new()
    for i in range(6):
        a = i * (math.tau / 6.0)
        r = 0.38 if i > 0 else 0.0
        rad = 0.46 if i == 0 else 0.32
        sph = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=rad)
        bmesh.ops.translate(bm, verts=sph["verts"], vec=(math.cos(a) * r, math.sin(a) * r, rad * 0.80))
        for f in {f for v in sph["verts"] for f in v.link_faces}:
            f.material_index = 0
            f.smooth = True
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "desert_shrub.glb"))


def build_desert_wildflower():
    reset_scene()
    mat_leaf = make_pbr_mat("Desert_Flower_Foliage", "#5C8A3C", roughness=0.65, double_sided=True)
    mat_fl = make_pbr_mat("Desert_Flower_Orange", "#F48A28", roughness=0.45)
    obj, mesh = new_mesh_obj("DesertWildflower", [mat_leaf, mat_fl])
    bm = bmesh.new()
    for i in range(14):
        a = i * 2.39996
        r = 0.24 * math.sqrt(i + 1)
        x, y = math.cos(a) * r, math.sin(a) * r
        h = 0.30 + (i % 3) * 0.10
        add_box(bm, (x, y, h * 0.5), (0.05, 0.05, h), mat_idx=0)
        add_box(bm, (x, y, h + 0.05), (0.14, 0.14, 0.07), mat_idx=1, bevel_w=0.02, segments=1)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "desert_wildflower.glb"))


def build_tumbleweed():
    reset_scene()
    mat_tw = make_pbr_mat("Tumbleweed_Bush_Dry", "#A88854", roughness=0.84)
    obj, mesh = new_mesh_obj("Tumbleweed", [mat_tw])
    bm = bmesh.new()
    sph = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.58)
    for v in sph["verts"]:
        p = v.co
        d = 0.78 + 0.28 * math.sin(p.x * 7.0) * math.cos(p.y * 7.0)
        v.co *= d
        v.co.z += 0.58
    for f in bm.faces:
        f.material_index = 0
        f.smooth = False
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "tumbleweed.glb"))


def build_canyon_start_arch():
    reset_scene()
    mat_steel = make_pbr_mat("Arch_RustSteel", "#784834", roughness=0.58, metallic=0.45)
    mat_cream = make_pbr_mat("Arch_DesertCream", "#F2E4CC", roughness=0.42)
    mat_orange = make_pbr_mat("Arch_CanyonOrange", "#EC6A28", roughness=0.32)
    mat_led = make_pbr_mat("Arch_LED", "#FFB838", roughness=0.14, emissive_hex="#FFB838", emissive_strength=1.35)
    mat_lamp = make_pbr_mat("StartLamp_Mat", "#FF3B30", roughness=0.20, emissive_hex="#FF3B30", emissive_strength=1.4)
    mat_banner = make_pbr_mat("Arch_Banner_Foliage", "#F07828", roughness=0.45, double_sided=True)

    root = bpy.data.objects.new("StartArch_Root", None)
    bpy.context.collection.objects.link(root)
    obj, mesh = new_mesh_obj("StartArch_Frame", [mat_steel, mat_cream, mat_orange, mat_led, mat_banner], parent=root)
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


def build_hot_air_balloon():
    """Colorful desert hot-air balloon with glowing propane burner."""
    reset_scene()
    mat_a = make_pbr_mat("Balloon_Coral", "#F25838", roughness=0.62)
    mat_b = make_pbr_mat("Balloon_Sun", "#F8CE32", roughness=0.62)
    mat_basket = make_pbr_mat("Balloon_Basket", "#926036", roughness=0.82)
    mat_burner = make_pbr_mat("Balloon_Burner_Glow", "#FFB840", roughness=0.20, emissive_hex="#FFA828", emissive_strength=4.5)
    obj, mesh = new_mesh_obj("HotAirBalloon", [mat_a, mat_b, mat_basket, mat_burner])
    bm = bmesh.new()
    sph = bmesh.ops.create_uvsphere(bm, u_segments=24, v_segments=16, radius=6.8)
    for v in sph["verts"]:
        z_t = (v.co.z + 6.8) / 13.6
        taper = 0.55 + 0.60 * math.sin(z_t * math.pi * 0.85)
        v.co.x *= taper
        v.co.y *= taper
        v.co.z = z_t * 14.5 + 5.8
    for f in {f for v in sph["verts"] for f in v.link_faces}:
        ang = math.atan2(f.calc_center_median().y, f.calc_center_median().x)
        f.material_index = 0 if (int((ang + math.pi) / (math.pi / 4.0)) % 2 == 0) else 1
        f.smooth = True
    add_box(bm, (0.0, 0.0, 1.4), (2.2, 2.2, 2.1), mat_idx=2, bevel_w=0.14)
    add_box(bm, (0.0, 0.0, 4.1), (0.95, 0.95, 1.1), mat_idx=3, bevel_w=0.18)
    for sx in (-0.95, 0.95):
        for sy in (-0.95, 0.95):
            add_cone(bm, (sx, sy, 4.0), 0.05, 0.05, 3.6, segments=6, mat_idx=2)
    finish_mesh(bm, mesh)
    prepare_and_export_glb(os.path.join(OUT_DIR, "hot_air_balloon.glb"))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    build_rock_arch()
    build_mesa("mesa_butte_a.glb", sx=38.0, sy=32.0, sz=28.0, seed=1.2)
    build_mesa("mesa_butte_b.glb", sx=52.0, sy=40.0, sz=36.0, seed=4.7)
    build_mesa("canyon_cliff_a.glb", sx=18.0, sy=14.0, sz=16.0, seed=2.8)
    build_mesa("canyon_cliff_b.glb", sx=26.0, sy=18.0, sz=22.0, seed=6.4)
    build_mesa("canyon_boulder.glb", sx=4.0, sy=3.4, sz=2.6, seed=9.1)
    build_saguaro("saguaro_cactus_a.glb", height=5.8, arm_count=2)
    build_saguaro("saguaro_cactus_b.glb", height=4.4, arm_count=3)
    build_prickly_pear()
    build_desert_agave()
    build_desert_shrub()
    build_desert_wildflower()
    build_tumbleweed()
    build_hot_air_balloon()
    build_canyon_start_arch()
    print(f"Generated 15 high-poly Canyon props in {OUT_DIR}")


if __name__ == "__main__":
    main()
