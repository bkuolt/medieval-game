"""Generate animated village animals: chicken.glb and sheep.glb -> game/assets/models/charaktere/."""

import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Vector
import medieval_kit as kit


def _export_rigged_glb(out_path: str):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        export_yup=True,
        export_apply=False,
        export_tangents=True,
        export_materials="EXPORT",
        export_animations=True,
        export_animation_mode="NLA_TRACKS",
        export_skins=True,
        export_def_bones=False,
    )


def _add_weighted(bm, deform, vg_idx, fn):
    temp = bmesh.new()
    fn(temp)
    vmap = {}
    for v in temp.verts:
        nv = bm.verts.new(v.co)
        nv[deform][vg_idx] = 1.0
        vmap[v] = nv
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def _make_nla_clip(arm_obj, name: str, end_frame: int, key_fn):
    act = bpy.data.actions.new(name=name)
    arm_obj.animation_data.action = act
    pb = arm_obj.pose.bones
    for b in pb:
        b.rotation_mode = "XYZ"
        b.location = (0, 0, 0)
        b.rotation_euler = (0, 0, 0)
    key_fn(pb, end_frame)
    track = arm_obj.animation_data.nla_tracks.new()
    track.name = name
    strip = track.strips.new(name, 1, act)
    strip.action_frame_start = 1
    strip.action_frame_end = end_frame
    arm_obj.animation_data.action = None


def build_chicken(out_path: str):
    kit.reset_scene()
    feather_white = kit.make_pbr_material("mat_chicken_white", "#F0ECE0", roughness=0.82)
    comb_red = kit.make_pbr_material("mat_chicken_comb", "#C82828", roughness=0.55)
    beak_yellow = kit.make_pbr_material("mat_chicken_beak", "#E3A62D", roughness=0.55)
    eye_dark = kit.make_pbr_material("mat_animal_eye", "#1A1817", roughness=0.35)
    mats = [feather_white, comb_red, beak_yellow, eye_dark]

    arm_data = bpy.data.armatures.new("ChickenRig")
    arm_obj = bpy.data.objects.new("ChickenArmature", arm_data)
    kit.link_obj(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    def bone(n, h, t, p=None):
        b = eb.new(n)
        b.head, b.tail, b.parent = Vector(h), Vector(t), p
        return b

    b_body = bone("body", (0, 0, 0.18), (0, 0.12, 0.22))
    bone("head", (0, 0.14, 0.26), (0, 0.22, 0.36), b_body)
    bone("leg_l", (-0.06, 0.0, 0.12), (-0.06, 0.0, 0.0), b_body)
    bone("leg_r", (0.06, 0.0, 0.12), (0.06, 0.0, 0.0), b_body)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh_data = bpy.data.meshes.new("ChickenMesh")
    mesh_obj = bpy.data.objects.new("ChickenMesh", mesh_data)
    kit.link_obj(mesh_obj)
    for m in mats:
        mesh_obj.data.materials.append(m)
    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj

    vg = {b.name: mesh_obj.vertex_groups.new(name=b.name).index for b in arm_data.bones}
    bm = bmesh.new()
    deform = bm.verts.layers.deform.verify()

    _add_weighted(bm, deform, vg["body"], lambda t: (
        kit.add_icosphere(t, 0.14, 2, (0, 0.0, 0.20), (0.85, 1.25, 0.95), mat_idx=0, smooth=True),
        kit.add_box(t, (0.08, 0.12, 0.10), (0, -0.15, 0.26), (-0.45, 0, 0), mat_idx=0, bevel=0.02),
    ))
    _add_weighted(bm, deform, vg["head"], lambda t: (
        kit.add_icosphere(t, 0.075, 2, (0, 0.14, 0.31), (0.9, 1.0, 1.0), mat_idx=0, smooth=True),
        kit.add_box(t, (0.025, 0.06, 0.045), (0, 0.14, 0.39), mat_idx=1, bevel=0.008),
        kit.add_box(t, (0.03, 0.06, 0.025), (0, 0.22, 0.30), mat_idx=2, bevel=0.006),
        kit.add_icosphere(t, 0.012, 1, (-0.055, 0.17, 0.32), (1, 1, 1), mat_idx=3),
        kit.add_icosphere(t, 0.012, 1, (0.055, 0.17, 0.32), (1, 1, 1), mat_idx=3),
    ))
    for side, sx in (("l", -0.06), ("r", 0.06)):
        _add_weighted(bm, deform, vg[f"leg_{side}"], lambda t, x=sx: (
            kit.add_cylinder(t, 0.014, 0.012, 0.12, 8, (x, 0, 0.06), mat_idx=2),
            kit.add_box(t, (0.045, 0.065, 0.015), (x, 0.02, 0.008), mat_idx=2),
        ))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        for loop in f.loops:
            loop[uv_layer].uv = (loop.vert.co.x * 0.5 + 0.5, loop.vert.co.z * 0.5 + 0.5)
    bm.to_mesh(mesh_data)
    bm.free()

    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")
    arm_obj.animation_data_create()

    def kp(b, f, loc=None, rot=None):
        if loc:
            b.location = loc
            b.keyframe_insert("location", frame=f)
        if rot:
            b.rotation_euler = rot
            b.keyframe_insert("rotation_euler", frame=f)

    _make_nla_clip(arm_obj, "Idle", 36, lambda pb, ef: [
        (kp(pb["head"], f, rot=(0.05 * math.sin(f * 0.2), 0, 0.12 * math.sin(f * 0.1)))) for f in (1, 18, ef)
    ])
    _make_nla_clip(arm_obj, "Walk", 16, lambda pb, ef: [
        (kp(pb["body"], f, loc=(0, 0.015 * abs(s), 0)),
         kp(pb["leg_l"], f, rot=(0.55 * s, 0, 0)),
         kp(pb["leg_r"], f, rot=(-0.55 * s, 0, 0)),
         kp(pb["head"], f, rot=(0.12 * s, 0, 0)))
        for f, s in ((1, 1.0), (5, 0.0), (9, -1.0), (13, 0.0), (ef, 1.0))
    ])
    _make_nla_clip(arm_obj, "Peck", 24, lambda pb, ef: [
        (kp(pb["body"], f, rot=(0.55 * b, 0, 0)), kp(pb["head"], f, rot=(0.65 * b, 0, 0)))
        for f, b in ((1, 0.0), (8, 1.0), (14, 0.2), (18, 0.9), (ef, 0.0))
    ])

    bpy.ops.object.mode_set(mode="OBJECT")
    _export_rigged_glb(out_path)


def build_sheep(out_path: str):
    kit.reset_scene()
    wool = kit.make_pbr_material("mat_sheep_wool", "#EDE7D8", roughness=0.92)
    face_dark = kit.make_pbr_material("mat_sheep_face", "#3D352E", roughness=0.80)
    mats = [wool, face_dark]

    arm_data = bpy.data.armatures.new("SheepRig")
    arm_obj = bpy.data.objects.new("SheepArmature", arm_data)
    kit.link_obj(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    def bone(n, h, t, p=None):
        b = eb.new(n)
        b.head, b.tail, b.parent = Vector(h), Vector(t), p
        return b

    b_body = bone("body", (0, 0, 0.45), (0, 0.25, 0.48))
    bone("head", (0, 0.34, 0.56), (0, 0.54, 0.58), b_body)
    bone("leg_fl", (-0.16, 0.22, 0.32), (-0.16, 0.22, 0.0), b_body)
    bone("leg_fr", (0.16, 0.22, 0.32), (0.16, 0.22, 0.0), b_body)
    bone("leg_bl", (-0.16, -0.22, 0.32), (-0.16, -0.22, 0.0), b_body)
    bone("leg_br", (0.16, -0.22, 0.32), (0.16, -0.22, 0.0), b_body)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh_data = bpy.data.meshes.new("SheepMesh")
    mesh_obj = bpy.data.objects.new("SheepMesh", mesh_data)
    kit.link_obj(mesh_obj)
    for m in mats:
        mesh_obj.data.materials.append(m)
    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj

    vg = {b.name: mesh_obj.vertex_groups.new(name=b.name).index for b in arm_data.bones}
    bm = bmesh.new()
    deform = bm.verts.layers.deform.verify()

    _add_weighted(bm, deform, vg["body"], lambda t: (
        kit.add_icosphere(t, 0.32, 2, (0, 0.0, 0.48), (0.95, 1.35, 0.90), jitter=0.06, seed=5, mat_idx=0, smooth=True),
        kit.add_icosphere(t, 0.14, 2, (0, -0.38, 0.46), (0.8, 0.9, 0.8), mat_idx=0, smooth=True),
    ))
    _add_weighted(bm, deform, vg["head"], lambda t: (
        kit.add_icosphere(t, 0.14, 2, (0, 0.46, 0.56), (0.85, 1.2, 0.9), mat_idx=1, smooth=True),
        kit.add_icosphere(t, 0.12, 2, (0, 0.40, 0.65), (1.0, 0.9, 0.6), mat_idx=0, smooth=True),
        kit.add_box(t, (0.08, 0.04, 0.05), (-0.12, 0.42, 0.60), (0, 0.3, 0), mat_idx=1),
        kit.add_box(t, (0.08, 0.04, 0.05), (0.12, 0.42, 0.60), (0, -0.3, 0), mat_idx=1),
    ))
    for name, lx, ly in (("leg_fl", -0.16, 0.22), ("leg_fr", 0.16, 0.22), ("leg_bl", -0.16, -0.22), ("leg_br", 0.16, -0.22)):
        _add_weighted(bm, deform, vg[name], lambda t, x=lx, y=ly: (
            kit.add_cylinder(t, 0.045, 0.036, 0.34, 10, (x, y, 0.17), mat_idx=1),
        ))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        for loop in f.loops:
            loop[uv_layer].uv = (loop.vert.co.x * 0.5 + 0.5, loop.vert.co.z * 0.5 + 0.5)
    bm.to_mesh(mesh_data)
    bm.free()

    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")
    arm_obj.animation_data_create()

    def kp(b, f, loc=None, rot=None):
        if loc:
            b.location = loc
            b.keyframe_insert("location", frame=f)
        if rot:
            b.rotation_euler = rot
            b.keyframe_insert("rotation_euler", frame=f)

    _make_nla_clip(arm_obj, "Idle", 40, lambda pb, ef: [
        kp(pb["head"], f, rot=(0.04 * math.sin(f * 0.15), 0, 0.10 * math.sin(f * 0.1))) for f in (1, 20, ef)
    ])
    _make_nla_clip(arm_obj, "Walk", 20, lambda pb, ef: [
        (kp(pb["body"], f, loc=(0, 0.02 * abs(s), 0)),
         kp(pb["leg_fl"], f, rot=(0.40 * s, 0, 0)),
         kp(pb["leg_br"], f, rot=(0.40 * s, 0, 0)),
         kp(pb["leg_fr"], f, rot=(-0.40 * s, 0, 0)),
         kp(pb["leg_bl"], f, rot=(-0.40 * s, 0, 0)))
        for f, s in ((1, 1.0), (6, 0.0), (11, -1.0), (16, 0.0), (ef, 1.0))
    ])
    _make_nla_clip(arm_obj, "Graze", 32, lambda pb, ef: [
        kp(pb["head"], f, rot=(0.75 * b, 0, 0)) for f, b in ((1, 0.0), (12, 1.0), (22, 0.85), (ef, 0.0))
    ])

    bpy.ops.object.mode_set(mode="OBJECT")
    _export_rigged_glb(out_path)


def build_pig(out_path: str):
    kit.reset_scene()
    pink = kit.make_pbr_material("mat_pig_skin", "#E49A8E", roughness=0.76)
    snout = kit.make_pbr_material("mat_pig_snout", "#D47A6E", roughness=0.72)
    hoof = kit.make_pbr_material("mat_pig_hoof", "#3B322C", roughness=0.80)
    mats = [pink, snout, hoof]

    arm_data = bpy.data.armatures.new("PigRig")
    arm_obj = bpy.data.objects.new("PigArmature", arm_data)
    kit.link_obj(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    def bone(n, h, t, p=None):
        b = eb.new(n)
        b.head, b.tail, b.parent = Vector(h), Vector(t), p
        return b

    b_body = bone("body", (0, 0, 0.34), (0, 0.24, 0.36))
    bone("head", (0, 0.30, 0.38), (0, 0.50, 0.36), b_body)
    bone("leg_fl", (-0.14, 0.18, 0.24), (-0.14, 0.18, 0.0), b_body)
    bone("leg_fr", (0.14, 0.18, 0.24), (0.14, 0.18, 0.0), b_body)
    bone("leg_bl", (-0.14, -0.18, 0.24), (-0.14, -0.18, 0.0), b_body)
    bone("leg_br", (0.14, -0.18, 0.24), (0.14, -0.18, 0.0), b_body)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh_data = bpy.data.meshes.new("PigMesh")
    mesh_obj = bpy.data.objects.new("PigMesh", mesh_data)
    kit.link_obj(mesh_obj)
    for m in mats:
        mesh_obj.data.materials.append(m)
    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj

    vg = {b.name: mesh_obj.vertex_groups.new(name=b.name).index for b in arm_data.bones}
    bm = bmesh.new()
    deform = bm.verts.layers.deform.verify()

    _add_weighted(bm, deform, vg["body"], lambda t: (
        kit.add_icosphere(t, 0.26, 2, (0, -0.02, 0.35), (0.95, 1.38, 0.88), mat_idx=0, smooth=True),
        kit.add_icosphere(t, 0.04, 1, (0, -0.37, 0.38), mat_idx=1, smooth=True),
    ))
    _add_weighted(bm, deform, vg["head"], lambda t: (
        kit.add_icosphere(t, 0.15, 2, (0, 0.34, 0.36), (0.95, 1.05, 0.92), mat_idx=0, smooth=True),
        kit.add_cylinder(t, 0.07, 0.065, 0.08, 12, (0, 0.48, 0.33), (math.radians(90), 0, 0), mat_idx=1),
        kit.add_box(t, (0.07, 0.03, 0.08), (-0.11, 0.32, 0.48), (0.25, 0.35, 0), mat_idx=1),
        kit.add_box(t, (0.07, 0.03, 0.08), (0.11, 0.32, 0.48), (0.25, -0.35, 0), mat_idx=1),
    ))
    for name, lx, ly in (("leg_fl", -0.14, 0.18), ("leg_fr", 0.14, 0.18), ("leg_bl", -0.14, -0.18), ("leg_br", 0.14, -0.18)):
        _add_weighted(bm, deform, vg[name], lambda t, x=lx, y=ly: (
            kit.add_cylinder(t, 0.046, 0.038, 0.22, 10, (x, y, 0.13), mat_idx=0),
            kit.add_cylinder(t, 0.042, 0.042, 0.05, 10, (x, y, 0.025), mat_idx=2),
        ))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        for loop in f.loops:
            loop[uv_layer].uv = (loop.vert.co.x * 0.5 + 0.5, loop.vert.co.z * 0.5 + 0.5)
    bm.to_mesh(mesh_data)
    bm.free()

    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")
    arm_obj.animation_data_create()

    def kp(b, f, loc=None, rot=None):
        if loc:
            b.location = loc
            b.keyframe_insert("location", frame=f)
        if rot:
            b.rotation_euler = rot
            b.keyframe_insert("rotation_euler", frame=f)

    _make_nla_clip(arm_obj, "Idle", 36, lambda pb, ef: [
        kp(pb["head"], f, rot=(0.05 * math.sin(f * 0.2), 0, 0.12 * math.sin(f * 0.12))) for f in (1, 18, ef)
    ])
    _make_nla_clip(arm_obj, "Walk", 18, lambda pb, ef: [
        (kp(pb["body"], f, loc=(0, 0.015 * abs(s), 0)),
         kp(pb["leg_fl"], f, rot=(0.45 * s, 0, 0)),
         kp(pb["leg_br"], f, rot=(0.45 * s, 0, 0)),
         kp(pb["leg_fr"], f, rot=(-0.45 * s, 0, 0)),
         kp(pb["leg_bl"], f, rot=(-0.45 * s, 0, 0)))
        for f, s in ((1, 1.0), (5, 0.0), (10, -1.0), (14, 0.0), (ef, 1.0))
    ])
    _make_nla_clip(arm_obj, "Graze", 28, lambda pb, ef: [
        kp(pb["head"], f, rot=(0.55 * b, 0, 0)) for f, b in ((1, 0.0), (10, 1.0), (18, 0.8), (ef, 0.0))
    ])

    bpy.ops.object.mode_set(mode="OBJECT")
    _export_rigged_glb(out_path)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "charaktere")
    os.makedirs(out_dir, exist_ok=True)
    build_chicken(os.path.join(out_dir, "chicken.glb"))
    build_sheep(os.path.join(out_dir, "sheep.glb"))
    build_pig(os.path.join(out_dir, "pig.glb"))
