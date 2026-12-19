"""Generate rigged & animated medieval villager -> assets/models/charaktere/villager.glb."""

import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector
import medieval_kit as kit


def append_part_with_group(
    bm: bmesh.types.BMesh,
    deform_layer,
    group_idx: int,
    builder_fn,
):
    """Build geometry in temp BMesh, copy into main BMesh, and assign 100% weight to group_idx."""
    temp = bmesh.new()
    builder_fn(temp)
    vmap = {}
    for v in temp.verts:
        nv = bm.verts.new(v.co)
        nv[deform_layer][group_idx] = 1.0
        vmap[v] = nv
    for f in temp.faces:
        try:
            nf = bm.faces.new([vmap[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
        except ValueError:
            pass
    temp.free()


def build_villager(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    mats = [
        pal["skin_warm"],    # 0
        pal["tunic_blue"],   # 1
        pal["apron_cream"],  # 2
        pal["pants_brown"],  # 3
        pal["boots_dark"],   # 4
        pal["oak_dark"],     # 5 (belt/hood trim)
        pal["brass"],        # 6 (buckle)
    ]

    # 1. Build Armature first (Facing +Y in Blender -> exports to -Z in glTF!)
    arm_data = bpy.data.armatures.new("VillagerRig")
    arm_obj = bpy.data.objects.new("VillagerArmature", arm_data)
    kit.link_obj(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    eb = arm_data.edit_bones

    def add_bone(name, head, tail, parent=None, deform=True):
        b = eb.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        b.parent = parent
        b.use_deform = deform
        return b

    b_root = add_bone("root", (0, 0, 0), (0, 0, 0.25))
    b_hips = add_bone("hips", (0, 0, 0.72), (0, 0, 0.90), b_root)
    b_spine = add_bone("spine", (0, 0, 0.90), (0, 0, 1.08), b_hips)
    b_chest = add_bone("chest", (0, 0, 1.08), (0, 0, 1.28), b_spine)
    b_neck = add_bone("neck", (0, 0, 1.28), (0, 0, 1.36), b_chest)
    b_head = add_bone("head", (0, 0, 1.36), (0, 0, 1.64), b_neck)

    # Carry socket in front of chest (+Y in Blender -> -Z in glTF)
    add_bone("socket_carry", (0.0, 0.36, 1.02), (0.0, 0.56, 1.02), b_chest, deform=False)

    # Arms (+X is left of character when facing +Y? Right-handed: facing +Y means -X is character's left, +X is right)
    b_ua_l = add_bone("upper_arm_l", (-0.23, 0, 1.23), (-0.31, 0, 1.01), b_chest)
    b_fa_l = add_bone("forearm_l", (-0.31, 0, 1.01), (-0.34, 0.04, 0.80), b_ua_l)
    b_ha_l = add_bone("hand_l", (-0.34, 0.04, 0.80), (-0.34, 0.06, 0.70), b_fa_l)
    add_bone("socket_hand_l", (-0.34, 0.06, 0.75), (-0.34, 0.16, 0.75), b_ha_l, deform=False)

    b_ua_r = add_bone("upper_arm_r", (0.23, 0, 1.23), (0.31, 0, 1.01), b_chest)
    b_fa_r = add_bone("forearm_r", (0.31, 0, 1.01), (0.34, 0.04, 0.80), b_ua_r)
    b_ha_r = add_bone("hand_r", (0.34, 0.04, 0.80), (0.34, 0.06, 0.70), b_fa_r)
    add_bone("socket_hand_r", (0.34, 0.06, 0.75), (0.34, 0.16, 0.75), b_ha_r, deform=False)

    # Legs
    b_th_l = add_bone("thigh_l", (-0.11, 0, 0.72), (-0.11, 0, 0.40), b_hips)
    b_sh_l = add_bone("shin_l", (-0.11, 0, 0.40), (-0.11, 0, 0.12), b_th_l)
    add_bone("foot_l", (-0.11, 0, 0.12), (-0.11, 0.16, 0.04), b_sh_l)

    b_th_r = add_bone("thigh_r", (0.11, 0, 0.72), (0.11, 0, 0.40), b_hips)
    b_sh_r = add_bone("shin_r", (0.11, 0, 0.40), (0.11, 0, 0.12), b_th_r)
    add_bone("foot_r", (0.11, 0, 0.12), (0.11, 0.16, 0.04), b_sh_r)

    bpy.ops.object.mode_set(mode="OBJECT")

    # 2. Build Stylized Villager Mesh with Vertex Groups matching bone names
    mesh_data = bpy.data.meshes.new("VillagerMesh")
    mesh_obj = bpy.data.objects.new("VillagerMesh", mesh_data)
    kit.link_obj(mesh_obj)

    bone_names = [b.name for b in arm_data.bones if b.use_deform]
    vg_map = {name: mesh_obj.vertex_groups.new(name=name).index for name in bone_names}

    bm = bmesh.new()
    deform = bm.verts.layers.deform.new()

    # Hips / Pelvis + Tunic skirt flare + Belt (High Poly)
    def build_hips(t):
        kit.add_cylinder(t, 0.23, 0.20, 0.24, 24, (0, 0, 0.78), mat_idx=1)
        kit.add_cylinder(t, 0.218, 0.218, 0.075, 24, (0, 0, 0.88), mat_idx=5)
        kit.add_box(t, (0.085, 0.055, 0.075), (0, 0.21, 0.88), mat_idx=6, bevel=0.012)
        kit.add_box(t, (0.24, 0.05, 0.34), (0, 0.19, 0.71), mat_idx=2, bevel=0.015)

    # Spine / Waist
    def build_spine(t):
        kit.add_cylinder(t, 0.20, 0.22, 0.22, 24, (0, 0, 0.99), mat_idx=1)
        kit.add_box(t, (0.24, 0.05, 0.20), (0, 0.20, 0.99), mat_idx=2, bevel=0.015)

    # Chest + Shoulders + Collar fold
    def build_chest(t):
        kit.add_cylinder(t, 0.22, 0.19, 0.24, 24, (0, 0, 1.18), mat_idx=1)
        kit.add_box(t, (0.22, 0.05, 0.18), (0, 0.19, 1.16), mat_idx=2, bevel=0.015)
        kit.add_cylinder(t, 0.215, 0.155, 0.085, 24, (0, -0.02, 1.29), mat_idx=5)

    # Head + Cozy Hood/Cap + Nose + Ears + Eyes (High Poly subdiv=3)
    def build_head(t):
        kit.add_icosphere(t, 0.155, 3, (0, 0.01, 1.49), (0.95, 1.0, 1.08), jitter=0.015, seed=11, mat_idx=0, smooth=True)
        kit.add_icosphere(t, 0.032, 2, (0, 0.16, 1.48), (0.9, 1.2, 0.9), mat_idx=0, smooth=True)
        for ex in (-0.145, 0.145):
            kit.add_icosphere(t, 0.028, 2, (ex, 0.0, 1.49), (0.45, 0.85, 1.15), mat_idx=0, smooth=True)
        for ex in (-0.052, 0.052):
            kit.add_icosphere(t, 0.017, 2, (ex, 0.142, 1.515), (1.0, 0.7, 1.1), mat_idx=4, smooth=True)
        kit.add_icosphere(t, 0.172, 3, (0, -0.03, 1.52), (1.02, 1.05, 1.05), jitter=0.02, seed=22, mat_idx=1, smooth=True)
        kit.add_icosphere(t, 0.092, 2, (0, -0.14, 1.45), (0.9, 1.3, 0.8), mat_idx=1, smooth=True)

    append_part_with_group(bm, deform, vg_map["hips"], build_hips)
    append_part_with_group(bm, deform, vg_map["spine"], build_spine)
    append_part_with_group(bm, deform, vg_map["chest"], build_chest)
    append_part_with_group(bm, deform, vg_map["head"], build_head)

    # Arms (20-segment smooth cylinders + subdiv=3 sculpted hands + thumbs)
    for side, sx in (("l", -1.0), ("r", 1.0)):
        append_part_with_group(
            bm, deform, vg_map[f"upper_arm_{side}"],
            lambda t, s=sx: kit.add_cylinder(t, 0.074, 0.064, 0.24, 20, (s * 0.27, 0, 1.12), (0, s * 0.28, 0), mat_idx=1),
        )
        append_part_with_group(
            bm, deform, vg_map[f"forearm_{side}"],
            lambda t, s=sx: kit.add_cylinder(t, 0.062, 0.050, 0.22, 20, (s * 0.325, 0.02, 0.91), (-0.12, s * 0.12, 0), mat_idx=0),
        )
        append_part_with_group(
            bm, deform, vg_map[f"hand_{side}"],
            lambda t, s=sx: (
                kit.add_icosphere(t, 0.058, 3, (s * 0.34, 0.05, 0.76), (0.85, 1.05, 1.15), mat_idx=0, smooth=True),
                kit.add_icosphere(t, 0.024, 2, (s * 0.30, 0.08, 0.77), (0.8, 1.2, 0.9), mat_idx=0, smooth=True),
            ),
        )

    # Legs & Boots (20-segment trousers/boots + boot cuffs & beveled soles)
    for side, sx in (("l", -1.0), ("r", 1.0)):
        append_part_with_group(
            bm, deform, vg_map[f"thigh_{side}"],
            lambda t, s=sx: kit.add_cylinder(t, 0.090, 0.074, 0.33, 20, (s * 0.11, 0, 0.56), mat_idx=3),
        )
        append_part_with_group(
            bm, deform, vg_map[f"shin_{side}"],
            lambda t, s=sx: (
                kit.add_cylinder(t, 0.072, 0.065, 0.14, 20, (s * 0.11, 0, 0.34), mat_idx=3),
                kit.add_cylinder(t, 0.082, 0.082, 0.04, 20, (s * 0.11, 0, 0.27), mat_idx=5),
                kit.add_cylinder(t, 0.076, 0.072, 0.18, 20, (s * 0.11, 0, 0.18), mat_idx=4),
            ),
        )
        append_part_with_group(
            bm, deform, vg_map[f"foot_{side}"],
            lambda t, s=sx: (
                kit.add_box(t, (0.125, 0.235, 0.05), (s * 0.11, 0.06, 0.025), mat_idx=5, bevel=0.012),
                kit.add_icosphere(t, 0.068, 2, (s * 0.11, 0.09, 0.068), (0.88, 1.55, 0.72), mat_idx=4, smooth=True),
            ),
        )

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(mesh_data)
    bm.free()
    for m in mats:
        mesh_data.materials.append(m)

    # Add UVMap
    uv = mesh_data.uv_layers.new(name="UVMap")
    for poly in mesh_data.polygons:
        for li in poly.loop_indices:
            v = mesh_data.vertices[mesh_data.loops[li].vertex_index].co
            uv.data[li].uv = (v.x * 0.5 + 0.5, v.z * 0.5)

    # Parent mesh to armature with Armature modifier
    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj

    # 3. Create 4 Mandatory Animation Clips (Idle, Walk, WalkCarry, Work)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "XYZ"

    arm_obj.animation_data_create()

    def make_clip(name: str, end_frame: int, key_fn):
        act = bpy.data.actions.new(name=name)
        arm_obj.animation_data.action = act
        # Reset all poses first
        for pb in arm_obj.pose.bones:
            pb.location = (0, 0, 0)
            pb.rotation_euler = (0, 0, 0)
        key_fn(arm_obj.pose.bones, end_frame)
        # Push onto NLA track so glTF exporter exports all 4 named clips cleanly
        track = arm_obj.animation_data.nla_tracks.new()
        track.name = name
        track.strips.new(name, 1, act)
        arm_obj.animation_data.action = None

    def key_pose(pb, frame: int, rot=None, loc=None):
        if rot is not None:
            pb.rotation_euler = rot
            pb.keyframe_insert(data_path="rotation_euler", frame=frame)
        if loc is not None:
            pb.location = loc
            pb.keyframe_insert(data_path="location", frame=frame)

    # Clip 1: Idle (48 frames @ 24fps = 2.0s)
    def anim_idle(pb, end_f):
        for f, dz, tilt in ((1, 0.0, 0.0), (24, 0.015, 0.04), (end_f, 0.0, 0.0)):
            key_pose(pb["hips"], f, loc=(0, dz, 0))
            key_pose(pb["chest"], f, rot=(tilt, 0, 0))
            key_pose(pb["head"], f, rot=(-tilt * 0.5, 0, math.sin(f * 0.1) * 0.08))

    # Clip 2: Walk (22 frames @ 24fps = ~0.92s)
    def anim_walk(pb, end_f):
        for f, s in ((1, 1.0), (7, 0.0), (12, -1.0), (17, 0.0), (end_f, 1.0)):
            key_pose(pb["hips"], f, loc=(0, 0.025 * abs(s), 0))
            key_pose(pb["thigh_l"], f, rot=(0.55 * s, 0, 0))
            key_pose(pb["thigh_r"], f, rot=(-0.55 * s, 0, 0))
            key_pose(pb["shin_l"], f, rot=(-0.35 * max(0.0, -s), 0, 0))
            key_pose(pb["shin_r"], f, rot=(-0.35 * max(0.0, s), 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(-0.45 * s, 0, 0))
            key_pose(pb["upper_arm_r"], f, rot=(0.45 * s, 0, 0))
            key_pose(pb["chest"], f, rot=(0.06, 0, 0.06 * s))

    # Clip 3: WalkCarry (arms bent forward holding crate at socket_carry!)
    def anim_walk_carry(pb, end_f):
        for f, s in ((1, 1.0), (7, 0.0), (12, -1.0), (17, 0.0), (end_f, 1.0)):
            key_pose(pb["hips"], f, loc=(0, 0.02 * abs(s), 0))
            key_pose(pb["thigh_l"], f, rot=(0.48 * s, 0, 0))
            key_pose(pb["thigh_r"], f, rot=(-0.48 * s, 0, 0))
            key_pose(pb["shin_l"], f, rot=(-0.30 * max(0.0, -s), 0, 0))
            key_pose(pb["shin_r"], f, rot=(-0.30 * max(0.0, s), 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.55, 0, 0.18))
            key_pose(pb["forearm_l"], f, rot=(0.75, 0, -0.25))
            key_pose(pb["upper_arm_r"], f, rot=(0.55, 0, -0.18))
            key_pose(pb["forearm_r"], f, rot=(0.75, 0, 0.25))
            key_pose(pb["chest"], f, rot=(-0.06, 0, 0.04 * s))

    # Clip 4: Work (28 frames @ 24fps = ~1.17s)
    def anim_work(pb, end_f):
        for f, bend in ((1, 0.0), (14, 1.0), (end_f, 0.0)):
            key_pose(pb["spine"], f, rot=(0.35 * bend, 0, 0))
            key_pose(pb["upper_arm_r"], f, rot=(0.95 * bend + 0.3, 0, 0))
            key_pose(pb["forearm_r"], f, rot=(0.55, 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.45 * bend + 0.2, 0, 0))

    make_clip("Idle", 48, anim_idle)
    make_clip("Walk", 22, anim_walk)
    make_clip("WalkCarry", 22, anim_walk_carry)
    make_clip("Work", 28, anim_work)

    bpy.ops.object.mode_set(mode="OBJECT")

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    # Mesh is already triangulated in BMesh before Armature modifier!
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
    print(f"Exported {out_path} with {sum(len(p.vertices)-2 for p in mesh_obj.data.polygons)} tris")


if __name__ == "__main__":
    build_villager(os.path.join(ROOT_DIR, "assets", "models", "charaktere", "villager.glb"))
