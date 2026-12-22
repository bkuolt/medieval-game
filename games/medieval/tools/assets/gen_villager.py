"""Generate stylized, textured, smooth-weighted medieval villager -> assets/models/charaktere/villager.glb."""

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

TEX_DIR = os.path.join(ROOT_DIR, "assets", "textures")


def _make_atlas_face_material(name: str = "mat_villager_face") -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(TEX_DIR, "villager_atlas.png"))
    tex.image.colorspace_settings.name = "sRGB"
    bsdf.inputs["Roughness"].default_value = 0.72
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def append_part_with_weights(
    bm: bmesh.types.BMesh,
    deform_layer,
    builder_fn,
    weight_fn,
    uv_layer=None,
    uv_fn=None,
):
    """Build geometry in temp BMesh, copy into main BMesh with custom per-vertex weights & optional UVs."""
    temp = bmesh.new()
    builder_fn(temp)
    vmap = {}
    for v in temp.verts:
        nv = bm.verts.new(v.co)
        for vg_idx, w in weight_fn(v.co):
            if w > 0.001:
                nv[deform_layer][vg_idx] = w
        vmap[v] = nv
    for f in temp.faces:
        try:
            nf = bm.faces.new([vmap[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
            if uv_layer is not None and uv_fn is not None:
                for loop in nf.loops:
                    loop[uv_layer].uv = uv_fn(loop.vert.co)
        except ValueError:
            pass
    temp.free()


def append_part_with_group(bm: bmesh.types.BMesh, deform_layer, group_idx: int, builder_fn):
    append_part_with_weights(bm, deform_layer, builder_fn, lambda _co: ((group_idx, 1.0),))


def _joint_blend(z: float, z_lo: float, z_hi: float, vg_lo: int, vg_hi: int):
    if z <= z_lo:
        return ((vg_lo, 1.0),)
    if z >= z_hi:
        return ((vg_hi, 1.0),)
    t = (z - z_lo) / max(1e-4, z_hi - z_lo)
    # Smoothstep around the joint center (0.7 / 0.3 style overlap)
    s = t * t * (3.0 - 2.0 * t)
    return ((vg_lo, 1.0 - s), (vg_hi, s))


def _add_capsule(bm: bmesh.types.BMesh, r_bot: float, r_top: float, height: float, center, segs: int = 14, mat_idx: int = 0):
    kit.add_cylinder(bm, r_bot, r_top, height, segs, center, mat_idx=mat_idx)
    cx, cy, cz = center
    kit.add_icosphere(bm, r_bot * 0.96, 1, (cx, cy, cz - height * 0.5), mat_idx=mat_idx, smooth=True)
    kit.add_icosphere(bm, r_top * 0.96, 1, (cx, cy, cz + height * 0.5), mat_idx=mat_idx, smooth=True)


def build_villager(out_path: str, beard: bool = False, skirt: bool = False):
    kit.reset_scene()
    pal = kit.create_palette()
    face_mat = _make_atlas_face_material()
    hair_mat = kit.make_pbr_material("mat_hair_brown", "#5A3B26", roughness=0.84)
    mats = [
        pal["skin_warm"],    # 0
        pal["tunic_blue"],   # 1
        pal["apron_cream"],  # 2
        pal["pants_brown"],  # 3
        pal["boots_dark"],   # 4
        pal["oak_dark"],     # 5 (belt)
        pal["brass"],        # 6 (buckle)
        face_mat,            # 7 (textured face atlas)
        hair_mat,            # 8 (hair cap / braids)
    ]

    # 1. Build Armature (Facing +Y in Blender -> exports to -Z in glTF!)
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
    add_bone("head", (0, 0, 1.36), (0, 0, 1.66), b_neck)

    # Carry & ground-level push sockets (+Y in Blender -> -Z in glTF)
    add_bone("socket_carry", (0.0, 0.36, 1.02), (0.0, 0.56, 1.02), b_chest, deform=False)
    add_bone("socket_push", (0.0, 0.64, 0.0), (0.0, 0.84, 0.0), b_root, deform=False)

    # Arms
    b_ua_l = add_bone("upper_arm_l", (-0.23, 0, 1.23), (-0.30, 0, 1.01), b_chest)
    b_fa_l = add_bone("forearm_l", (-0.30, 0, 1.01), (-0.32, 0.04, 0.80), b_ua_l)
    b_ha_l = add_bone("hand_l", (-0.32, 0.04, 0.80), (-0.32, 0.06, 0.70), b_fa_l)
    add_bone("socket_hand_l", (-0.32, 0.06, 0.74), (-0.32, 0.16, 0.74), b_ha_l, deform=False)

    b_ua_r = add_bone("upper_arm_r", (0.23, 0, 1.23), (0.30, 0, 1.01), b_chest)
    b_fa_r = add_bone("forearm_r", (0.30, 0, 1.01), (0.32, 0.04, 0.80), b_ua_r)
    b_ha_r = add_bone("hand_r", (0.32, 0.04, 0.80), (0.32, 0.06, 0.70), b_fa_r)
    add_bone("socket_hand_r", (0.32, 0.06, 0.74), (0.32, 0.16, 0.74), b_ha_r, deform=False)

    # Legs
    b_th_l = add_bone("thigh_l", (-0.11, 0, 0.72), (-0.11, 0, 0.40), b_hips)
    b_sh_l = add_bone("shin_l", (-0.11, 0, 0.40), (-0.11, 0, 0.12), b_th_l)
    add_bone("foot_l", (-0.11, 0, 0.12), (-0.11, 0.16, 0.04), b_sh_l)

    b_th_r = add_bone("thigh_r", (0.11, 0, 0.72), (0.11, 0, 0.40), b_hips)
    b_sh_r = add_bone("shin_r", (0.11, 0, 0.40), (0.11, 0, 0.12), b_th_r)
    add_bone("foot_r", (0.11, 0, 0.12), (0.11, 0.16, 0.04), b_sh_r)

    bpy.ops.object.mode_set(mode="OBJECT")

    # 2. Build Mesh with Vertex Groups & Atlas UVs
    mesh_data = bpy.data.meshes.new("VillagerMesh")
    mesh_obj = bpy.data.objects.new("VillagerMesh", mesh_data)
    kit.link_obj(mesh_obj)
    for m in mats:
        mesh_obj.data.materials.append(m)

    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm_obj

    vg = {}
    for b in arm_data.bones:
        if b.use_deform:
            vg[b.name] = mesh_obj.vertex_groups.new(name=b.name).index

    bm = bmesh.new()
    deform = bm.verts.layers.deform.verify()
    uv_layer = bm.loops.layers.uv.verify()

    # Pelvis / hips & skirt or tunic hem
    if skirt:
        append_part_with_weights(
            bm,
            deform,
            lambda t: (
                kit.add_cylinder(t, 0.30, 0.19, 0.46, 18, (0, 0, 0.62), mat_idx=1),
                kit.add_cylinder(t, 0.28, 0.18, 0.38, 16, (0, 0.03, 0.62), mat_idx=2),
            ),
            lambda co: _joint_blend(co.z, 0.72, 0.88, vg["hips"], vg["spine"]),
        )
    else:
        append_part_with_weights(
            bm,
            deform,
            lambda t: (
                kit.add_cylinder(t, 0.19, 0.18, 0.24, 16, (0, 0, 0.76), mat_idx=1),
                kit.add_cylinder(t, 0.22, 0.19, 0.18, 16, (0, 0, 0.64), mat_idx=1),
                kit.add_cylinder(t, 0.17, 0.16, 0.26, 14, (0, 0.03, 0.74), mat_idx=2),
            ),
            lambda co: _joint_blend(co.z, 0.74, 0.88, vg["hips"], vg["spine"]),
        )

    # Belt + Brass Buckle on hips/spine junction
    append_part_with_group(
        bm,
        deform,
        vg["hips"],
        lambda t: (
            kit.add_cylinder(t, 0.195, 0.195, 0.07, 16, (0, 0, 0.84), mat_idx=5),
            kit.add_box(t, (0.08, 0.035, 0.075), (0, 0.195, 0.84), mat_idx=6, bevel=0.008),
        ),
    )

    # Spine & Chest (softly blended across spine <-> chest)
    torso_w = lambda co: _joint_blend(co.z, 0.96, 1.14, vg["spine"], vg["chest"])
    append_part_with_weights(
        bm,
        deform,
        lambda t: (
            kit.add_cylinder(t, 0.18, 0.21, 0.22, 16, (0, 0, 0.98), mat_idx=1),
            kit.add_cylinder(t, 0.21, 0.19, 0.22, 16, (0, 0, 1.17), mat_idx=1),
            # Padded collar & shoulder yoke
            kit.add_icosphere(t, 0.19, 2, (0, 0, 1.24), (1.18, 0.76, 0.45), mat_idx=1, smooth=True),
            # Apron bib on front chest
            kit.add_box(t, (0.21, 0.05, 0.34), (0, 0.17, 1.03), mat_idx=2, bevel=0.015),
        ),
        torso_w,
    )

    # Neck + Head with Textured Villager Atlas UVs
    u_off = 0.50 if beard else 0.0

    def face_uv(co: Vector):
        # Head center at (0, 0, 1.51). Front is +Y, X left/right, Z up/down.
        dx = max(-0.18, min(0.18, co.x))
        dz = max(-0.18, min(0.18, co.z - 1.51))
        if co.y >= -0.02:
            u = 0.25 + u_off - (dx / 0.18) * 0.20
            v = 0.75 + (dz / 0.18) * 0.20
        else:
            # Back of head maps to solid skin corner inside the face quadrant
            u = 0.04 + u_off
            v = 0.96
        return (max(0.02 + u_off, min(0.48 + u_off, u)), max(0.52, min(0.98, v)))

    append_part_with_group(
        bm,
        deform,
        vg["neck"],
        lambda t: kit.add_cylinder(t, 0.072, 0.068, 0.13, 12, (0, 0, 1.33), mat_idx=0),
    )

    append_part_with_weights(
        bm,
        deform,
        lambda t: (
            kit.add_icosphere(t, 0.168, 3, (0, 0.0, 1.51), (0.94, 1.02, 1.08), mat_idx=7, smooth=True),
        ),
        lambda _co: ((vg["head"], 1.0),),
        uv_layer=uv_layer,
        uv_fn=face_uv,
    )
    append_part_with_group(
        bm,
        deform,
        vg["head"],
        lambda t: (
            # Sculpted 3D nose & ears
            kit.add_icosphere(t, 0.032, 1, (0.0, 0.17, 1.50), (0.85, 1.05, 1.1), mat_idx=0, smooth=True),
            kit.add_icosphere(t, 0.030, 1, (-0.155, 0.0, 1.50), (0.55, 0.85, 1.0), mat_idx=0, smooth=True),
            kit.add_icosphere(t, 0.030, 1, (0.155, 0.0, 1.50), (0.55, 0.85, 1.0), mat_idx=0, smooth=True),
            # Stylized sculpted hair cap (back + top + sideburns)
            kit.add_icosphere(t, 0.174, 2, (0.0, -0.025, 1.54), (0.98, 0.98, 0.92), mat_idx=8, smooth=True),
        ),
    )

    # Arms with overlapping capsule joints (chest -> upper_arm -> forearm -> hand)
    for side, sx in (("l", -1.0), ("r", 1.0)):
        ua_vg = vg[f"upper_arm_{side}"]
        fa_vg = vg[f"forearm_{side}"]
        ha_vg = vg[f"hand_{side}"]
        x0 = sx * 0.24
        x1 = sx * 0.30
        # Rolled sleeve upper arm
        append_part_with_weights(
            bm,
            deform,
            lambda t, x=(x0 + x1) * 0.5: (
                kit.add_icosphere(t, 0.072, 2, (x0, 0, 1.23), mat_idx=1, smooth=True),
                _add_capsule(t, 0.058, 0.064, 0.22, (x, 0, 1.12), segs=12, mat_idx=1),
            ),
            lambda co: _joint_blend(co.z, 1.00, 1.08, fa_vg, ua_vg),
        )
        # Forearm + wrist cuff
        append_part_with_weights(
            bm,
            deform,
            lambda t: (
                _add_capsule(t, 0.045, 0.054, 0.21, (x1, 0.02, 0.91), segs=12, mat_idx=0),
                kit.add_cylinder(t, 0.060, 0.060, 0.04, 12, (x1, 0.01, 1.00), mat_idx=2),
            ),
            lambda co: _joint_blend(co.z, 0.78, 0.86, ha_vg, fa_vg),
        )
        # Hand
        append_part_with_group(
            bm,
            deform,
            ha_vg,
            lambda t: kit.add_icosphere(t, 0.048, 2, (x1, 0.05, 0.76), (0.85, 1.1, 1.15), mat_idx=0, smooth=True),
        )

    # Legs with smooth knee blend
    if not skirt:
        for side, sx in (("l", -1.0), ("r", 1.0)):
            th_vg = vg[f"thigh_{side}"]
            sh_vg = vg[f"shin_{side}"]
            ft_vg = vg[f"foot_{side}"]
            lx = sx * 0.11
            append_part_with_weights(
                bm,
                deform,
                lambda t: _add_capsule(t, 0.068, 0.082, 0.34, (lx, 0, 0.56), segs=12, mat_idx=3),
                lambda co: _joint_blend(co.z, 0.37, 0.45, sh_vg, th_vg),
            )
            append_part_with_weights(
                bm,
                deform,
                lambda t: (
                    _add_capsule(t, 0.055, 0.066, 0.28, (lx, 0, 0.26), segs=12, mat_idx=3),
                    kit.add_cylinder(t, 0.068, 0.072, 0.10, 12, (lx, 0, 0.18), mat_idx=4),
                ),
                lambda co: _joint_blend(co.z, 0.10, 0.16, ft_vg, sh_vg),
            )
            append_part_with_group(
                bm,
                deform,
                ft_vg,
                lambda t: (
                    kit.add_box(t, (0.115, 0.22, 0.095), (lx, 0.05, 0.05), mat_idx=4, bevel=0.018),
                    kit.add_icosphere(t, 0.062, 1, (lx, 0.13, 0.05), (0.95, 1.1, 0.78), mat_idx=4, smooth=True),
                ),
            )
    else:
        # Under-skirt boots anchored cleanly to feet so step swing peeks under hem
        for side, sx in (("l", -1.0), ("r", 1.0)):
            sh_vg = vg[f"shin_{side}"]
            ft_vg = vg[f"foot_{side}"]
            lx = sx * 0.10
            append_part_with_group(
                bm,
                deform,
                sh_vg,
                lambda t: kit.add_cylinder(t, 0.052, 0.060, 0.26, 10, (lx, 0, 0.24), mat_idx=4),
            )
            append_part_with_group(
                bm,
                deform,
                ft_vg,
                lambda t: kit.add_box(t, (0.105, 0.21, 0.09), (lx, 0.05, 0.048), mat_idx=4, bevel=0.018),
            )

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(mesh_data)
    bm.free()

    # 3. Animate NLA tracks: Idle, Walk, WalkCarry, WalkPush, Work
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")
    arm_obj.animation_data_create()

    def make_clip(name: str, frame_end: int, key_fn):
        act = bpy.data.actions.new(name=name)
        arm_obj.animation_data.action = act
        pb = arm_obj.pose.bones
        for b in pb:
            b.rotation_mode = "XYZ"
            b.location = (0, 0, 0)
            b.rotation_euler = (0, 0, 0)
        key_fn(pb, frame_end)
        track = arm_obj.animation_data.nla_tracks.new()
        track.name = name
        strip = track.strips.new(name, 1, act)
        strip.action_frame_start = 1
        strip.action_frame_end = frame_end
        arm_obj.animation_data.action = None

    def key_pose(pb_bone, f, loc=None, rot=None):
        if loc is not None:
            pb_bone.location = loc
            pb_bone.keyframe_insert(data_path="location", frame=f)
        if rot is not None:
            pb_bone.rotation_euler = rot
            pb_bone.keyframe_insert(data_path="rotation_euler", frame=f)

    def anim_idle(pb, end_f):
        for f in (1, 16, 32, end_f):
            tilt = 0.03 * math.sin((f / end_f) * math.tau)
            key_pose(pb["chest"], f, rot=(tilt, 0, 0))
            key_pose(pb["head"], f, rot=(-tilt * 0.5, 0, math.sin(f * 0.1) * 0.08))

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

    def anim_walk_push(pb, end_f):
        # Leaning forward gripping wheelbarrow handles low & in front
        for f, s in ((1, 1.0), (7, 0.0), (12, -1.0), (17, 0.0), (end_f, 1.0)):
            key_pose(pb["hips"], f, loc=(0, 0.02 * abs(s), 0))
            key_pose(pb["spine"], f, rot=(0.14, 0, 0))
            key_pose(pb["chest"], f, rot=(0.16, 0, 0.04 * s))
            key_pose(pb["head"], f, rot=(-0.18, 0, 0))
            key_pose(pb["thigh_l"], f, rot=(0.50 * s, 0, 0))
            key_pose(pb["thigh_r"], f, rot=(-0.50 * s, 0, 0))
            key_pose(pb["shin_l"], f, rot=(-0.34 * max(0.0, -s), 0, 0))
            key_pose(pb["shin_r"], f, rot=(-0.34 * max(0.0, s), 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.78, 0, 0.08))
            key_pose(pb["forearm_l"], f, rot=(0.35, 0, 0.0))
            key_pose(pb["upper_arm_r"], f, rot=(0.78, 0, -0.08))
            key_pose(pb["forearm_r"], f, rot=(0.35, 0, 0.0))

    def anim_work(pb, end_f):
        for f, bend in ((1, 0.0), (14, 1.0), (end_f, 0.0)):
            key_pose(pb["spine"], f, rot=(0.35 * bend, 0, 0))
            key_pose(pb["upper_arm_r"], f, rot=(0.95 * bend + 0.3, 0, 0))
            key_pose(pb["forearm_r"], f, rot=(0.55, 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.45 * bend + 0.2, 0, 0))

    def anim_talk(pb, end_f):
        for f, g in ((1, 0.0), (10, 1.0), (19, -0.6), (28, 0.8), (end_f, 0.0)):
            key_pose(pb["chest"], f, rot=(0.04 * abs(g), 0, 0.07 * g))
            key_pose(pb["head"], f, rot=(-0.05 * g, 0.10 * g, 0.06 * g))
            key_pose(pb["upper_arm_r"], f, rot=(0.48 + 0.28 * max(0.0, g), 0, -0.16))
            key_pose(pb["forearm_r"], f, rot=(0.68 + 0.20 * g, 0, 0.18))
            key_pose(pb["upper_arm_l"], f, rot=(0.32 + 0.22 * max(0.0, -g), 0, 0.14))
            key_pose(pb["forearm_l"], f, rot=(0.55, 0, -0.15))

    def anim_sit(pb, end_f):
        for f, b in ((1, 0.0), (16, 1.0), (end_f, 0.0)):
            key_pose(pb["hips"], f, loc=(0, -0.34, 0))
            key_pose(pb["thigh_l"], f, rot=(1.42, 0, 0.08))
            key_pose(pb["thigh_r"], f, rot=(1.42, 0, -0.08))
            key_pose(pb["shin_l"], f, rot=(-1.35, 0, 0))
            key_pose(pb["shin_r"], f, rot=(-1.35, 0, 0))
            key_pose(pb["chest"], f, rot=(0.05 * b, 0, 0))
            key_pose(pb["head"], f, rot=(-0.04 * b, 0.08 * b, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.35, 0, 0.10))
            key_pose(pb["upper_arm_r"], f, rot=(0.35, 0, -0.10))

    def anim_axe_chop(pb, end_f):
        for f, swing in ((1, 0.0), (9, -0.5), (15, 1.0), (end_f, 0.0)):
            key_pose(pb["spine"], f, rot=(0.18 + 0.24 * max(0.0, swing), 0, 0.10 * swing))
            key_pose(pb["chest"], f, rot=(0.10, 0.22 * swing, 0))
            key_pose(pb["upper_arm_r"], f, rot=(0.85 + 0.75 * swing, 0, -0.15))
            key_pose(pb["forearm_r"], f, rot=(0.45 + 0.25 * max(0.0, -swing), 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.75 + 0.65 * swing, 0, 0.15))
            key_pose(pb["forearm_l"], f, rot=(0.40, 0, 0))

    def anim_sow_harvest(pb, end_f):
        for f, swoop in ((1, 0.0), (12, 1.0), (end_f, 0.0)):
            key_pose(pb["spine"], f, rot=(0.52 * swoop, 0, 0))
            key_pose(pb["chest"], f, rot=(0.24 * swoop, 0.18 * swoop, 0))
            key_pose(pb["upper_arm_r"], f, rot=(0.90 * swoop + 0.2, 0, -0.25 * swoop))
            key_pose(pb["forearm_r"], f, rot=(0.45, 0, 0))
            key_pose(pb["upper_arm_l"], f, rot=(0.55 * swoop + 0.15, 0, 0.15))

    make_clip("Idle", 48, anim_idle)
    make_clip("Walk", 22, anim_walk)
    make_clip("WalkCarry", 22, anim_walk_carry)
    make_clip("WalkPush", 22, anim_walk_push)
    make_clip("Work", 28, anim_work)
    make_clip("Talk", 36, anim_talk)
    make_clip("Sit", 32, anim_sit)
    make_clip("AxeChop", 24, anim_axe_chop)
    make_clip("SowHarvest", 26, anim_sow_harvest)

    bpy.ops.object.mode_set(mode="OBJECT")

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
    print(f"Exported {out_path} with {sum(len(p.vertices) - 2 for p in mesh_obj.data.polygons)} tris")


if __name__ == "__main__":
    build_villager(os.path.join(ROOT_DIR, "assets", "models", "charaktere", "villager.glb"))
