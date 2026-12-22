"""Procedural Blender 5.x generator for Azure GT Coupe -> games/3d-racer/assets/models/car/coupe.glb.

Matches exact coupe.json & validate_racer_glb.mjs contracts:
- Y-up after glTF export, forward = -Z (Blender -Y before Y-up export!)
- Length 4.35 m, Width 1.92 m, Height 1.28 m
- Wheel_FL/FR/RL/RR at Y = 0.34 m, X = +-0.83 m, Z = -+1.31 m (Y-up coordinates)
- Clearcoat white paint, twin cyan racing stripes, widebody flares, diffuser fins,
  GT rear wing, tinted glass + interior silhouette, HDR cyan LED taillights, 6-spoke alloys,
  4 sockets (Socket_Exhaust_L/R, Socket_Smoke_RL/RR).
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Vector, Matrix

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, SCRIPT_DIR)

from normalize_glb import make_pbr_mat, prepare_and_export_glb, reset_scene


def add_beveled_box(bm: bmesh.types.BMesh, center, size, bevel_w: float = 0.03, mat_idx: int = 0):
    ret = bmesh.ops.create_cube(bm, size=1.0)
    verts = ret["verts"]
    scale_m = Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    trans_m = Matrix.Translation(center)
    bmesh.ops.transform(bm, matrix=trans_m @ scale_m, verts=verts)
    faces = list({f for v in verts for f in v.link_faces})
    for f in faces:
        f.material_index = mat_idx
    if bevel_w > 0.0:
        edges = list({e for v in verts for e in v.link_edges})
        res = bmesh.ops.bevel(bm, geom=edges, offset=bevel_w, segments=2, affect="EDGES", clamp_overlap=True)
        for f in res.get("faces", []):
            f.material_index = mat_idx


def add_prism(bm: bmesh.types.BMesh, profile_xz, y_min, y_max, mat_idx: int = 0):
    """Extrude a 2D (x, z_height) cross-section along Blender Y (car length axis)."""
    # Here profile is in (x_half, y_blender, z_blender) rings
    pass


def build_coupe():
    reset_scene()

    # Note: Blender uses Z-up, and glTF export with export_yup=True maps:
    #   Blender (X, Y, Z) -> glTF (X, Z, -Y)
    # Therefore in Blender:
    #   +X = Right (+0.96)
    #   +Y = Forward (-Z in glTF!) -> so front of car is at Blender +Y (+2.175), rear at -Y (-2.175)!
    #   +Z = Up (+Y in glTF!) -> ground is Z = 0.0
    mat_paint = make_pbr_mat("CarPaint_White", "#DCE3ED", roughness=0.20, metallic=0.08, clearcoat=1.0, clearcoat_roughness=0.05)
    mat_cyan = make_pbr_mat("CarStripe_Cyan", "#0FAEE0", roughness=0.20, metallic=0.12, clearcoat=1.0, clearcoat_roughness=0.06)
    mat_carbon = make_pbr_mat("Carbon_Trim", "#15181E", roughness=0.42, metallic=0.15)
    mat_glass = make_pbr_mat("Glass_Tinted", "#0E1622", roughness=0.05, metallic=0.0, transmission=0.65, ior=1.52)
    mat_interior = make_pbr_mat("Interior_Dark", "#121318", roughness=0.88)
    mat_led = make_pbr_mat("LED_Taillight_Cyan", "#1AE8FF", roughness=0.15, emissive_hex="#1CEBFF", emissive_strength=2.5)
    mat_plate = make_pbr_mat("Plate_White", "#E6EAF0", roughness=0.35)
    mat_chrome = make_pbr_mat("Exhaust_Chrome", "#C8CFD8", roughness=0.18, metallic=0.92)
    mat_tire = make_pbr_mat("Tire_Rubber", "#181A1E", roughness=0.78)
    mat_alloy = make_pbr_mat("Rim_Alloy", "#CFD6DF", roughness=0.22, metallic=0.88)
    mat_caliper = make_pbr_mat("Brake_Cyan", "#12B8E6", roughness=0.30, metallic=0.40)

    root = bpy.data.objects.new("Car_Root", None)
    bpy.context.collection.objects.link(root)

    # 1. Body_Mesh (Sculpted GT Silhouette via multi-section loft + widebody + wing + diffuser)
    body_mesh = bpy.data.meshes.new("Body_Mesh")
    body_obj = bpy.data.objects.new("Body_Mesh", body_mesh)
    bpy.context.collection.objects.link(body_obj)
    body_obj.parent = root
    for m in (mat_paint, mat_cyan, mat_carbon, mat_plate, mat_chrome):
        body_obj.data.materials.append(m)

    bm = bmesh.new()

    # Cross-sections along Blender Y (rear = -2.175 -> front = +2.175)
    # Each tuple: (y, half_w_bottom, half_w_belt, z_bottom, z_belt, z_roof_top, half_w_roof)
    sections = [
        (-2.175, 0.88, 0.90, 0.24, 0.84, 0.86, 0.72),  # Rear fascia
        (-1.82, 0.93, 0.95, 0.20, 0.88, 0.90, 0.74),   # Rear deck
        (-1.28, 0.96, 0.96, 0.19, 0.90, 1.06, 0.68),   # Rear quarter / C-pillar base
        (-0.55, 0.93, 0.92, 0.19, 0.88, 1.27, 0.62),   # Rear roof
        (0.25, 0.93, 0.92, 0.19, 0.86, 1.28, 0.61),    # Front roof / B-pillar
        (0.92, 0.95, 0.95, 0.19, 0.82, 0.86, 0.72),    # A-pillar / cowl
        (1.65, 0.94, 0.92, 0.19, 0.74, 0.75, 0.74),    # Front fenders
        (2.175, 0.86, 0.82, 0.18, 0.56, 0.58, 0.68),   # Front nose
    ]

    rings = []
    for y, hw_b, hw_m, z_b, z_m, z_r, hw_r in sections:
        pts = [
            (-hw_b, y, z_b),
            (-hw_m, y, z_m),
            (-hw_r, y, z_r),
            (-0.18, y, z_r + 0.015),
            (-0.06, y, z_r + 0.016),
            (0.06, y, z_r + 0.016),
            (0.18, y, z_r + 0.015),
            (hw_r, y, z_r),
            (hw_m, y, z_m),
            (hw_b, y, z_b),
        ]
        rings.append([bm.verts.new(p) for p in pts])

    n_pts = len(rings[0])
    for ri in range(len(rings) - 1):
        r0, r1 = rings[ri], rings[ri + 1]
        for pi in range(n_pts):
            pn = (pi + 1) % n_pts
            f = bm.faces.new((r0[pi], r0[pn], r1[pn], r1[pi]))
            # Twin cyan stripes on top strips (indices 2..3 and 5..6)
            if pi in (3, 5) and ri != 3:  # Leave roof clear or keep stripe continuous!
                f.material_index = 1
            elif pi in (3, 5):
                f.material_index = 1
            elif pi == n_pts - 1:  # Underbody dark
                f.material_index = 2
            else:
                f.material_index = 0
            f.smooth = True

    # Cap front & rear
    f_rear = bm.faces.new(list(reversed(rings[0])))
    f_rear.material_index = 0
    f_front = bm.faces.new(rings[-1])
    f_front.material_index = 0

    # Widebody fender flares (4 corners)
    for sx in (-1.0, 1.0):
        for wy in (-1.31, 1.31):
            add_beveled_box(bm, (sx * 0.94, wy, 0.48), (0.10, 0.84, 0.38), bevel_w=0.025, mat_idx=0)
        # Side skirt + cyan accent stripe
        add_beveled_box(bm, (sx * 0.94, 0.0, 0.21), (0.08, 1.85, 0.07), bevel_w=0.015, mat_idx=2)
        add_beveled_box(bm, (sx * 0.945, -0.05, 0.29), (0.04, 1.75, 0.05), bevel_w=0.008, mat_idx=1)

    # Side mirrors (aerodynamic GT mirrors) + dark underbody contact shadow skirt
    for sx in (-1.0, 1.0):
        add_beveled_box(bm, (sx * 0.93, 0.56, 0.90), (0.20, 0.14, 0.08), bevel_w=0.015, mat_idx=0)
        add_beveled_box(bm, (sx * 0.85, 0.56, 0.86), (0.08, 0.07, 0.06), bevel_w=0.008, mat_idx=2)
    add_beveled_box(bm, (0.0, 0.0, 0.16), (1.76, 3.95, 0.05), bevel_w=0.01, mat_idx=2)

    # Front splitter & grille intake
    add_beveled_box(bm, (0.0, 2.16, 0.17), (1.84, 0.20, 0.05), bevel_w=0.015, mat_idx=2)
    add_beveled_box(bm, (0.0, 2.17, 0.33), (1.28, 0.05, 0.18), bevel_w=0.01, mat_idx=2)

    # Rear diffuser + 4 vertical fins + license plate recess
    add_beveled_box(bm, (0.0, -2.14, 0.24), (1.68, 0.16, 0.18), bevel_w=0.015, mat_idx=2)
    for fx in (-0.32, -0.11, 0.11, 0.32):
        add_beveled_box(bm, (fx, -2.18, 0.22), (0.025, 0.14, 0.16), bevel_w=0.005, mat_idx=2)
    add_beveled_box(bm, (0.0, -2.185, 0.50), (0.44, 0.02, 0.16), bevel_w=0.004, mat_idx=3)

    # Tall GT rear wing + 2 uprights + endplates + twin cyan stripes on wing
    add_beveled_box(bm, (-0.42, -1.94, 0.96), (0.04, 0.18, 0.26), bevel_w=0.008, mat_idx=2)
    add_beveled_box(bm, (0.42, -1.94, 0.96), (0.04, 0.18, 0.26), bevel_w=0.008, mat_idx=2)
    add_beveled_box(bm, (0.0, -1.97, 1.09), (1.76, 0.28, 0.045), bevel_w=0.012, mat_idx=0)
    add_beveled_box(bm, (-0.12, -1.97, 1.095), (0.11, 0.282, 0.048), bevel_w=0.006, mat_idx=1)
    add_beveled_box(bm, (0.12, -1.97, 1.095), (0.11, 0.282, 0.048), bevel_w=0.006, mat_idx=1)
    add_beveled_box(bm, (-0.89, -1.97, 1.08), (0.035, 0.34, 0.18), bevel_w=0.008, mat_idx=0)
    add_beveled_box(bm, (0.89, -1.97, 1.08), (0.035, 0.34, 0.18), bevel_w=0.008, mat_idx=0)

    # Twin exhaust barrels + dark inner bore
    for ex in (-0.46, 0.46):
        ret = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=True, segments=16, radius1=0.068, radius2=0.068, depth=0.14
        )
        rot_x = Matrix.Rotation(math.radians(90.0), 4, "X")
        bmesh.ops.transform(bm, matrix=Matrix.Translation((ex, -2.18, 0.24)) @ rot_x, verts=ret["verts"])
        for f in {f for v in ret["verts"] for f in v.link_faces}:
            f.material_index = 4
        bore = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=True, segments=14, radius1=0.048, radius2=0.048, depth=0.04
        )
        bmesh.ops.transform(bm, matrix=Matrix.Translation((ex, -2.238, 0.24)) @ rot_x, verts=bore["verts"])
        for f in {f for v in bore["verts"] for f in v.link_faces}:
            f.material_index = 2

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(body_mesh)
    bm.free()

    # 2. Glass_Mesh (sloped fastback greenhouse following A-pillar & C-pillar)
    glass_mesh = bpy.data.meshes.new("Glass_Mesh")
    glass_obj = bpy.data.objects.new("Glass_Mesh", glass_mesh)
    bpy.context.collection.objects.link(glass_obj)
    glass_obj.parent = root
    glass_obj.data.materials.append(mat_glass)
    bm_g = bmesh.new()
    g_sections = [
        (-1.25, 0.65, 0.96, 1.085),
        (-0.55, 0.59, 0.94, 1.288),
        (0.25, 0.58, 0.92, 1.298),
        (0.90, 0.69, 0.87, 0.915),
    ]
    g_rings = []
    for gy, ghw_t, gz_b, gz_t in g_sections:
        ghw_b = ghw_t + 0.14
        pts = [(-ghw_b, gy, gz_b), (-ghw_t, gy, gz_t), (ghw_t, gy, gz_t), (ghw_b, gy, gz_b)]
        g_rings.append([bm_g.verts.new(p) for p in pts])
    for ri in range(len(g_rings) - 1):
        r0, r1 = g_rings[ri], g_rings[ri + 1]
        for pi in range(4):
            pn = (pi + 1) % 4
            if pi == 1 and ri == 1:  # Skip roof top panel so painted roof + cyan stripes show cleanly
                continue
            if pi == 3:  # Skip underside
                continue
            f = bm_g.faces.new((r0[pi], r0[pn], r1[pn], r1[pi]))
            f.material_index = 0
            f.smooth = True
    bm_g.faces.new(list(reversed(g_rings[0]))).material_index = 0
    bm_g.faces.new(g_rings[-1]).material_index = 0
    bmesh.ops.recalc_face_normals(bm_g, faces=bm_g.faces[:])
    bm_g.to_mesh(glass_mesh)
    bm_g.free()

    # 3. Interior_Silhouette
    int_mesh = bpy.data.meshes.new("Interior_Silhouette")
    int_obj = bpy.data.objects.new("Interior_Silhouette", int_mesh)
    bpy.context.collection.objects.link(int_obj)
    int_obj.parent = root
    int_obj.data.materials.append(mat_interior)
    bm_i = bmesh.new()
    add_beveled_box(bm_i, (-0.34, -0.10, 0.88), (0.42, 0.45, 0.52), bevel_w=0.02, mat_idx=0)
    add_beveled_box(bm_i, (0.34, -0.10, 0.88), (0.42, 0.45, 0.52), bevel_w=0.02, mat_idx=0)
    add_beveled_box(bm_i, (0.0, 0.45, 0.82), (1.15, 0.32, 0.24), bevel_w=0.02, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_i, faces=bm_i.faces[:])
    bm_i.to_mesh(int_mesh)
    bm_i.free()

    # 4. Taillight_Cyan_LED (continuous bar + C-shaped clusters)
    led_mesh = bpy.data.meshes.new("Taillight_Cyan_LED")
    led_obj = bpy.data.objects.new("Taillight_Cyan_LED", led_mesh)
    bpy.context.collection.objects.link(led_obj)
    led_obj.parent = root
    led_obj.data.materials.append(mat_led)
    bm_l = bmesh.new()
    # Continuous center lightbar
    add_beveled_box(bm_l, (0.0, -2.182, 0.72), (1.62, 0.03, 0.045), bevel_w=0.005, mat_idx=0)
    # Left & right C-taillight pods
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_l, (sx * 0.64, -2.182, 0.62), (0.36, 0.03, 0.032), bevel_w=0.005, mat_idx=0)
        add_beveled_box(bm_l, (sx * 0.81, -2.182, 0.67), (0.035, 0.03, 0.12), bevel_w=0.005, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_l, faces=bm_l.faces[:])
    bm_l.to_mesh(led_mesh)
    bm_l.free()

    # 5. Four Wheels (Wheel_FL, Wheel_FR, Wheel_RL, Wheel_RR)
    # glTF coordinates: FL=(-0.83, 0.34, -1.31) -> Blender (-0.83, +1.31, 0.34)
    wheel_specs = [
        ("Wheel_FL", -0.83, 1.31, 0.34, -1.0),
        ("Wheel_FR", 0.83, 1.31, 0.34, 1.0),
        ("Wheel_RL", -0.83, -1.31, 0.34, -1.0),
        ("Wheel_RR", 0.83, -1.31, 0.34, 1.0),
    ]
    for w_name, wx, wy, wz, side_sign in wheel_specs:
        w_mesh = bpy.data.meshes.new(w_name)
        w_obj = bpy.data.objects.new(w_name, w_mesh)
        bpy.context.collection.objects.link(w_obj)
        w_obj.parent = root
        w_obj.location = (wx, wy, wz)
        for m in (mat_tire, mat_alloy, mat_caliper):
            w_obj.data.materials.append(m)

        bm_w = bmesh.new()
        rot_y = Matrix.Rotation(math.radians(90.0), 4, "Y")
        # Outer tire cylinder (radius = 0.34 m, width = 0.26 m)
        tire_ret = bmesh.ops.create_cone(
            bm_w, cap_ends=True, cap_tris=True, segments=24, radius1=0.34, radius2=0.34, depth=0.26
        )
        bmesh.ops.transform(bm_w, matrix=rot_y, verts=tire_ret["verts"])
        for f in {f for v in tire_ret["verts"] for f in v.link_faces}:
            f.material_index = 0
            f.smooth = True

        # Alloy rim barrel + hub
        rim_ret = bmesh.ops.create_cone(
            bm_w, cap_ends=True, cap_tris=True, segments=20, radius1=0.23, radius2=0.23, depth=0.268
        )
        bmesh.ops.transform(bm_w, matrix=rot_y, verts=rim_ret["verts"])
        for f in {f for v in rim_ret["verts"] for f in v.link_faces}:
            f.material_index = 1

        # 6 alloy spokes on outer face
        for si in range(6):
            ang = si * (math.pi / 3.0)
            sp_rot = Matrix.Rotation(ang, 4, "X")
            sp_off = Matrix.Translation((side_sign * 0.132, 0.0, 0.0))
            sp_ret = bmesh.ops.create_cube(bm_w, size=1.0)
            bmesh.ops.transform(
                bm_w,
                matrix=sp_off @ sp_rot @ Matrix.Diagonal((0.025, 0.045, 0.42, 1.0)),
                verts=sp_ret["verts"],
            )
            for f in {f for v in sp_ret["verts"] for f in v.link_faces}:
                f.material_index = 1

        # Brake disc hint
        cal_ret = bmesh.ops.create_cube(bm_w, size=1.0)
        bmesh.ops.transform(
            bm_w,
            matrix=Matrix.Translation((side_sign * 0.06, 0.11, 0.05)) @ Matrix.Diagonal((0.08, 0.10, 0.14, 1.0)),
            verts=cal_ret["verts"],
        )
        for f in {f for v in cal_ret["verts"] for f in v.link_faces}:
            f.material_index = 2

        bmesh.ops.recalc_face_normals(bm_w, faces=bm_w.faces[:])
        bm_w.to_mesh(w_mesh)
        bm_w.free()

    # 6. Exhaust & Drift Smoke Sockets
    # glTF (X, Z, -Y) -> Blender (X, -Z, Y)
    sockets = [
        ("Socket_Exhaust_L", (-0.46, -2.18, 0.24)),
        ("Socket_Exhaust_R", (0.46, -2.18, 0.24)),
        ("Socket_Smoke_RL", (-0.83, -1.42, 0.08)),
        ("Socket_Smoke_RR", (0.83, -1.42, 0.08)),
    ]
    for s_name, s_pos in sockets:
        empty = bpy.data.objects.new(s_name, None)
        bpy.context.collection.objects.link(empty)
        empty.parent = root
        empty.location = s_pos

    out_path = os.path.join(GAME_DIR, "assets", "models", "car", "coupe.glb")
    prepare_and_export_glb(out_path)
    print(f"Generated {out_path}")


if __name__ == "__main__":
    build_coupe()
