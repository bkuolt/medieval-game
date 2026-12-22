"""Automated Blender 5.x rigging helper for external CC0/CC-BY car GLB models.

Converts a raw car model under `assets/raw/` into the exact `games/3d-racer` runtime hierarchy:
  Car_Root
   ├── Chassis_Sprung (with LED nodes, ShadowSkirt_Dark, sockets)
   └── Wheel_Hub_FL/FR/RL/RR -> Caliper_* + Wheel_* (wheel Y pivot in [0.27, 0.43] m)

Usage:
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/rig_external_car.py -- input.glb output.glb
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, SCRIPT_DIR)
from normalize_glb import make_pbr_mat, prepare_and_export_glb, reset_scene


def _world_bbox(objs):
    mn = Vector((1e9, 1e9, 1e9))
    mx = Vector((-1e9, -1e9, -1e9))
    for o in objs:
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c)
            mn.x = min(mn.x, w.x)
            mn.y = min(mn.y, w.y)
            mn.z = min(mn.z, w.z)
            mx.x = max(mx.x, w.x)
            mx.y = max(mx.y, w.y)
            mx.z = max(mx.z, w.z)
    return mn, mx


def _is_wheel_name(name: str) -> bool:
    low = name.lower()
    return any(k in low for k in ("wheel", "tire", "tyre", "rim")) and "steering" not in low


def _classify_corner(center: Vector) -> str:
    lr = "L" if center.x < 0.0 else "R"
    fb = "F" if center.y > 0.0 else "R"
    return f"{fb}{lr}"


def main():
    if "--" not in sys.argv:
        return
    args = sys.argv[sys.argv.index("--") + 1 :]
    if len(args) < 2:
        print("Usage: blender -b --python rig_external_car.py -- <input.glb> <output.glb>")
        sys.exit(2)
    in_path, out_path = args[0], args[1]

    reset_scene()
    bpy.ops.import_scene.gltf(filepath=in_path)
    for obj in list(bpy.data.objects):
        if obj.type in {"CAMERA", "LIGHT"}:
            bpy.data.objects.remove(obj, do_unlink=True)

    mesh_objs = [o for o in bpy.data.objects if o.type == "MESH"]
    if not mesh_objs:
        raise RuntimeError(f"No mesh objects found in {in_path}")

    # Scale to ~4.35 m length, ground min.z = 0
    bpy.ops.object.select_all(action="DESELECT")
    for o in mesh_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = mesh_objs[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    mn, mx = _world_bbox(mesh_objs)
    cur_len = max(1e-4, mx.y - mn.y)
    scale = 4.35 / cur_len
    cx = 0.5 * (mn.x + mx.x)
    cy = 0.5 * (mn.y + mx.y)
    xform = Matrix.Diagonal((scale, scale, scale, 1.0)) @ Matrix.Translation((-cx, -cy, -mn.z))
    for o in mesh_objs:
        o.data.transform(xform)
        o.data.update()

    root = bpy.data.objects.new("Car_Root", None)
    bpy.context.collection.objects.link(root)
    chassis = bpy.data.objects.new("Chassis_Sprung", None)
    bpy.context.collection.objects.link(chassis)
    chassis.parent = root

    wheel_buckets = {"FL": [], "FR": [], "RL": [], "RR": []}
    for o in mesh_objs:
        if _is_wheel_name(o.name):
            wmn, wmx = _world_bbox([o])
            ctr = 0.5 * (wmn + wmx)
            corner = _classify_corner(ctr)
            wheel_buckets[corner].append(o)
        else:
            o.parent = chassis

    mat_cal = make_pbr_mat("Brake_Caliper_Ext", "#08B8F0", roughness=0.28, metallic=0.35)
    for tag in ("FL", "FR", "RL", "RR"):
        objs = wheel_buckets[tag]
        if objs:
            wmn, wmx = _world_bbox(objs)
            ctr = 0.5 * (wmn + wmx)
            hub_pos = Vector((ctr.x, ctr.y, max(0.27, min(0.43, ctr.z))))
        else:
            sx = -0.83 if tag[1] == "L" else 0.83
            sy = 1.31 if tag[0] == "F" else -1.31
            hub_pos = Vector((sx, sy, 0.34))

        hub = bpy.data.objects.new(f"Wheel_Hub_{tag}", None)
        bpy.context.collection.objects.link(hub)
        hub.parent = root
        hub.location = hub_pos

        w_node = bpy.data.objects.new(f"Wheel_{tag}", None)
        bpy.context.collection.objects.link(w_node)
        w_node.parent = hub
        w_node.location = (0.0, 0.0, 0.0)
        for o in objs:
            o.data.transform(Matrix.Translation(-hub_pos))
            o.data.update()
            o.parent = w_node

        cal_mesh = bpy.data.meshes.new(f"Caliper_{tag}")
        cal_obj = bpy.data.objects.new(f"Caliper_{tag}", cal_mesh)
        bpy.context.collection.objects.link(cal_obj)
        cal_obj.parent = hub
        cal_obj.data.materials.append(mat_cal)
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=0.10)
        bm.to_mesh(cal_mesh)
        bm.free()

        if tag in ("RL", "RR"):
            sk = bpy.data.objects.new(f"Socket_Smoke_{tag}", None)
            bpy.context.collection.objects.link(sk)
            sk.parent = hub
            sk.location = (0.0, -0.11, -0.26)

    # Required sockets & LED placeholders under Chassis_Sprung
    for s_name, s_pos in (
        ("Socket_Exhaust_L", (-0.46, -2.20, 0.24)),
        ("Socket_Exhaust_R", (0.46, -2.20, 0.24)),
        ("Socket_Headlight_L", (-0.64, 2.12, 0.58)),
        ("Socket_Headlight_R", (0.64, 2.12, 0.58)),
        ("Socket_Taillight_Center", (0.0, -2.20, 0.70)),
        ("Socket_Flame_L", (-0.46, -2.28, 0.24)),
        ("Socket_Flame_R", (0.46, -2.28, 0.24)),
    ):
        e = bpy.data.objects.new(s_name, None)
        bpy.context.collection.objects.link(e)
        e.parent = chassis
        e.location = s_pos

    for led_name, hex_col, pos in (
        ("Brakelight_Red_LED", "#FF1E2D", (0.0, -2.18, 0.68)),
        ("Taillight_Cyan_LED", "#1CEBFF", (0.0, -2.18, 0.72)),
        ("ShadowSkirt_Dark", "#0C0E12", (0.0, 0.0, 0.15)),
    ):
        m = make_pbr_mat(f"Ext_{led_name}", hex_col, roughness=0.25)
        lm = bpy.data.meshes.new(led_name)
        lo = bpy.data.objects.new(led_name, lm)
        bpy.context.collection.objects.link(lo)
        lo.parent = chassis
        lo.location = pos
        lo.data.materials.append(m)
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=0.04)
        bm.to_mesh(lm)
        bm.free()

    prepare_and_export_glb(out_path)
    print(f"Rigged external car {in_path} -> {out_path}")


if __name__ == "__main__":
    main()
