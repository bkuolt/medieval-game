"""Hyper-Detail Textured PBR Blender 5.x generator for all 3 Arcade Racer vehicle classes (65k-95k tris):
  - coupe.glb     (Azure GT Coupe)
  - apex_s.glb    (Apex S Drift Spec)
  - phantom_r.glb (Phantom R Prototype)

Full articulated hierarchy under Car_Root (glTF Y-up, forward = -Z; Blender Z-up, forward = +Y):
  Car_Root
   ├── Chassis_Sprung
   │    ├── Body_Mesh (40x28 sculpted + SUBSURF L2 + creases + recessed wheelwells + panel gaps + handles + intercooler)
   │    ├── Glass_Mesh
   │    ├── Headlight_Lens_Glass (transmissive covers over led_matrix_* reflectors)
   │    ├── Aero_Wing_Flap (pivot at rear wing pylon trailing edge)
   │    ├── Wiper_L / Wiper_R (pivots at windshield base)
   │    ├── Driver_Wheel_Rig (centered on steering column)
   │    ├── Driver_Helmet (with tinted visor)
   │    ├── Cooling_Fan (9-blade front radiator fan)
   │    ├── Suspension_Arm_FL/FR/RL/RR (double wishbone + coil spring, pivot at x = +-0.42)
   │    ├── Interior_Silhouette (Alcantara bucket seats, console, paddle shifters, rollcage)
   │    ├── Dashboard_Emissive / Headlight_LED / Taillight_Cyan_LED / Brakelight_Red_LED / ShadowSkirt_Dark
   │    ├── Socket_Exhaust_L/R, Socket_Flame_L/R, Socket_Headlight_L/R, Socket_Taillight_Center
   └── Wheel_Hub_FL / FR / RL / RR
        ├── Caliper_FL / FR / RL / RR (6-piston + bleeder nipple, stationary relative to wheel spin!)
        ├── Brake_Glow_FL / FR / RL / RR (glowing thermal disc overlay, hidden when cold)
        ├── Wheel_FL / FR / RL / RR (64x20 lathe tire w/ tire_* + CNC rim + rotor_* disc + valve + centerlock)
        └── Socket_Smoke_RL / RR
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

from normalize_glb import make_pbr_mat, make_textured_pbr_mat, prepare_and_export_glb, reset_scene
from tex_gen import get_tex_paths


VARIANTS = {
    "coupe": {
        "filename": "coupe.glb",
        "paint": "#F2F6FC",
        "accent": "#08B8F0",
        "caliper": "#08B8F0",
        "spring": "#08B8F0",
        "rim_style": "y_spoke",
        "wing_style": "gt_wing",
        "canards": False,
        "roof_fin": False,
        "rollcage": False,
        "lmp_nose": False,
    },
    "apex_s": {
        "filename": "apex_s.glb",
        "paint": "#F5B81D",
        "accent": "#181B22",
        "caliper": "#F5B81D",
        "spring": "#E83030",
        "rim_style": "turbine",
        "wing_style": "ducktail",
        "canards": True,
        "roof_fin": False,
        "rollcage": True,
        "lmp_nose": False,
    },
    "phantom_r": {
        "filename": "phantom_r.glb",
        "paint": "#E62A38",
        "accent": "#F2F6FC",
        "caliper": "#E62A38",
        "spring": "#F5C428",
        "rim_style": "aero_fan",
        "wing_style": "gt_wing_tall",
        "canards": True,
        "roof_fin": True,
        "rollcage": True,
        "lmp_nose": True,
    },
}


def add_beveled_box(bm, center, size, bevel_w=0.02, segments=2, mat_idx=0, rot_euler=(0.0, 0.0, 0.0), smooth=True):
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
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx
        f.smooth = smooth
    if bevel_w > 0.0:
        edges = list({e for v in verts for e in v.link_edges})
        res = bmesh.ops.bevel(bm, geom=edges, offset=bevel_w, segments=segments, affect="EDGES", clamp_overlap=True)
        for f in res.get("faces", []):
            f.material_index = mat_idx
            f.smooth = smooth


def smooth_step(edge0, edge1, x):
    denom = edge1 - edge0
    if abs(denom) < 1e-6:
        return 0.0 if x < edge0 else 1.0
    t = max(0.0, min(1.0, (x - edge0) / denom))
    return t * t * (3.0 - 2.0 * t)


def apply_subsurf_to_object(obj, levels=2):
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


def make_child_mesh(name, materials, parent, location=(0.0, 0.0, 0.0)):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj.parent = parent
    obj.location = location
    for m in materials:
        obj.data.materials.append(m)
    return obj, mesh


def eval_body_section(y, lmp_nose=False):
    u = (y + 2.175) / 4.35
    hw_base = 0.90 + 0.05 * math.sin(u * math.pi)
    rear_taper = smooth_step(0.0, 0.14, u)
    front_taper = smooth_step(1.0, 0.82, u)
    hw_b = hw_base * (0.91 + 0.09 * rear_taper) * (0.87 + 0.13 * front_taper)
    rear_haunch = math.exp(-((y + 1.31) / 0.52) ** 2) * 0.068
    front_haunch = math.exp(-((y - 1.31) / 0.50) ** 2) * 0.050
    hw_m = hw_b + 0.025 + rear_haunch + front_haunch
    z_b = 0.185 + 0.055 * (1.0 - smooth_step(0.0, 0.12, u))
    z_m = 0.88 - 0.14 * smooth_step(0.45, 0.92, u) - (0.14 if not lmp_nose else 0.18) * smooth_step(0.84, 1.0, u)
    z_m += rear_haunch * 0.45 + front_haunch * 0.35
    cab_rear = smooth_step(-1.18, -0.32, y)
    cab_front = smooth_step(0.96, 0.24, y)
    cab_mask = cab_rear * cab_front
    roof_h = 1.185 if not lmp_nose else 1.160
    hood_h = z_m + 0.035 + 0.025 * math.exp(-((y - 1.40) / 0.45) ** 2)
    z_top = hood_h + (roof_h - hood_h) * cab_mask
    hw_top = 0.72 * (1.0 - 0.18 * cab_mask) * (0.90 + 0.10 * front_taper)
    powerdome = 0.030 * math.exp(-((y - 1.35) / 0.55) ** 2) * (1.0 - cab_mask)
    return hw_b, hw_m, z_b, z_m, z_top, hw_top, powerdome, cab_mask


def build_sculpted_body(parent, mats, cfg):
    """Build 40-section x 28-point sculpted body with SUBSURF L2, creases, panel gaps, handles, intercooler & aero."""
    mat_paint, mat_accent, mat_carbon, mat_plate, mat_chrome, mat_wheelwell, mat_gap = mats
    body_obj, body_mesh = make_child_mesh(
        "Body_Mesh", (mat_paint, mat_accent, mat_carbon, mat_plate, mat_chrome, mat_wheelwell, mat_gap), parent
    )

    bm = bmesh.new()
    crease_layer = bm.edges.layers.float.get("crease_edge") or bm.edges.layers.float.new("crease_edge")

    # 40 longitudinal stations
    y_stations = []
    for i in range(40):
        t = i / 39.0
        y_stations.append(-2.175 + t * 4.35)

    rings = []
    # 28 cross-section points
    for y in y_stations:
        hw_b, hw_m, z_b, z_m, z_top, hw_top, dome, cab_mask = eval_body_section(y, cfg["lmp_nose"])
        arch_recess = 0.0
        for wy in (-1.31, 1.31):
            dy = abs(y - wy)
            if dy < 0.44:
                arch_t = math.sqrt(max(0.0, 1.0 - (dy / 0.44) ** 2))
                arch_recess = max(arch_recess, arch_t)

        intake_t = math.exp(-((y + 0.18) / 0.42) ** 2) * 0.048
        hw_sill = hw_b - arch_recess * 0.34
        hw_low = hw_b + 0.02 - intake_t - arch_recess * 0.32
        z_arch_low = z_b + arch_recess * 0.42
        z_arch_mid = z_b + 0.20 + arch_recess * 0.32
        hw_flank = hw_m - intake_t * 0.65 - arch_recess * 0.06
        hw_sh = hw_m * 0.95
        z_belt = z_m
        z_sh = z_m + (z_top - z_m) * 0.24

        pts = [
            (-hw_sill * 0.72, y, z_b),                                     # 0
            (-hw_sill * 0.92, y, z_b + (z_arch_low - z_b) * 0.45),         # 1
            (-hw_sill, y, z_arch_low),                                     # 2
            (-hw_low, y, z_arch_mid),                                      # 3
            (-hw_flank * 0.99, y, z_b + (z_belt - z_b) * 0.56),            # 4
            (-hw_flank, y, z_b + (z_belt - z_b) * 0.78),                   # 5
            (-hw_m, y, z_belt),                                            # 6 crease
            (-hw_sh, y, z_sh),                                             # 7
            (-hw_top, y, z_top - 0.015),                                   # 8 crease
            (-hw_top * 0.72, y, z_top + 0.004),                            # 9
            (-hw_top * 0.48, y, z_top + 0.010),                            # 10
            (-0.18, y, z_top + 0.015 + dome * 0.7),                        # 11 crease
            (-0.06, y, z_top + 0.018 + dome),                              # 12
            (0.00, y, z_top + 0.020 + dome),                               # 13
            (0.06, y, z_top + 0.018 + dome),                               # 14
            (0.18, y, z_top + 0.015 + dome * 0.7),                         # 15 crease
            (hw_top * 0.48, y, z_top + 0.010),                             # 16
            (hw_top * 0.72, y, z_top + 0.004),                             # 17
            (hw_top, y, z_top - 0.015),                                    # 18 crease
            (hw_sh, y, z_sh),                                              # 19
            (hw_m, y, z_belt),                                             # 20 crease
            (hw_flank, y, z_b + (z_belt - z_b) * 0.78),                    # 21
            (hw_flank * 0.99, y, z_b + (z_belt - z_b) * 0.56),             # 22
            (hw_low, y, z_arch_mid),                                       # 23
            (hw_sill, y, z_arch_low),                                      # 24
            (hw_sill * 0.92, y, z_b + (z_arch_low - z_b) * 0.45),          # 25
            (hw_sill * 0.72, y, z_b),                                      # 26
            (0.0, y, z_b - 0.012),                                         # 27
        ]
        rings.append([bm.verts.new(p) for p in pts])

    n_pts = len(rings[0])
    crease_idx = {6, 8, 11, 15, 18, 20}
    for ri in range(len(rings) - 1):
        r0, r1 = rings[ri], rings[ri + 1]
        y_mid = 0.5 * (y_stations[ri] + y_stations[ri + 1])
        in_arch = min(abs(y_mid - 1.31), abs(y_mid + 1.31)) < 0.42
        for pi in range(n_pts):
            pn = (pi + 1) % n_pts
            f = bm.faces.new((r0[pi], r0[pn], r1[pn], r1[pi]))
            f.smooth = True
            if pi in (11, 14):
                f.material_index = 1
            elif pi in (0, 26, 27):
                f.material_index = 2
            elif in_arch and pi in (1, 2, 3, 22, 23, 24, 25):
                f.material_index = 5
            else:
                f.material_index = 0

    for ri in range(len(rings) - 1):
        for pi in crease_idx:
            e = bm.edges.get((rings[ri][pi], rings[ri + 1][pi]))
            if e is not None:
                e[crease_layer] = 0.90

    bm.faces.new(list(reversed(rings[0]))).material_index = 0
    bm.faces.new(rings[-1]).material_index = 0
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bm.to_mesh(body_mesh)
    bm.free()

    # SUBSURF Level 2 for razor-smooth showcar reflections!
    apply_subsurf_to_object(body_obj, levels=2)

    # Crisp mechanical/aero/panel-gap details
    bm2 = bmesh.new()
    bm2.from_mesh(body_obj.data)

    # Wheelwell dark liners + widebody arch lips
    for sx in (-1.0, 1.0):
        for wy in (-1.31, 1.31):
            arch_segs = 28
            r_in = 0.42
            r_lip = 0.456
            x_outer = sx * 0.968
            x_inner = sx * (0.968 - 0.36)
            for si in range(arch_segs):
                a0 = math.pi * (si / arch_segs)
                a1 = math.pi * ((si + 1) / arch_segs)
                y0, z0 = wy + math.cos(a0) * r_in, 0.34 + math.sin(a0) * r_in
                y1, z1 = wy + math.cos(a1) * r_in, 0.34 + math.sin(a1) * r_in
                v0, v1 = bm2.verts.new((x_outer, y0, z0)), bm2.verts.new((x_outer, y1, z1))
                v2, v3 = bm2.verts.new((x_inner, y1, z1)), bm2.verts.new((x_inner, y0, z0))
                f = bm2.faces.new((v0, v1, v2, v3) if sx > 0 else (v1, v0, v3, v2))
                f.material_index = 5
                f.smooth = True

                ly0, lz0 = wy + math.cos(a0) * r_lip, 0.34 + math.sin(a0) * r_lip
                ly1, lz1 = wy + math.cos(a1) * r_lip, 0.34 + math.sin(a1) * r_lip
                lv0, lv1 = bm2.verts.new((x_outer, y0, z0)), bm2.verts.new((x_outer, y1, z1))
                lv2, lv3 = bm2.verts.new((sx * 0.992, ly1, lz1)), bm2.verts.new((sx * 0.992, ly0, lz0))
                fl = bm2.faces.new((lv1, lv0, lv3, lv2) if sx > 0 else (lv0, lv1, lv2, lv3))
                fl.material_index = 0
                fl.smooth = True

        # Side skirts + aero blade + door panel gaps (4 mm dark seam!) + flush metal door handles
        add_beveled_box(bm2, (sx * 0.94, 0.0, 0.20), (0.095, 1.72, 0.065), bevel_w=0.015, mat_idx=2)
        add_beveled_box(bm2, (sx * 0.955, 0.0, 0.265), (0.036, 1.62, 0.042), bevel_w=0.008, mat_idx=1)
        add_beveled_box(bm2, (sx * 0.955, 0.68, 0.56), (0.012, 0.008, 0.56), bevel_w=0.0, mat_idx=6, smooth=False)
        add_beveled_box(bm2, (sx * 0.955, -0.68, 0.58), (0.012, 0.008, 0.58), bevel_w=0.0, mat_idx=6, smooth=False)
        add_beveled_box(bm2, (sx * 0.962, -0.34, 0.78), (0.028, 0.145, 0.032), bevel_w=0.006, mat_idx=4)

        # Hood seam lines & racing hood latches
        add_beveled_box(bm2, (sx * 0.44, 1.50, 0.80), (0.008, 1.05, 0.012), bevel_w=0.0, mat_idx=6, smooth=False)
        add_beveled_box(bm2, (sx * 0.42, 1.88, 0.675), (0.045, 0.060, 0.014), bevel_w=0.003, mat_idx=4)

        # Side mirrors
        add_beveled_box(bm2, (sx * 0.94, 0.54, 0.90), (0.21, 0.14, 0.075), bevel_w=0.022, mat_idx=0)
        add_beveled_box(bm2, (sx * 0.84, 0.56, 0.845), (0.10, 0.06, 0.045), bevel_w=0.010, mat_idx=2, rot_euler=(0.0, sx * 0.35, 0.0))

        # Headlight housing bezels + titanium splitter tie-rods
        add_beveled_box(bm2, (sx * 0.64, 2.02, 0.58), (0.34, 0.24, 0.11), bevel_w=0.018, mat_idx=2, rot_euler=(-0.18, 0.0, -sx * 0.14))
        add_beveled_box(bm2, (sx * 0.52, 2.18, 0.255), (0.016, 0.016, 0.19), bevel_w=0.003, mat_idx=4, rot_euler=(0.24, 0.0, 0.0))

    # Front splitter + wide grille + honeycomb slats + visible aluminum intercooler behind grille!
    add_beveled_box(bm2, (0.0, 2.16, 0.165), (1.90, 0.24, 0.045), bevel_w=0.012, mat_idx=2)
    add_beveled_box(bm2, (0.0, 2.10, 0.33), (1.16, 0.08, 0.18), bevel_w=0.008, mat_idx=4)  # Intercooler core
    for gx in (-0.48, -0.32, -0.16, 0.0, 0.16, 0.32, 0.48):
        add_beveled_box(bm2, (gx, 2.155, 0.33), (0.02, 0.028, 0.18), bevel_w=0.002, mat_idx=2)
    for gz in (0.27, 0.33, 0.39):
        add_beveled_box(bm2, (0.0, 2.155, gz), (1.26, 0.028, 0.018), bevel_w=0.002, mat_idx=2)
    if cfg["canards"]:
        for sx in (-1.0, 1.0):
            add_beveled_box(bm2, (sx * 0.88, 2.04, 0.31), (0.18, 0.24, 0.024), bevel_w=0.005, mat_idx=2, rot_euler=(0.18, sx * 0.20, -sx * 0.18))
            add_beveled_box(bm2, (sx * 0.90, 1.98, 0.41), (0.14, 0.20, 0.022), bevel_w=0.005, mat_idx=2, rot_euler=(0.22, sx * 0.24, -sx * 0.18))

    # Roof shark-fin antenna + optional LMP roof fin
    add_beveled_box(bm2, (0.0, -0.78, 1.315), (0.024, 0.18, 0.068), bevel_w=0.006, mat_idx=2, rot_euler=(-0.18, 0.0, 0.0))
    if cfg["roof_fin"]:
        add_beveled_box(bm2, (0.0, -1.08, 1.24), (0.032, 1.25, 0.24), bevel_w=0.006, mat_idx=1, rot_euler=(0.12, 0.0, 0.0))

    # Rear carbon diffuser + 6 vertical fins + license plate
    add_beveled_box(bm2, (0.0, -2.14, 0.235), (1.72, 0.18, 0.19), bevel_w=0.016, mat_idx=2)
    for fx in (-0.42, -0.25, -0.08, 0.08, 0.25, 0.42):
        add_beveled_box(bm2, (fx, -2.18, 0.22), (0.024, 0.15, 0.17), bevel_w=0.005, mat_idx=2)
    add_beveled_box(bm2, (0.0, -2.185, 0.50), (0.44, 0.024, 0.155), bevel_w=0.004, mat_idx=3)

    # Rear wing pylons (fixed to body; Aero_Wing_Flap is a separate articulated child node!)
    if cfg["wing_style"] != "ducktail":
        wing_z = 1.15 if cfg["wing_style"] == "gt_wing_tall" else 1.09
        wing_h = 0.32 if cfg["wing_style"] == "gt_wing_tall" else 0.26
        add_beveled_box(bm2, (-0.42, -1.94, wing_z - wing_h * 0.5), (0.038, 0.18, wing_h), bevel_w=0.008, mat_idx=2)
        add_beveled_box(bm2, (0.42, -1.94, wing_z - wing_h * 0.5), (0.038, 0.18, wing_h), bevel_w=0.008, mat_idx=2)
    else:
        add_beveled_box(bm2, (0.0, -2.06, 0.93), (1.68, 0.22, 0.12), bevel_w=0.020, mat_idx=2, rot_euler=(-0.38, 0.0, 0.0))

    # Twin titanium exhaust pipes + inner perforated screen
    for ex in (-0.46, 0.46):
        rot_x = Matrix.Rotation(math.radians(90.0), 4, "X")
        ret = bmesh.ops.create_cone(bm2, cap_ends=True, cap_tris=True, segments=32, radius1=0.068, radius2=0.068, depth=0.18)
        bmesh.ops.transform(bm2, matrix=Matrix.Translation((ex, -2.18, 0.24)) @ rot_x, verts=ret["verts"])
        for f in {f for v in ret["verts"] for f in v.link_faces}:
            f.material_index = 4
            f.smooth = True
        bore = bmesh.ops.create_cone(bm2, cap_ends=True, cap_tris=True, segments=28, radius1=0.052, radius2=0.052, depth=0.04)
        bmesh.ops.transform(bm2, matrix=Matrix.Translation((ex, -2.256, 0.24)) @ rot_x, verts=bore["verts"])
        for f in {f for v in bore["verts"] for f in v.link_faces}:
            f.material_index = 6

    bmesh.ops.recalc_face_normals(bm2, faces=bm2.faces[:])
    bm2.to_mesh(body_obj.data)
    bm2.free()
    return body_obj


def build_wheel_assembly(root, mats, rim_style):
    """Build 4 decoupled Wheel_Hub_* -> Caliper_* + Brake_Glow_* + Wheel_* (64x20 lathe tire + textured rotor_*)."""
    mat_tire, mat_alloy, mat_chrome_lip, mat_rim_inner, mat_disc, mat_caliper, mat_brake_glow = mats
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

        # 1. Stationary 6-piston brake caliper + bleeder nipple
        cal_obj, cal_mesh = make_child_mesh(f"Caliper_{tag}", [mat_caliper, mat_chrome_lip], hub)
        bm_c = bmesh.new()
        cy_off = -0.145 if not is_rear else 0.145
        add_beveled_box(bm_c, (side_sign * 0.045, cy_off, 0.045), (0.090, 0.098, 0.172), bevel_w=0.016, segments=2, mat_idx=0)
        add_beveled_box(bm_c, (side_sign * 0.075, cy_off, 0.045), (0.032, 0.074, 0.138), bevel_w=0.008, segments=2, mat_idx=0)
        # Bleeder nipple + piston ribs
        add_beveled_box(bm_c, (side_sign * 0.050, cy_off, 0.140), (0.018, 0.018, 0.022), bevel_w=0.004, segments=1, mat_idx=1)
        bmesh.ops.recalc_face_normals(bm_c, faces=bm_c.faces[:])
        bm_c.to_mesh(cal_mesh)
        bm_c.free()

        # 2. Glowing thermal brake disc ring (visible = false when cold!)
        glow_obj, glow_mesh = make_child_mesh(f"Brake_Glow_{tag}", [mat_brake_glow], hub)
        bm_bg = bmesh.new()
        rot_y = Matrix.Rotation(math.radians(90.0), 4, "Y")
        glow_ret = bmesh.ops.create_cone(bm_bg, cap_ends=True, cap_tris=True, segments=36, radius1=0.175, radius2=0.175, depth=0.030)
        bmesh.ops.transform(bm_bg, matrix=Matrix.Translation((side_sign * 0.030, 0.0, 0.0)) @ rot_y, verts=glow_ret["verts"])
        for f in bm_bg.faces:
            f.material_index = 0
            f.smooth = True
        bmesh.ops.recalc_face_normals(bm_bg, faces=bm_bg.faces[:])
        bm_bg.to_mesh(glow_mesh)
        bm_bg.free()

        if is_rear:
            smoke_empty = bpy.data.objects.new(f"Socket_Smoke_{tag}", None)
            bpy.context.collection.objects.link(smoke_empty)
            smoke_empty.parent = hub
            smoke_empty.location = (0.0, -0.11, -0.26)

        # 3. Rotating Wheel_{tag}: 64x20 lathe tire + tread + concave rim + textured rotor + valve stem
        w_obj, w_mesh = make_child_mesh(
            f"Wheel_{tag}", (mat_tire, mat_alloy, mat_chrome_lip, mat_rim_inner, mat_disc), hub
        )
        bm_w = bmesh.new()
        n_rad = 64
        half_w = 0.145 if is_rear else 0.132
        tire_prof = [
            (-half_w * 0.88, 0.222),
            (-half_w * 0.94, 0.238),
            (-half_w * 0.99, 0.262),
            (-half_w * 1.03, 0.288),
            (-half_w * 0.98, 0.326),
            (-half_w * 0.80, 0.340),
            (-half_w * 0.44, 0.340),
            (-half_w * 0.38, 0.331),
            (-half_w * 0.32, 0.340),
            (-half_w * 0.04, 0.340),
            (0.0,            0.331),
            (half_w * 0.04,  0.340),
            (half_w * 0.32,  0.340),
            (half_w * 0.38,  0.331),
            (half_w * 0.44,  0.340),
            (half_w * 0.80,  0.340),
            (half_w * 0.98,  0.326),
            (half_w * 1.03,  0.288),
            (half_w * 0.99,  0.262),
            (half_w * 0.88,  0.222),
        ]
        t_rings = []
        uv_layer = bm_w.loops.layers.uv.new("UVMap")
        for ai in range(n_rad):
            ang = 2.0 * math.pi * ai / n_rad
            ca, sa = math.cos(ang), math.sin(ang)
            t_rings.append([bm_w.verts.new((px, ca * pr, sa * pr)) for (px, pr) in tire_prof])
        np_t = len(tire_prof)
        for ai in range(n_rad):
            ai_n = (ai + 1) % n_rad
            r0, r1 = t_rings[ai], t_rings[ai_n]
            v0, v1 = ai / n_rad, (ai + 1) / n_rad
            for pi in range(np_t - 1):
                u0, u1 = pi / (np_t - 1), (pi + 1) / (np_t - 1)
                f = bm_w.faces.new((r0[pi], r0[pi + 1], r1[pi + 1], r1[pi]))
                f.material_index = 0
                f.smooth = True
                for lp, uv in zip(f.loops, ((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
                    lp[uv_layer].uv = uv

        # Rim barrel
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
            r0, r1 = l_rings[ai], l_rings[(ai + 1) % n_rad]
            for pi in range(len(lip_prof) - 1):
                f = bm_w.faces.new((r0[pi], r0[pi + 1], r1[pi + 1], r1[pi]) if side_sign > 0 else (r1[pi], r1[pi + 1], r0[pi + 1], r0[pi]))
                f.material_index = 2 if pi < 2 else 3
                f.smooth = True

        # Valve stem
        add_beveled_box(bm_w, (side_sign * half_w * 0.80, 0.205, 0.0), (0.014, 0.014, 0.014), bevel_w=0.003, segments=1, mat_idx=2)

        # Hub + centerlock + 5 lug bolts
        hub_ret = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=32, radius1=0.068, radius2=0.060, depth=0.055)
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
            lug = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=10, radius1=0.010, radius2=0.010, depth=0.022)
            bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.095, math.cos(lang) * 0.044, math.sin(lang) * 0.044)) @ rot_y, verts=lug["verts"])
            for f in {f for v in lug["verts"] for f in v.link_faces}:
                f.material_index = 2

        if rim_style == "y_spoke":
            for si in range(5):
                base_ang = 2.0 * math.pi * si / 5.0
                for split in (-0.16, 0.16):
                    ang = base_ang + split
                    add_beveled_box(bm_w, (side_sign * 0.092, math.cos(ang) * 0.132, math.sin(ang) * 0.132), (0.022, 0.155, 0.024), bevel_w=0.004, segments=2, mat_idx=1, rot_euler=(ang, side_sign * 0.16, 0.0))
        elif rim_style == "turbine":
            for si in range(6):
                base_ang = 2.0 * math.pi * si / 6.0
                for sub in (-0.09, 0.09):
                    ang = base_ang + sub
                    add_beveled_box(bm_w, (side_sign * 0.090, math.cos(ang) * 0.132, math.sin(ang) * 0.132), (0.022, 0.160, 0.026), bevel_w=0.004, segments=2, mat_idx=1, rot_euler=(ang + 0.18, side_sign * 0.14, 0.0))
        else:
            fan = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=40, radius1=0.195, radius2=0.195, depth=0.016)
            bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.092, 0.0, 0.0)) @ rot_y, verts=fan["verts"])
            for f in {f for v in fan["verts"] for f in v.link_faces}:
                f.material_index = 1
                f.smooth = True
            for si in range(12):
                ang = 2.0 * math.pi * si / 12.0
                add_beveled_box(bm_w, (side_sign * 0.104, math.cos(ang) * 0.140, math.sin(ang) * 0.140), (0.014, 0.105, 0.018), bevel_w=0.003, segments=1, mat_idx=2, rot_euler=(ang + 0.25, 0.0, 0.0))

        # Textured circular brake rotor with proper radial planar UVs!
        disc_ret = bmesh.ops.create_cone(bm_w, cap_ends=True, cap_tris=True, segments=48, radius1=0.172, radius2=0.172, depth=0.024)
        bmesh.ops.transform(bm_w, matrix=Matrix.Translation((side_sign * 0.030, 0.0, 0.0)) @ rot_y, verts=disc_ret["verts"])
        for f in {f for v in disc_ret["verts"] for f in v.link_faces}:
            f.material_index = 4
            f.smooth = True
            for lp in f.loops:
                co = lp.vert.co
                lp[uv_layer].uv = (co.y / 0.36 + 0.5, co.z / 0.36 + 0.5)

        bmesh.ops.recalc_face_normals(bm_w, faces=bm_w.faces[:])
        bm_w.to_mesh(w_mesh)
        bm_w.free()


def build_car(variant_name):
    cfg = VARIANTS[variant_name]
    reset_scene()

    carbon_tex = get_tex_paths("carbon")
    rotor_tex = get_tex_paths("rotor")
    tire_tex = get_tex_paths("tire")
    alcantara_tex = get_tex_paths("alcantara")
    led_tex = get_tex_paths("led_matrix")

    mat_paint = make_pbr_mat(f"CarPaint_{variant_name}", cfg["paint"], roughness=0.16, metallic=0.12, clearcoat=1.0, clearcoat_roughness=0.035)
    mat_accent = make_pbr_mat(f"CarAccent_{variant_name}", cfg["accent"], roughness=0.18, metallic=0.16, clearcoat=1.0, clearcoat_roughness=0.04)
    mat_carbon = make_textured_pbr_mat("Carbon_Trim", carbon_tex, normal_strength=0.55, clearcoat=1.0, clearcoat_roughness=0.06, uv_scale=3.0)
    mat_wheelwell = make_pbr_mat("Wheelwell_Dark", "#0C0E12", roughness=0.90)
    mat_gap = make_pbr_mat("Panel_Gaps_Dark", "#08090C", roughness=0.86)
    mat_glass = make_pbr_mat("Glass_Tinted", "#101824", roughness=0.04, metallic=0.0, transmission=0.72, ior=1.52)
    mat_lens = make_pbr_mat("Glass_Lens", "#F4F8FF", roughness=0.04, metallic=0.0, transmission=0.90, ior=1.52)
    mat_interior = make_textured_pbr_mat("Interior_Alcantara", alcantara_tex, normal_strength=1.1, sheen=0.85, sheen_roughness=0.55, uv_scale=4.0)
    mat_helmet = make_pbr_mat("Driver_Helmet", "#E8EEF5", roughness=0.16, clearcoat=1.0)
    mat_visor = make_pbr_mat("Helmet_Visor_Tint", "#121A26", roughness=0.04, metallic=0.65)
    mat_dash_led = make_pbr_mat("Dashboard_Glow", "#28D8FF", roughness=0.20, emissive_hex="#28D8FF", emissive_strength=1.6)
    mat_headlight = make_textured_pbr_mat("Headlight_DRL_LED", led_tex, normal_strength=1.2, emissive_strength=2.6, uv_scale=2.0)
    mat_taillight = make_pbr_mat("LED_Taillight_Cyan", "#1AE8FF", roughness=0.12, emissive_hex="#1CEBFF", emissive_strength=1.85)
    mat_brakelight = make_pbr_mat("LED_Brakelight_Red", "#FF1E2D", roughness=0.12, emissive_hex="#FF1E2D", emissive_strength=1.65)
    mat_brake_glow = make_pbr_mat("Brake_Thermal_Glow", "#FF5514", roughness=0.30, emissive_hex="#FF4408", emissive_strength=4.2)
    mat_plate = make_pbr_mat("Plate_White", "#E6EAF0", roughness=0.35)
    mat_chrome = make_pbr_mat("Exhaust_Titanium", "#CFD6DF", roughness=0.14, metallic=0.95)
    mat_tire = make_textured_pbr_mat("Tire_Rubber", tire_tex, normal_strength=1.5, uv_scale=1.0)
    mat_alloy = make_pbr_mat("Rim_Alloy", "#D6DDE6", roughness=0.18, metallic=0.92)
    mat_chrome_lip = make_pbr_mat("Rim_DeepDish_Chrome", "#E8EEF5", roughness=0.08, metallic=0.97)
    mat_rim_inner = make_pbr_mat("Rim_Inner_Dark", "#1D2028", roughness=0.45, metallic=0.65)
    mat_disc = make_textured_pbr_mat("Brake_Disc_Steel", rotor_tex, normal_strength=1.6, uv_scale=1.0)
    mat_caliper = make_pbr_mat(f"Brake_Caliper_{variant_name}", cfg["caliper"], roughness=0.26, metallic=0.35)
    mat_spring = make_pbr_mat(f"Coil_Spring_{variant_name}", cfg["spring"], roughness=0.32, metallic=0.40)

    root = bpy.data.objects.new("Car_Root", None)
    bpy.context.collection.objects.link(root)
    chassis = bpy.data.objects.new("Chassis_Sprung", None)
    bpy.context.collection.objects.link(chassis)
    chassis.parent = root

    build_sculpted_body(chassis, (mat_paint, mat_accent, mat_carbon, mat_plate, mat_chrome, mat_wheelwell, mat_gap), cfg)

    # Active Aero_Wing_Flap (pivot at pylon trailing edge!)
    wing_z = 1.15 if cfg["wing_style"] == "gt_wing_tall" else (1.09 if cfg["wing_style"] == "gt_wing" else 0.97)
    wing_y = -1.94 if cfg["wing_style"] != "ducktail" else -2.06
    flap_obj, flap_mesh = make_child_mesh("Aero_Wing_Flap", [mat_paint, mat_accent, mat_carbon], chassis, location=(0.0, wing_y, wing_z))
    bm_fl = bmesh.new()
    add_beveled_box(bm_fl, (0.0, -0.04, 0.0), (1.80, 0.30, 0.044), bevel_w=0.014, mat_idx=0)
    add_beveled_box(bm_fl, (-0.12, -0.04, 0.004), (0.11, 0.302, 0.048), bevel_w=0.006, mat_idx=1)
    add_beveled_box(bm_fl, (0.12, -0.04, 0.004), (0.11, 0.302, 0.048), bevel_w=0.006, mat_idx=1)
    add_beveled_box(bm_fl, (-0.91, -0.04, -0.01), (0.032, 0.36, 0.20), bevel_w=0.008, mat_idx=2)
    add_beveled_box(bm_fl, (0.91, -0.04, -0.01), (0.032, 0.36, 0.20), bevel_w=0.008, mat_idx=2)
    bmesh.ops.recalc_face_normals(bm_fl, faces=bm_fl.faces[:])
    bm_fl.to_mesh(flap_mesh)
    bm_fl.free()

    # Windshield wipers (Wiper_L / Wiper_R, pivots at base of windshield!)
    for tag, wx in (("L", -0.36), ("R", 0.16)):
        wp_obj, wp_mesh = make_child_mesh(f"Wiper_{tag}", [mat_carbon], chassis, location=(wx, 0.89, 0.90))
        bm_wp = bmesh.new()
        add_beveled_box(bm_wp, (0.20, -0.06, 0.05), (0.42, 0.022, 0.018), bevel_w=0.004, mat_idx=0, rot_euler=(0.35, -0.22, -0.18))
        bmesh.ops.recalc_face_normals(bm_wp, faces=bm_wp.faces[:])
        bm_wp.to_mesh(wp_mesh)
        bm_wp.free()

    # 9-blade front radiator cooling fan
    fan_obj, fan_mesh = make_child_mesh("Cooling_Fan", [mat_carbon, mat_chrome], chassis, location=(0.0, 2.02, 0.33))
    bm_fn = bmesh.new()
    for bi in range(9):
        ang = (bi / 9.0) * math.tau
        add_beveled_box(bm_fn, (math.cos(ang) * 0.095, 0.0, math.sin(ang) * 0.095), (0.036, 0.012, 0.11), bevel_w=0.003, segments=1, mat_idx=0, rot_euler=(0.0, ang, 0.32))
    add_beveled_box(bm_fn, (0.0, 0.0, 0.0), (0.05, 0.03, 0.05), bevel_w=0.01, segments=1, mat_idx=1)
    bmesh.ops.recalc_face_normals(bm_fn, faces=bm_fn.faces[:])
    bm_fn.to_mesh(fan_mesh)
    bm_fn.free()

    # Double wishbone Suspension_Arm_FL/FR/RL/RR + coil springs (pivot at frame inboard x = +-0.42!)
    for tag, sx, wy in (("FL", -1.0, 1.31), ("FR", 1.0, 1.31), ("RL", -1.0, -1.31), ("RR", 1.0, -1.31)):
        sa_obj, sa_mesh = make_child_mesh(f"Suspension_Arm_{tag}", [mat_carbon, mat_spring], chassis, location=(sx * 0.42, wy, 0.34))
        bm_sa = bmesh.new()
        add_beveled_box(bm_sa, (sx * 0.20, 0.06, -0.04), (0.40, 0.038, 0.028), bevel_w=0.005, segments=1, mat_idx=0)
        add_beveled_box(bm_sa, (sx * 0.20, -0.06, -0.04), (0.40, 0.038, 0.028), bevel_w=0.005, segments=1, mat_idx=0)
        add_beveled_box(bm_sa, (sx * 0.20, 0.0, 0.07), (0.38, 0.034, 0.024), bevel_w=0.005, segments=1, mat_idx=0)
        # Coil spring rings
        for ci in range(5):
            add_beveled_box(bm_sa, (sx * 0.26, 0.0, 0.02 + ci * 0.032), (0.068, 0.068, 0.016), bevel_w=0.004, segments=1, mat_idx=1)
        bmesh.ops.recalc_face_normals(bm_sa, faces=bm_sa.faces[:])
        bm_sa.to_mesh(sa_mesh)
        bm_sa.free()

    # Glass_Mesh + Headlight_Lens_Glass covers
    glass_obj, glass_mesh = make_child_mesh("Glass_Mesh", [mat_glass], chassis)
    bm_g = bmesh.new()
    g_sections = [(-1.05, 0.62, 0.90, 1.015), (-0.70, 0.59, 0.89, 1.135), (-0.35, 0.57, 0.88, 1.182), (0.24, 0.56, 0.87, 1.190), (0.62, 0.62, 0.86, 1.065), (0.92, 0.69, 0.85, 0.905)]
    g_rings = [[bm_g.verts.new(p) for p in ((-(ghw_t + 0.14), gy, gz_b), (-ghw_t, gy, gz_t), (ghw_t, gy, gz_t), (ghw_t + 0.14, gy, gz_b))] for gy, ghw_t, gz_b, gz_t in g_sections]
    for ri in range(len(g_rings) - 1):
        r0, r1 = g_rings[ri], g_rings[ri + 1]
        for pi in range(4):
            if (pi == 1 and ri == 2) or pi == 3:
                continue
            f = bm_g.faces.new((r0[pi], r0[(pi + 1) % 4], r1[(pi + 1) % 4], r1[pi]))
            f.smooth = True
    bm_g.faces.new(list(reversed(g_rings[0])))
    bm_g.faces.new(g_rings[-1])
    bmesh.ops.recalc_face_normals(bm_g, faces=bm_g.faces[:])
    bm_g.to_mesh(glass_mesh)
    bm_g.free()

    lens_obj, lens_mesh = make_child_mesh("Headlight_Lens_Glass", [mat_lens], chassis)
    bm_ln = bmesh.new()
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_ln, (sx * 0.63, 2.105, 0.585), (0.33, 0.04, 0.095), bevel_w=0.012, mat_idx=0, rot_euler=(-0.18, 0.0, -sx * 0.15))
    bmesh.ops.recalc_face_normals(bm_ln, faces=bm_ln.faces[:])
    bm_ln.to_mesh(lens_mesh)
    bm_ln.free()

    # Interior_Silhouette (Alcantara seats, rollcage for apex_s/phantom_r, console)
    int_obj, int_mesh = make_child_mesh("Interior_Silhouette", [mat_interior, mat_chrome], chassis)
    bm_i = bmesh.new()
    for sx in (-0.34, 0.34):
        add_beveled_box(bm_i, (sx, -0.16, 0.86), (0.36, 0.12, 0.56), bevel_w=0.025, mat_idx=0, rot_euler=(-0.18, 0.0, 0.0))
        add_beveled_box(bm_i, (sx - 0.19, -0.10, 0.80), (0.08, 0.24, 0.36), bevel_w=0.018, mat_idx=0)
        add_beveled_box(bm_i, (sx + 0.19, -0.10, 0.80), (0.08, 0.24, 0.36), bevel_w=0.018, mat_idx=0)
        add_beveled_box(bm_i, (sx, 0.04, 0.56), (0.42, 0.44, 0.12), bevel_w=0.02, mat_idx=0)
    add_beveled_box(bm_i, (0.0, 0.48, 0.80), (1.18, 0.34, 0.24), bevel_w=0.025, mat_idx=0)
    add_beveled_box(bm_i, (0.0, 0.08, 0.62), (0.20, 0.72, 0.18), bevel_w=0.02, mat_idx=0)
    if cfg["rollcage"]:
        for sx in (-0.54, 0.54):
            add_beveled_box(bm_i, (sx, -0.45, 0.96), (0.042, 0.042, 0.58), bevel_w=0.01, segments=1, mat_idx=1)
        add_beveled_box(bm_i, (0.0, -0.45, 1.22), (1.10, 0.042, 0.042), bevel_w=0.01, segments=1, mat_idx=1)
        add_beveled_box(bm_i, (0.0, -0.45, 0.96), (1.10, 0.036, 0.036), bevel_w=0.008, segments=1, mat_idx=1, rot_euler=(0.0, 0.45, 0.0))
    bmesh.ops.recalc_face_normals(bm_i, faces=bm_i.faces[:])
    bm_i.to_mesh(int_mesh)
    bm_i.free()

    # Articulated Driver_Wheel_Rig (with paddle shifters!) & Driver_Helmet (with visor!)
    sw_obj, sw_mesh = make_child_mesh("Driver_Wheel_Rig", [mat_interior, mat_accent, mat_chrome], chassis, location=(-0.34, 0.32, 0.84))
    bm_sw = bmesh.new()
    sw_c = bmesh.ops.create_cone(bm_sw, cap_ends=True, cap_tris=True, segments=28, radius1=0.14, radius2=0.14, depth=0.032)
    bmesh.ops.transform(bm_sw, matrix=Matrix.Rotation(math.radians(72.0), 4, "X"), verts=sw_c["verts"])
    for f in {f for v in sw_c["verts"] for f in v.link_faces}:
        f.material_index = 0
        f.smooth = True
    add_beveled_box(bm_sw, (0.0, 0.02, 0.13), (0.028, 0.036, 0.028), bevel_w=0.004, segments=1, mat_idx=1)  # 12-o'clock stripe
    for sx in (-0.09, 0.09):
        add_beveled_box(bm_sw, (sx, -0.02, 0.02), (0.024, 0.012, 0.08), bevel_w=0.003, segments=1, mat_idx=2)  # Paddle shifters
    bmesh.ops.recalc_face_normals(bm_sw, faces=bm_sw.faces[:])
    bm_sw.to_mesh(sw_mesh)
    bm_sw.free()

    hlm_obj, hlm_mesh = make_child_mesh("Driver_Helmet", [mat_helmet, mat_visor], chassis, location=(-0.34, -0.14, 1.07))
    bm_hm = bmesh.new()
    sph = bmesh.ops.create_uvsphere(bm_hm, u_segments=24, v_segments=16, radius=0.125)
    for f in {f for v in sph["verts"] for f in v.link_faces}:
        fc = f.calc_center_median()
        f.material_index = 1 if (fc.y > 0.055 and -0.02 < fc.z < 0.065) else 0
        f.smooth = True
    bmesh.ops.recalc_face_normals(bm_hm, faces=bm_hm.faces[:])
    bm_hm.to_mesh(hlm_mesh)
    bm_hm.free()

    # Dashboard_Emissive, Headlight_LED (matrix textured!), Taillight_Cyan_LED, Brakelight_Red_LED, ShadowSkirt_Dark
    dash_obj, dash_mesh = make_child_mesh("Dashboard_Emissive", [mat_dash_led], chassis)
    bm_d = bmesh.new()
    add_beveled_box(bm_d, (-0.34, 0.42, 0.85), (0.28, 0.03, 0.075), bevel_w=0.005, mat_idx=0)
    add_beveled_box(bm_d, (0.0, 0.43, 0.82), (0.20, 0.03, 0.085), bevel_w=0.005, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_d, faces=bm_d.faces[:])
    bm_d.to_mesh(dash_mesh)
    bm_d.free()

    hl_obj, hl_mesh = make_child_mesh("Headlight_LED", [mat_headlight], chassis)
    bm_hl = bmesh.new()
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_hl, (sx * 0.64, 2.075, 0.605), (0.31, 0.055, 0.024), bevel_w=0.005, mat_idx=0, rot_euler=(-0.18, 0.0, -sx * 0.16))
        add_beveled_box(bm_hl, (sx * 0.58, 2.085, 0.565), (0.11, 0.045, 0.044), bevel_w=0.006, mat_idx=0, rot_euler=(-0.15, 0.0, -sx * 0.12))
    bmesh.ops.recalc_face_normals(bm_hl, faces=bm_hl.faces[:])
    bm_hl.to_mesh(hl_mesh)
    bm_hl.free()

    tl_obj, tl_mesh = make_child_mesh("Taillight_Cyan_LED", [mat_taillight], chassis)
    bm_tl = bmesh.new()
    add_beveled_box(bm_tl, (0.0, -2.182, 0.725), (1.64, 0.028, 0.025), bevel_w=0.004, mat_idx=0)
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_tl, (sx * 0.64, -2.182, 0.635), (0.36, 0.028, 0.024), bevel_w=0.004, mat_idx=0)
        add_beveled_box(bm_tl, (sx * 0.81, -2.182, 0.680), (0.026, 0.028, 0.115), bevel_w=0.004, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_tl, faces=bm_tl.faces[:])
    bm_tl.to_mesh(tl_mesh)
    bm_tl.free()

    bl_obj, bl_mesh = make_child_mesh("Brakelight_Red_LED", [mat_brakelight], chassis)
    bm_bl = bmesh.new()
    add_beveled_box(bm_bl, (0.0, -2.184, 0.685), (0.52, 0.026, 0.026), bevel_w=0.004, mat_idx=0)
    for sx in (-1.0, 1.0):
        add_beveled_box(bm_bl, (sx * 0.60, -2.184, 0.680), (0.24, 0.026, 0.036), bevel_w=0.005, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_bl, faces=bm_bl.faces[:])
    bm_bl.to_mesh(bl_mesh)
    bm_bl.free()

    sk_obj, sk_mesh = make_child_mesh("ShadowSkirt_Dark", [mat_wheelwell], chassis)
    bm_sk = bmesh.new()
    add_beveled_box(bm_sk, (0.0, 0.0, 0.155), (1.68, 3.85, 0.035), bevel_w=0.008, mat_idx=0)
    bmesh.ops.recalc_face_normals(bm_sk, faces=bm_sk.faces[:])
    bm_sk.to_mesh(sk_mesh)
    bm_sk.free()

    for s_name, s_pos in (
        ("Socket_Exhaust_L", (-0.46, -2.20, 0.24)),
        ("Socket_Exhaust_R", (0.46, -2.20, 0.24)),
        ("Socket_Flame_L", (-0.46, -2.29, 0.24)),
        ("Socket_Flame_R", (0.46, -2.29, 0.24)),
        ("Socket_Headlight_L", (-0.64, 2.12, 0.58)),
        ("Socket_Headlight_R", (0.64, 2.12, 0.58)),
        ("Socket_Taillight_Center", (0.0, -2.20, 0.70)),
    ):
        empty = bpy.data.objects.new(s_name, None)
        bpy.context.collection.objects.link(empty)
        empty.parent = chassis
        empty.location = s_pos

    build_wheel_assembly(
        root, (mat_tire, mat_alloy, mat_chrome_lip, mat_rim_inner, mat_disc, mat_caliper, mat_brake_glow), cfg["rim_style"]
    )

    out_path = os.path.join(GAME_DIR, "assets", "models", "car", cfg["filename"])
    prepare_and_export_glb(out_path)
    print(f"Generated hyper-detail {variant_name} -> {out_path}")


if __name__ == "__main__":
    for v_name in ("coupe", "apex_s", "phantom_r"):
        build_car(v_name)
