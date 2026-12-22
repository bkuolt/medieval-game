"""High-Poly Soft Comic-PBR Blender 5.0.1 generator for all 3 Arcade Racer vehicle classes:
  - coupe.glb     (Azure GT Coupe)
  - apex_s.glb    (Apex S Drift Spec)
  - phantom_r.glb (Phantom R Prototype)

Hierarchy under Car_Root (glTF Y-up, forward = -Z; Blender Z-up, forward = +Y):
  Car_Root
   ├── Chassis_Sprung (pitch/roll/heave only affects sprung body!)
   │    ├── Body_Mesh (28x22 sculpted + SUBSURF L1 + crease_edge + recessed wheelwells)
   │    ├── Glass_Mesh
   │    ├── Interior_Silhouette (2 bucket seats, steering wheel, driver helmet)
   │    ├── Dashboard_Emissive
   │    ├── Headlight_LED
   │    ├── Taillight_Cyan_LED
   │    ├── Brakelight_Red_LED
   │    ├── ShadowSkirt_Dark
   │    ├── Socket_Exhaust_L / Socket_Exhaust_R
   │    ├── Socket_Headlight_L / Socket_Headlight_R
   │    └── Socket_Taillight_Center
   └── Wheel_Hub_FL / FR / RL / RR  (suspension heave Y + camber + Ackermann steer)
        ├── Caliper_FL / FR / RL / RR (stationary relative to wheel spin!)
        ├── Wheel_FL / FR / RL / RR   (48x14 lathe tire + V-tread + concave 48-seg deep-dish rim + slotted disc)
        └── Socket_Smoke_RL / RR      (under RL / RR hubs)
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


VARIANTS = {
    "coupe": {
        "filename": "coupe.glb",
        "paint": "#F2F6FC",
        "accent": "#08B8F0",
        "caliper": "#08B8F0",
        "rim_style": "y_spoke",
        "wing_style": "gt_wing",
        "canards": False,
        "roof_fin": False,
        "lmp_nose": False,
    },
    "apex_s": {
        "filename": "apex_s.glb",
        "paint": "#F5B81D",
        "accent": "#181B22",
        "caliper": "#F5B81D",
        "rim_style": "turbine",
        "wing_style": "ducktail",
        "canards": True,
        "roof_fin": False,
        "lmp_nose": False,
    },
    "phantom_r": {
        "filename": "phantom_r.glb",
        "paint": "#E62A38",
        "accent": "#F2F6FC",
        "caliper": "#E62A38",
        "rim_style": "aero_fan",
        "wing_style": "gt_wing_tall",
        "canards": True,
        "roof_fin": True,
        "lmp_nose": True,
    },
}


def add_beveled_box(bm, center, size, bevel_w=0.025, segments=2, mat_idx=0, rot_euler=(0.0, 0.0, 0.0)):
    ret = bmesh.ops.create_cube(bm, size=1.0)
    verts = ret["verts"]
    scale_m = Matrix.Diagonal((size[0], size[1], size[2], 1.0))
    rot_m = (
        Matrix.Rotation(rot_euler[2], 4, "Z")
        @ Matrix.Rotation(rot_euler[1], 4, "Y")
        @ Matrix.Rotation(rot_euler[0], 4, "X")
    )
    trans_m = Matrix.Translation(center)
    bmesh.ops.transform(bm, matrix=trans_m @ rot_m @ scale_m, verts=verts)
    faces = list({f for v in verts for f in v.link_faces})
    for f in faces:
        f.material_index = mat_idx
        f.smooth = True
    if bevel_w > 0.0:
        edges = list({e for v in verts for e in v.link_edges})
        res = bmesh.ops.bevel(bm, geom=edges, offset=bevel_w, segments=segments, affect="EDGES", clamp_overlap=True)
        for f in res.get("faces", []):
            f.material_index = mat_idx
            f.smooth = True


def smooth_step(edge0, edge1, x):
    t = max(0.0, min(1.0, (x - edge0) / max(1e-6, edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def apply_subsurf_to_object(obj, levels=1):
    mod = obj.modifiers.new(name="Subsurf", type="SUBSURF")
    mod.levels = levels
    mod.render_levels = levels
    mod.use_creases = True
    depsgraph = bpy.context.evaluated_depsgraph_get()
    eval_obj = obj.evaluated_get(depsgraph)
    new_mesh = bpy.data.meshes.new_from_object(eval_obj, preserve_all_data_layers=True, depsgraph=depsgraph)
    old_mesh = obj.data
    obj.modifiers.clear()
    obj.data = new_mesh
    bpy.data.meshes.remove(old_mesh)


def eval_body_section(y, lmp_nose=False):
    """Evaluate smooth GT/LMP cross-section parameters at longitudinal coordinate y in [-2.175, +2.175]."""
    # Normalize y -> u in [0, 1] (0 = rear, 1 = front)
    u = (y + 2.175) / 4.35

    # Half-width at sill/bottom, mid-belt, and shoulder
    hw_base = 0.90 + 0.05 * math.sin(u * math.pi)
    # Taper nose and tail
    rear_taper = smooth_step(0.0, 0.14, u)
    front_taper = smooth_step(1.0, 0.82, u)
    hw_b = hw_base * (0.91 + 0.09 * rear_taper) * (0.87 + 0.13 * front_taper)

    # Haunches over rear and front wheels (y = -1.31 and +1.31)
    rear_haunch = math.exp(-((y + 1.31) / 0.52) ** 2) * 0.065
    front_haunch = math.exp(-((y - 1.31) / 0.50) ** 2) * 0.048
    hw_m = hw_b + 0.025 + rear_haunch + front_haunch

    # Bottom height (diffuser kick-up at rear, splitter low at front)
    z_b = 0.185 + 0.055 * (1.0 - smooth_step(0.0, 0.12, u))

    # Beltline height
    z_m = 0.88 - 0.14 * smooth_step(0.45, 0.92, u) - (0.14 if not lmp_nose else 0.18) * smooth_step(0.84, 1.0, u)
    z_m += rear_haunch * 0.45 + front_haunch * 0.35

    # Cabin greenhouse / roof profile
    # Cabin spans roughly y in [-1.35, +0.92]
    cab_rear = smooth_step(-1.45, -0.58, y)
    cab_front = smooth_step(0.96, 0.24, y)
    cab_mask = cab_rear * cab_front
    roof_h = 1.275 if not lmp_nose else 1.245
    hood_h = z_m + 0.035 + 0.025 * math.exp(-((y - 1.40) / 0.45) ** 2)
    z_top = hood_h + (roof_h - hood_h) * cab_mask

    hw_top = 0.72 * (1.0 - 0.18 * cab_mask) * (0.90 + 0.10 * front_taper)
    powerdome = 0.028 * math.exp(-((y - 1.35) / 0.55) ** 2) * (1.0 - cab_mask)

    return hw_b, hw_m, z_b, z_m, z_top, hw_top, powerdome, cab_mask


def build_sculpted_body(parent, mats, cfg):
    """Build 28-section x 22-point sculpted body with recessed wheelwells, SUBSURF L1 & crease_edge."""
    mat_paint, mat_accent, mat_carbon, mat_plate, mat_chrome, mat_wheelwell = mats
    body_mesh = bpy.data.meshes.new("Body_Mesh")
    body_obj = bpy.data.objects.new("Body_Mesh", body_mesh)
    bpy.context.collection.objects.link(body_obj)
    body_obj.parent = parent
    for m in (mat_paint, mat_accent, mat_carbon, mat_plate, mat_chrome, mat_wheelwell):
        body_obj.data.materials.append(m)

    bm = bmesh.new()
    crease_layer = bm.edges.layers.float.get("crease_edge") or bm.edges.layers.float.new("crease_edge")

    # 28 longitudinal stations with denser sampling around wheel arches (-1.31, +1.31)
    y_stations = [
        -2.175, -2.08, -1.94, -1.78, -1.62, -1.48, -1.31, -1.14, -0.96, -0.76,
        -0.55, -0.32, -0.08, 0.16, 0.38, 0.58, 0.76, 0.92, 1.06, 1.18,
        1.31, 1.44, 1.58, 1.72, 1.86, 1.98, 2.09, 2.175,
    ]
    assert len(y_stations) == 28

    rings = []
    # 22 cross-section points going clockwise around the car cross-section (looking +Y)
    for y in y_stations:
        hw_b, hw_m, z_b, z_m, z_top, hw_top, dome, cab_mask = eval_body_section(y, cfg["lmp_nose"])

        # Wheelwell cutout carving: pull lower side inwards around y = +-1.31 so wheels never clip at +-28 deg steer
        arch_recess = 0.0
        for wy in (-1.31, 1.31):
            dy = abs(y - wy)
            if dy < 0.44:
                arch_t = math.sqrt(max(0.0, 1.0 - (dy / 0.44) ** 2))
                arch_recess = max(arch_recess, arch_t)

        # Side intake indentation between wheels (y in [-0.75, +0.55])
        intake_t = math.exp(-((y + 0.18) / 0.42) ** 2) * 0.045

        hw_sill = hw_b - arch_recess * 0.34
        hw_low = hw_b + 0.02 - intake_t - arch_recess * 0.32
        z_arch_low = z_b + arch_recess * 0.42
        z_arch_mid = z_b + 0.20 + arch_recess * 0.32
        hw_flank = hw_m - intake_t * 0.65 - arch_recess * 0.06
        hw_sh = hw_m * 0.95

        # 22 profile points (11 on left, 11 mirrored on right)
        pts = [
            (-hw_sill * 0.72, y, z_b),                          # 0: left underbody edge
            (-hw_sill, y, z_arch_low),                          # 1: left rocker / arch bottom
            (-hw_low, y, z_arch_mid),                           # 2: left lower door / arch mid
            (-hw_flank, y, z_b + (z_m - z_b) * 0.62),           # 3: left mid flank
            (-hw_m, y, z_m),                                    # 4: left beltline crease
            (-hw_sh, y, z_m + (z_top - z_m) * 0.22),            # 5: left shoulder
            (-hw_top, y, z_top - 0.015),                        # 6: left roof/hood edge
            (-hw_top * 0.56, y, z_top + 0.008),                 # 7: left upper hood/roof
            (-0.18, y, z_top + 0.015 + dome * 0.7),             # 8: left stripe outer
            (-0.06, y, z_top + 0.018 + dome),                   # 9: left stripe inner
            (0.00, y, z_top + 0.020 + dome),                    # 10: centerline spine
            (0.06, y, z_top + 0.018 + dome),                    # 11: right stripe inner
            (0.18, y, z_top + 0.015 + dome * 0.7),              # 12: right stripe outer
            (hw_top * 0.56, y, z_top + 0.008),                  # 13: right upper hood/roof
            (hw_top, y, z_top - 0.015),                         # 14: right roof/hood edge
            (hw_sh, y, z_m + (z_top - z_m) * 0.22),             # 15: right shoulder
            (hw_m, y, z_m),                                     # 16: right beltline crease
            (hw_flank, y, z_b + (z_m - z_b) * 0.62),            # 17: right mid flank
            (hw_low, y, z_arch_mid),                            # 18: right lower door / arch mid
            (hw_sill, y, z_arch_low),                           # 19: right rocker / arch bottom
            (hw_sill * 0.72, y, z_b),                           # 20: right underbody edge
            (0.0, y, z_b - 0.01),                               # 21: center underbody
        ]
        rings.append([bm.verts.new(p) for p in pts])

    n_pts = len(rings[0])
    crease_profile_indices = {4, 6, 8, 12, 14, 16}  # Shoulder lines, powerdome, roof edges
    for ri in range(len(rings) - 1):
        r0, r1 = rings[ri], rings[ri + 1]
        y_mid = 0.5 * (y_stations[ri] + y_stations[ri + 1])
        in_arch = min(abs(y_mid - 1.31), abs(y_mid + 1.31)) < 0.42
        for pi in range(n_pts):
            pn = (pi + 1) % n_pts
            f = bm.faces.new((r0[pi], r0[pn], r1[pn], r1[pi]))
            f.smooth = True
            if pi in (8, 11):
                # Twin racing stripes
                f.material_index = 1
            elif pi in (0, 20, 21):
                f.material_index = 2  # Carbon underbody
            elif in_arch and pi in (1, 2, 17, 18, 19):
                f.material_index = 5  # Wheelwell_Dark
            else:
                f.material_index = 0

    # Apply edge creases along shoulder, powerdome, and side intake lines
    for ri in range(len(rings) - 1):
        for pi in crease_profile_indices:
            e = bm.edges.get((rings[ri][pi], rings[ri + 1][pi]))
            if e is not None:
                e[crease_layer] = 0.85

    # Front & rear end-caps
    f_rear = bm.faces.new(list(reversed(rings[0])))
    f_rear.material_index = 0
    f_front = bm.faces.new(rings[-1])
    f_front.material_index = 0

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(body_mesh)
    bm.free()

    # Subdivide main sculpted shell cleanly with SUBSURF Level 1 (honoring crease_edge!)
    apply_subsurf_to_object(body_obj, levels=1)

    # Now append crisp mechanical aero/trim details directly onto Body_Mesh bmesh
    bm2 = bmesh.new()
    bm2.from_mesh(body_obj.data)

    # 4 Sculpted Wheelwell Dark Liners + Widened Fender Arch Lips (radius 0.42 m, depth 0.36 m)
    for sx in (-1.0, 1.0):
        for wy in (-1.31, 1.31):
            # Inner dark wheelwell cylinder liner (upper half arch)
            arch_segs = 18
            r_in = 0.42
            r_lip = 0.455
            x_outer = sx * 0.965
            x_inner = sx * (0.965 - 0.36)
            for si in range(arch_segs):
                a0 = math.pi * (si / arch_segs)
                a1 = math.pi * ((si + 1) / arch_segs)
                y0 = wy + math.cos(a0) * r_in
                z0 = 0.34 + math.sin(a0) * r_in
                y1 = wy + math.cos(a1) * r_in
                z1 = 0.34 + math.sin(a1) * r_in
                v0 = bm2.verts.new((x_outer, y0, z0))
                v1 = bm2.verts.new((x_outer, y1, z1))
                v2 = bm2.verts.new((x_inner, y1, z1))
                v3 = bm2.verts.new((x_inner, y0, z0))
                f = bm2.faces.new((v0, v1, v2, v3) if sx > 0 else (v1, v0, v3, v2))
                f.material_index = 5
                f.smooth = True

                # Outer painted widebody fender lip
                ly0 = wy + math.cos(a0) * r_lip
                lz0 = 0.34 + math.sin(a0) * r_lip
                ly1 = wy + math.cos(a1) * r_lip
                lz1 = 0.34 + math.sin(a1) * r_lip
                lv0 = bm2.verts.new((x_outer, y0, z0))
                lv1 = bm2.verts.new((x_outer, y1, z1))
                lv2 = bm2.verts.new((sx * 0.985, ly1, lz1))
                lv3 = bm2.verts.new((sx * 0.985, ly0, lz0))
                fl = bm2.faces.new((lv1, lv0, lv3, lv2) if sx > 0 else (lv0, lv1, lv2, lv3))
                fl.material_index = 0
                fl.smooth = True

        # Side skirt + accent blade
        add_beveled_box(bm2, (sx * 0.94, 0.0, 0.20), (0.09, 1.72, 0.065), bevel_w=0.015, mat_idx=2)
        add_beveled_box(bm2, (sx * 0.955, 0.0, 0.265), (0.035, 1.62, 0.042), bevel_w=0.008, mat_idx=1)

        # Aerodynamic side mirrors on curved stalks
        add_beveled_box(bm2, (sx * 0.94, 0.54, 0.90), (0.21, 0.14, 0.075), bevel_w=0.022, mat_idx=0)
        add_beveled_box(bm2, (sx * 0.84, 0.56, 0.845), (0.10, 0.06, 0.045), bevel_w=0.010, mat_idx=2, rot_euler=(0.0, sx * 0.35, 0.0))

        # Recessed headlight housing bezels
        add_beveled_box(bm2, (sx * 0.64, 2.02, 0.58), (0.34, 0.24, 0.11), bevel_w=0.018, mat_idx=2, rot_euler=(-0.18, 0.0, -sx * 0.14))

    # Front splitter + wide grille intake + optional aero canards
    add_beveled_box(bm2, (0.0, 2.16, 0.165), (1.88, 0.22, 0.045), bevel_w=0.012, mat_idx=2)
    add_beveled_box(bm2, (0.0, 2.15, 0.33), (1.30, 0.06, 0.19), bevel_w=0.012, mat_idx=2)
    if cfg["canards"]:
        for sx in (-1.0, 1.0):
            add_beveled_box(bm2, (sx * 0.88, 2.04, 0.31), (0.18, 0.24, 0.024), bevel_w=0.005, mat_idx=2, rot_euler=(0.18, sx * 0.20, -sx * 0.18))
            add_beveled_box(bm2, (sx * 0.90, 1.98, 0.41), (0.14, 0.20, 0.022), bevel_w=0.005, mat_idx=2, rot_euler=(0.22, sx * 0.24, -sx * 0.18))

    # Optional LMP roof fin (Phantom R)
    if cfg["roof_fin"]:
        add_beveled_box(bm2, (0.0, -1.08, 1.24), (0.032, 1.25, 0.24), bevel_w=0.006, mat_idx=1, rot_euler=(0.12, 0.0, 0.0))

    # Rear diffuser + 6 sculpted vertical fins + license plate
    add_beveled_box(bm2, (0.0, -2.14, 0.235), (1.72, 0.18, 0.19), bevel_w=0.016, mat_idx=2)
    for fx in (-0.42, -0.25, -0.08, 0.08, 0.25, 0.42):
        add_beveled_box(bm2, (fx, -2.18, 0.22), (0.024, 0.15, 0.17), bevel_w=0.005, mat_idx=2)
    add_beveled_box(bm2, (0.0, -2.185, 0.50), (0.44, 0.024, 0.155), bevel_w=0.004, mat_idx=3)

    # Rear aero wing by variant
    if cfg["wing_style"] == "ducktail":
        add_beveled_box(bm2, (0.0, -2.06, 0.93), (1.68, 0.22, 0.12), bevel_w=0.020, mat_idx=2, rot_euler=(-0.38, 0.0, 0.0))
        add_beveled_box(bm2, (0.0, -2.08, 0.97), (1.62, 0.12, 0.04), bevel_w=0.010, mat_idx=0, rot_euler=(-0.44, 0.0, 0.0))
    else:
        wing_z = 1.15 if cfg["wing_style"] == "gt_wing_tall" else 1.09
        wing_h = 0.32 if cfg["wing_style"] == "gt_wing_tall" else 0.26
        add_beveled_box(bm2, (-0.42, -1.94, wing_z - wing_h * 0.5), (0.038, 0.18, wing_h), bevel_w=0.008, mat_idx=2)
        add_beveled_box(bm2, (0.42, -1.94, wing_z - wing_h * 0.5), (0.038, 0.18, wing_h), bevel_w=0.008, mat_idx=2)
        add_beveled_box(bm2, (0.0, -1.97, wing_z), (1.80, 0.30, 0.044), bevel_w=0.014, mat_idx=0)
        add_beveled_box(bm2, (-0.12, -1.97, wing_z + 0.004), (0.11, 0.302, 0.048), bevel_w=0.006, mat_idx=1)
        add_beveled_box(bm2, (0.12, -1.97, wing_z + 0.004), (0.11, 0.302, 0.048), bevel_w=0.006, mat_idx=1)
        add_beveled_box(bm2, (-0.91, -1.97, wing_z - 0.01), (0.032, 0.36, 0.20), bevel_w=0.008, mat_idx=0)
        add_beveled_box(bm2, (0.91, -1.97, wing_z - 0.01), (0.032, 0.36, 0.20), bevel_w=0.008, mat_idx=0)

    # Twin titanium exhaust pipes + inner dark bore
    for ex in (-0.46, 0.46):
        ret = bmesh.ops.create_cone(bm2, cap_ends=True, cap_tris=True, segments=24, radius1=0.068, radius2=0.068, depth=0.16)
        rot_x = Matrix.Rotation(math.radians(90.0), 4, "X")
        bmesh.ops.transform(bm2, matrix=Matrix.Translation((ex, -2.18, 0.24)) @ rot_x, verts=ret["verts"])
        for f in {f for v in ret["verts"] for f in v.link_faces}:
            f.material_index = 4
            f.smooth = True
        bore = bmesh.ops.create_cone(bm2, cap_ends=True, cap_tris=True, segments=20, radius1=0.050, radius2=0.050, depth=0.04)
        bmesh.ops.transform(bm2, matrix=Matrix.Translation((ex, -2.248, 0.24)) @ rot_x, verts=bore["verts"])
        for f in {f for v in bore["verts"] for f in v.link_faces}:
            f.material_index = 2

    bmesh.ops.recalc_face_normals(bm2, faces=bm2.faces[:])
    bm2.to_mesh(body_obj.data)
    bm2.free()
    return body_obj


def build_wheel_assembly(root, mats, rim_style):
    """Build 4 decoupled Wheel_Hub_FL/FR/RL/RR -> Caliper_* + Wheel_* (~3,200 tris per wheel)."""
    mat_tire, mat_alloy, mat_chrome_lip, mat_rim_inner, mat_disc, mat_caliper = mats

    # glTF coordinates: FL=(-0.83, 0.34, -1.31) -> Blender (-0.83, +1.31, 0.34)
    wheel_specs = [
        ("FL", -0.83, 1.31, 0.34, -1.0, False),
        ("FR", 0.83, 1.31, 0.34, 1.0, False),
        ("RL", -0.83, -1.31, 0.34, -1.0, True),
        ("RR", 0.83, -1.31, 0.34, 1.0, True),
    ]

    for tag, wx, wy, wz, side_sign, is_rear in wheel_specs:
        hub = bpy.data.objects.new(f"Wheel_Hub_{tag}", None)
        bpy.context.collection.objects.link(hub)
        hub.parent = root
        hub.location = (wx, wy, wz)

        # 1. Stationary multi-piston brake caliper (child of Wheel_Hub_*, NEVER rotates with wheel!)
        cal_mesh = bpy.data.meshes.new(f"Caliper_{tag}")
        cal_obj = bpy.data.objects.new(f"Caliper_{tag}", cal_mesh)
        bpy.context.collection.objects.link(cal_obj)
        cal_obj.parent = hub
        cal_obj.data.materials.append(mat_caliper)
        bm_c = bmesh.new()
        # Placed towards rear of front rotor / front of rear rotor
        cy_off = -0.145 if not is_rear else 0.145
        add_beveled_box(bm_c, (side_sign * 0.045, cy_off, 0.045), (0.088, 0.095, 0.165), bevel_w=0.016, segments=2, mat_idx=0)
        add_beveled_box(bm_c, (side_sign * 0.075, cy_off, 0.045), (0.032, 0.070, 0.130), bevel_w=0.008, segments=2, mat_idx=0)
        bmesh.ops.recalc_face_normals(bm_c, faces=bm_c.faces[:])
        bm_c.to_mesh(cal_mesh)
        bm_c.free()

        # 2. Smoke socket on rear hubs
        if is_rear:
            smoke_empty = bpy.data.objects.new(f"Socket_Smoke_{tag}", None)
            bpy.context.collection.objects.link(smoke_empty)
            smoke_empty.parent = hub
            smoke_empty.location = (0.0, -0.11, -0.26)

        # 3. Rotating Wheel_{tag} (Lathe 48x14 tire + V-tread + concave 48-seg deep-dish rim + slotted brake disc)
        w_mesh = bpy.data.meshes.new(f"Wheel_{tag}")
        w_obj = bpy.data.objects.new(f"Wheel_{tag}", w_mesh)
        bpy.context.collection.objects.link(w_obj)
        w_obj.parent = hub
        w_obj.location = (0.0, 0.0, 0.0)
        for m in (mat_tire, mat_alloy, mat_chrome_lip, mat_rim_inner, mat_disc):
            w_obj.data.materials.append(m)

        bm_w = bmesh.new()
        n_rad = 48
        half_w = 0.145 if is_rear else 0.132

        # 14-point tire cross-section profile (x_axial, radius) with sidewall bulge, rim protector bead & 3 tread grooves
        tire_prof = [
            (-half_w * 0.88, 0.222),
            (-half_w * 0.96, 0.245),
            (-half_w * 1.03, 0.285),
            (-half_w * 0.98, 0.326),
            (-half_w * 0.80, 0.340),
            (-half_w * 0.44, 0.340),
            (-half_w * 0.38, 0.331),  # Groove 1
            (-half_w * 0.32, 0.340),
            (-half_w * 0.04, 0.340),
            (0.0,            0.331),  # Center groove 2
            (half_w * 0.04,  0.340),
            (half_w * 0.32,  0.340),
            (half_w * 0.38,  0.331),  # Groove 3
            (half_w * 0.44,  0.340),
            (half_w * 0.80,  0.340),
            (half_w * 0.98,  0.326),
            (half_w * 1.03,  0.285),
            (half_w * 0.96,  0.245),
            (half_w * 0.88,  0.222),
        ]
        # Lathe tire around X axis (wheel spin axis in Blender is X!)
        t_rings = []
        for ai in range(n_rad):
            ang = 2.0 * math.pi * ai / n_rad
            ca, sa = math.cos(ang), math.sin(ang)
            ring = [bm_w.verts.new((px, ca * pr, sa * pr)) for (px, pr) in tire_prof]
            t_rings.append(ring)
        np_t = len(tire_prof)
        for ai in range(n_rad):
            r0 = t_rings[ai]
            r1 = t_rings[(ai + 1) % n_rad]
            for pi in range(np_t - 1):
                f = bm_w.faces.new((r0[pi], r0[pi + 1], r1[pi + 1], r1[pi]))
                f.material_index = 0
                f.smooth = True

        # 16 wide V-tread blocks (>= 3.5 cm wide, zero 1px moire!)
        for bi in range(16):
            ang = 2.0 * math.pi * bi / 16.0
            for side_b in (-1.0, 1.0):
                b_rot = Matrix.Rotation(ang + side_b * 0.06, 4, "X")
                b_pos = b_rot @ Vector((side_b * half_w * 0.58, 0.338, 0.0))
                ret = bmesh.ops.create_cube(bm_w, size=1.0)
                bmesh.ops.transform(
                    bm_w,
                    matrix=Matrix.Translation(b_pos)
                    @ b_rot
                    @ Matrix.Rotation(side_b * 0.28, 4, "Y")
                    @ Matrix.Diagonal((half_w * 0.52, 0.010, 0.055, 1.0)),
                    verts=ret["verts"],
                )
                for f in {f for v in ret["verts"] for f in v.link_faces}:
                    f.material_index = 0

        # Concave deep-dish 48-seg alloy rim barrel (outer chrome lip + dark inner barrel)
        lip_prof = [
            (side_sign * half_w * 0.88, 0.226),
            (side_sign * half_w * 0.93, 0.214),
            (side_sign * half_w * 0.45, 0.205),
            (-side_sign * half_w * 0.86, 0.202),
            (-side_sign * half_w * 0.86, 0.222),
        ]
        l_rings = []
        for ai in range(n_rad):
            ang = 2.0 * math.pi * ai / n_rad
            ca, sa = math.cos(ang), math.sin(ang)
            l_rings.append([bm_w.verts.new((px, ca * pr, sa * pr)) for (px, pr) in lip_prof])
        for ai in range(n_rad):
            r0 = l_rings[ai]
            r1 = l_rings[(ai + 1) % n_rad]
            for pi in range(len(lip_prof) - 1):
                f = bm_w.faces.new((r0[pi], r0[pi + 1], r1[pi + 1], r1[pi]) if side_sign > 0 else (r1[pi], r1[pi + 1], r0[pi + 1], r0[pi]))
                f.material_index = 2 if pi < 2 else 3
                f.smooth = True

        # Center hub + centerlock nut + 5 lug bolts
        rot_y = Matrix.Rotation(math.radians(90.0), 4, "Y")
        hub_ret = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=24, radius1=0.068, radius2=0.060, depth=0.055)
        bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.072, 0.0, 0.0)) @ rot_y, verts=hub_ret["verts"])
        for f in {f for v in hub_ret["verts"] for f in v.link_faces}:
            f.material_index = 1
            f.smooth = True

        nut_ret = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=6, radius1=0.026, radius2=0.022, depth=0.025)
        bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.102, 0.0, 0.0)) @ rot_y, verts=nut_ret["verts"])
        for f in {f for v in nut_ret["verts"] for f in v.link_faces}:
            f.material_index = 2

        for li in range(5):
            lang = 2.0 * math.pi * li / 5.0
            lug = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=8, radius1=0.010, radius2=0.010, depth=0.022)
            bmesh.ops.transform(
                bm_w,
                matrix=Matrix.Translation((side_sign * 0.095, math.cos(lang) * 0.044, math.sin(lang) * 0.044)) @ rot_y,
                verts=lug["verts"],
            )
            for f in {f for v in lug["verts"] for f in v.link_faces}:
                f.material_index = 2

        # Variant-specific concave alloy spokes
        if rim_style == "y_spoke":
            # 5 twin Y-spokes (10 outer arms)
            for si in range(5):
                base_ang = 2.0 * math.pi * si / 5.0
                for split in (-0.16, 0.16):
                    ang = base_ang + split
                    sp_rot = Matrix.Rotation(ang, 4, "X")
                    add_beveled_box(
                        bm_w,
                        (side_sign * 0.092, math.cos(ang) * 0.132, math.sin(ang) * 0.132),
                        (0.022, 0.155, 0.024),
                        bevel_w=0.004,
                        segments=1,
                        mat_idx=1,
                        rot_euler=(ang, side_sign * 0.16, 0.0),
                    )
        elif rim_style == "turbine":
            # 6 twin swept turbine blades
            for si in range(6):
                base_ang = 2.0 * math.pi * si / 6.0
                for sub in (-0.09, 0.09):
                    ang = base_ang + sub
                    add_beveled_box(
                        bm_w,
                        (side_sign * 0.090, math.cos(ang) * 0.132, math.sin(ang) * 0.132),
                        (0.022, 0.160, 0.026),
                        bevel_w=0.004,
                        segments=1,
                        mat_idx=1,
                        rot_euler=(ang + 0.18, side_sign * 0.14, 0.0),
                    )
        else:
            # Aero-Turbofan disc + 12 cooling vanes
            fan = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=32, radius1=0.195, radius2=0.195, depth=0.016)
            bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.092, 0.0, 0.0)) @ rot_y, verts=fan["verts"])
            for f in {f for v in fan["verts"] for f in v.link_faces}:
                f.material_index = 1
                f.smooth = True
            for si in range(12):
                ang = 2.0 * math.pi * si / 12.0
                add_beveled_box(
                    bm_w,
                    (side_sign * 0.104, math.cos(ang) * 0.140, math.sin(ang) * 0.140),
                    (0.014, 0.105, 0.018),
                    bevel_w=0.003,
                    segments=1,
                    mat_idx=2,
                    rot_euler=(ang + 0.25, 0.0, 0.0),
                )

        # Metallic ventilated & slotted brake disc (rotates with wheel!)
        disc_ret = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=36, radius1=0.172, radius2=0.172, depth=0.024)
        bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.030, 0.0, 0.0)) @ rot_y, verts=disc_ret["verts"])
        for f in {f for v in disc_ret["verts"] for f in v.link_faces}:
            f.material_index = 4
            f.smooth = True

        bmesh.ops.recalc_face_normals(bm_w, faces=bm_w.faces[:])
        bm_w.to_mesh(w_mesh)
        bm_w.free()


def build_car(variant_name):
    cfg = VARIANTS[variant_name]
    reset_scene()

    mat_paint = make_pbr_mat(f"CarPaint_{variant_name}", cfg["paint"], roughness=0.18, metallic=0.10, clearcoat=1.0, clearcoat_roughness=0.04)
    mat_accent = make_pbr_mat(f"CarAccent_{variant_name}", cfg["accent"], roughness=0.19, metallic=0.14, clearcoat=1.0, clearcoat_roughness=0.05)
    mat_carbon = make_pbr_mat("Carbon_Trim", "#15181E", roughness=0.38, metallic=0.18)
    mat_wheelwell = make_pbr_mat("Wheelwell_Dark", "#0C0E12", roughness=0.90, metallic=0.0)
    mat_glass = make_pbr_mat("Glass_Tinted", "#0E1622", roughness=0.04, metallic=0.0, transmission=0.68, ior=1.52)
    mat_interior = make_pbr_mat("Interior_Dark", "#14161D", roughness=0.82)
    mat_helmet = make_pbr_mat("Driver_Helmet", "#E8EEF5", roughness=0.18, clearcoat=0.9)
    mat_dash_led = make_pbr_mat("Dashboard_Glow", "#28D8FF", roughness=0.20, emissive_hex="#28D8FF", emissive_strength=1.4)
    mat_headlight = make_pbr_mat("Headlight_DRL_LED", "#E8F6FF", roughness=0.10, emissive_hex="#E8F6FF", emissive_strength=2.2)
    mat_taillight = make_pbr_mat("LED_Taillight_Cyan", "#1AE8FF", roughness=0.12, emissive_hex="#1CEBFF", emissive_strength=1.65)
    mat_brakelight = make_pbr_mat("LED_Brakelight_Red", "#FF1E2D", roughness=0.12, emissive_hex="#FF1E2D", emissive_strength=1.4)
    mat_plate = make_pbr_mat("Plate_White", "#E6EAF0", roughness=0.35)
    mat_chrome = make_pbr_mat("Exhaust_Titanium", "#CFD6DF", roughness=0.16, metallic=0.94)
    mat_tire = make_pbr_mat("Tire_Rubber", "#1A1C21", roughness=0.76)
    mat_alloy = make_pbr_mat("Rim_Alloy", "#D6DDE6", roughness=0.20, metallic=0.90)
    mat_chrome_lip = make_pbr_mat("Rim_DeepDish_Chrome", "#E8EEF5", roughness=0.10, metallic=0.96)
    mat_rim_inner = make_pbr_mat("Rim_Inner_Dark", "#1D2028", roughness=0.45, metallic=0.65)
    mat_disc = make_pbr_mat("Brake_Disc_Steel", "#B8C0C8", roughness=0.28, metallic=0.90)
    mat_caliper = make_pbr_mat(f"Brake_Caliper_{variant_name}", cfg["caliper"], roughness=0.28, metallic=0.35)

    root = bpy.data.objects.new("Car_Root", None)
    bpy.context.collection.objects.link(root)

    chassis = bpy.data.objects.new("Chassis_Sprung", None)
    bpy.context.collection.objects.link(chassis)
    chassis.parent = root
    chassis.location = (0.0, 0.0, 0.0)

    # 1. Sculpted Body_Mesh under Chassis_Sprung
    build_sculpted_body(chassis, (mat_paint, mat_accent, mat_carbon, mat_plate, mat_chrome, mat_wheelwell), cfg)

    # 2. Glass_Mesh under Chassis_Sprung
    glass_mesh = bpy.data.meshes.new("Glass_Mesh")
    glass_obj = bpy.data.objects.new("Glass_Mesh", glass_mesh)
    bpy.context.collection.objects.link(glass_obj)
    glass_obj.parent = chassis
    glass_obj.data.materials.append(mat_glass)
    bm_g = bmesh.new()
    g_sections = [
        (-1.28, 0.64, 0.94, 1.075),
        (-0.85, 0.61, 0.93, 1.225),
        (-0.45, 0.58, 0.92, 1.278),
        (0.24,  0.57, 0.90, 1.285),
        (0.62,  0.63, 0.88, 1.095),
        (0.92,  0.69, 0.86, 0.905),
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
            if pi == 1 and ri in (2,):  # Keep painted roof panel visible
                continue
            if pi == 3:
                continue
            f = bm_g.faces.new((r0[pi], r0[pn], r1[pn], r1[pi]))
            f.material_index = 0
            f.smooth = True
    bm_g.faces.new(list(reversed(g_rings[0]))).material_index = 0
    bm_g.faces.new(g_rings[-1]).material_index = 0
    bmesh.ops.recalc_face_normals(bm_g, faces=bm_g.faces[:])
    bm_g.to_mesh(glass_mesh)
    bm_g.free()

    # 3. Detailed Interior_Silhouette (2 bolstered bucket seats, steering wheel, driver helmet)
    int_mesh = bpy.data.meshes.new("Interior_Silhouette")
    int_obj = bpy.data.objects.new("Interior_Silhouette", int_mesh)
    bpy.context.collection.objects.link(int_obj)
    int_obj.parent = chassis
    int_obj.data.materials.append(mat_interior)
    int_obj.data.materials.append(mat_helmet)
    bm_i = bmesh.new()
    for sx in (-0.34, 0.34):
        # Bucket seat back + side bolsters + headrest
        add_beveled_box(bm_i, (sx, -0.16, 0.86), (0.36, 0.12, 0.56), bevel_w=0.025, mat_idx=0, rot_euler=(-0.18, 0.0, 0.0))
        add_beveled_box(bm_i, (sx - 0.19, -0.10, 0.80), (0.08, 0.24, 0.36), bevel_w=0.018, mat_idx=0)
        add_beveled_box(bm_i, (sx + 0.19, -0.10, 0.80), (0.08, 0.24, 0.36), bevel_w=0.018, mat_idx=0)
        add_beveled_box(bm_i, (sx, 0.04, 0.56), (0.42, 0.44, 0.12), bevel_w=0.02, mat_idx=0)
    # Dashboard + center console
    add_beveled_box(bm_i, (0.0, 0.48, 0.80), (1.18, 0.34, 0.24), bevel_w=0.025, mat_idx=0)
    add_beveled_box(bm_i, (0.0, 0.08, 0.62), (0.20, 0.72, 0.18), bevel_w=0.02, mat_idx=0)
    # Sport steering wheel (left-hand drive)
    sw = bmesh.ops.create_cone(bm_i, cap_ends=True, cap_tris=True, segments=20, radius1=0.14, radius2=0.14, depth=0.032)
    bmesh.ops.transform(bm_i, matrix=Matrix.Translation((-0.34, 0.32, 0.84)) @ Matrix.Rotation(math.radians(72.0), 4, "X"), verts=sw["verts"])
    for f in {f for v in sw["verts"] for f in v.link_faces}:
        f.material_index = 0
        f.smooth = True
    # Driver helmet
    helm = bmesh.ops.create_uvsphere(bm_i, u_segments=18, v_segments=12, radius=0.125)
    bmesh.ops.transform(bm_i, matrix=Matrix.Translation((-0.34, -0.14, 1.07)), verts=helm["verts"])
    for f in {f for v in helm["verts"] for f in v.link_faces}:
        f.material_index = 1
        f.smooth = True
    bmesh.ops.recalc_face_normals(bm_i, faces=bm_i.faces[:])
    bm_i.to_mesh(int_mesh)
    bm_i.free()

    # 4. Dashboard_Emissive
    dash_mesh = bpy.data.meshes.new("Dashboard_Emissive")
    dash_obj = bpy.data.objects.new("Dashboard_Emissive", dash_mesh)
    bpy.context.collection.objects.link(dash_obj)
    dash_obj.parent = chassis
    dash_obj.data.materials.append(mat_dash_led)
    bm_d = bmesh.new()
    add_beveled_box(bm_d, (-0.34, 0.42, 0.85), (0.28, 0.03, 0.075), bevel_w=0.005, mat_idx=0)
    add_beveled_box(bm_d, (0.0, 0.43, 0.82), (0.20, 0.03, 0.085), bevel_w=0.005, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_d, faces=bm_d.faces[:])
    bm_d.to_mesh(dash_mesh)
    bm_d.free()

    # 5. Headlight_LED (DRL brows + projector lenses)
    hl_mesh = bpy.data.meshes.new("Headlight_LED")
    hl_obj = bpy.data.objects.new("Headlight_LED", hl_mesh)
    bpy.context.collection.objects.link(hl_obj)
    hl_obj.parent = chassis
    hl_obj.data.materials.append(mat_headlight)
    bm_hl = bmesh.new()
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_hl, (sx * 0.64, 2.08, 0.605), (0.31, 0.06, 0.024), bevel_w=0.005, mat_idx=0, rot_euler=(-0.18, 0.0, -sx * 0.16))
        add_beveled_box(bm_hl, (sx * 0.58, 2.09, 0.565), (0.10, 0.05, 0.042), bevel_w=0.006, mat_idx=0, rot_euler=(-0.15, 0.0, -sx * 0.12))
    bmesh.ops.recalc_face_normals(bm_hl, faces=bm_hl.faces[:])
    bm_hl.to_mesh(hl_mesh)
    bm_hl.free()

    # 6. Taillight_Cyan_LED (crisp 0.025 m LED lightbar + C-tubes)
    tl_mesh = bpy.data.meshes.new("Taillight_Cyan_LED")
    tl_obj = bpy.data.objects.new("Taillight_Cyan_LED", tl_mesh)
    bpy.context.collection.objects.link(tl_obj)
    tl_obj.parent = chassis
    tl_obj.data.materials.append(mat_taillight)
    bm_tl = bmesh.new()
    add_beveled_box(bm_tl, (0.0, -2.182, 0.725), (1.64, 0.028, 0.025), bevel_w=0.004, mat_idx=0)
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_tl, (sx * 0.64, -2.182, 0.635), (0.36, 0.028, 0.024), bevel_w=0.004, mat_idx=0)
        add_beveled_box(bm_tl, (sx * 0.81, -2.182, 0.680), (0.026, 0.028, 0.115), bevel_w=0.004, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_tl, faces=bm_tl.faces[:])
    bm_tl.to_mesh(tl_mesh)
    bm_tl.free()

    # 7. Brakelight_Red_LED (center third brake strip + inner brake pods)
    bl_mesh = bpy.data.meshes.new("Brakelight_Red_LED")
    bl_obj = bpy.data.objects.new("Brakelight_Red_LED", bl_mesh)
    bpy.context.collection.objects.link(bl_obj)
    bl_obj.parent = chassis
    bl_obj.data.materials.append(mat_brakelight)
    bm_bl = bmesh.new()
    add_beveled_box(bm_bl, (0.0, -2.184, 0.685), (0.52, 0.026, 0.026), bevel_w=0.004, mat_idx=0)
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_bl, (sx * 0.60, -2.184, 0.680), (0.24, 0.026, 0.036), bevel_w=0.005, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_bl, faces=bm_bl.faces[:])
    bm_bl.to_mesh(bl_mesh)
    bm_bl.free()

    # 8. ShadowSkirt_Dark (contact grounding plate under floor)
    sk_mesh = bpy.data.meshes.new("ShadowSkirt_Dark")
    sk_obj = bpy.data.objects.new("ShadowSkirt_Dark", sk_mesh)
    bpy.context.collection.objects.link(sk_obj)
    sk_obj.parent = chassis
    sk_obj.data.materials.append(mat_wheelwell)
    bm_sk = bmesh.new()
    add_beveled_box(bm_sk, (0.0, 0.0, 0.155), (1.68, 3.85, 0.035), bevel_w=0.008, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_sk, faces=bm_sk.faces[:])
    bm_sk.to_mesh(sk_mesh)
    bm_sk.free()

    # 9. Chassis Sockets
    chassis_sockets = [
        ("Socket_Exhaust_L", (-0.46, -2.20, 0.24)),
        ("Socket_Exhaust_R", (0.46, -2.20, 0.24)),
        ("Socket_Headlight_L", (-0.64, 2.12, 0.58)),
        ("Socket_Headlight_R", (0.64, 2.12, 0.58)),
        ("Socket_Taillight_Center", (0.0, -2.20, 0.70)),
    ]
    for s_name, s_pos in chassis_sockets:
        empty = bpy.data.objects.new(s_name, None)
        bpy.context.collection.objects.link(empty)
        empty.parent = chassis
        empty.location = s_pos

    # 10. Decoupled Wheel Assemblies under Car_Root
    build_wheel_assembly(root, (mat_tire, mat_alloy, mat_chrome_lip, mat_rim_inner, mat_disc, mat_caliper), cfg["rim_style"])

    out_path = os.path.join(GAME_DIR, "assets", "models", "car", cfg["filename"])
    prepare_and_export_glb(out_path)
    print(f"Generated high-poly {variant_name} -> {out_path}")


if __name__ == "__main__":
    for v_name in ("coupe", "apex_s", "phantom_r"):
        build_car(v_name)
