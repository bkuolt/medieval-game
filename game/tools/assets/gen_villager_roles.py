"""Generate specialized villager roles (builder, baker, farmer, woman) -> game/assets/models/charaktere/."""

import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))
sys.path.insert(0, SCRIPT_DIR)

import bpy
import bmesh
import medieval_kit as kit
import gen_villager as base_vil


def build_role_villager(out_path: str, role: str):
    is_builder = role == "builder"
    is_woman = role == "woman"
    base_vil.build_villager(out_path, beard=is_builder, skirt=is_woman)

    pal = kit.create_palette()
    if role == "builder":
        tunic = kit.make_pbr_material("mat_tunic_builder", "#8F5A34", roughness=0.82)
        apron = kit.make_pbr_material("mat_apron_builder", "#5C3D26", roughness=0.80)
        hat_mat = kit.make_pbr_material("mat_hat_builder", "#4A3121", roughness=0.78)
    elif role == "baker":
        tunic = kit.make_pbr_material("mat_tunic_baker", "#C8B89E", roughness=0.85)
        apron = kit.make_pbr_material("mat_apron_baker", "#F2ECE0", roughness=0.88)
        hat_mat = apron
    elif role == "woman":
        tunic = kit.make_pbr_material("mat_dress_woman", "#9E3F37", roughness=0.84)
        apron = kit.make_pbr_material("mat_apron_woman", "#EFE5D4", roughness=0.86)
        hat_mat = kit.make_pbr_material("mat_scarf_woman", "#F4EAD6", roughness=0.84)
    else:  # farmer
        tunic = pal["tunic_green"]
        apron = pal["pants_brown"]
        hat_mat = pal["wheat_gold"]

    mesh_obj = next(o for o in bpy.data.objects if o.type == "MESH")
    mesh_obj.data.materials[1] = tunic
    mesh_obj.data.materials[2] = apron
    hat_idx = len(mesh_obj.data.materials)
    mesh_obj.data.materials.append(hat_mat)

    bm = bmesh.new()
    bm.from_mesh(mesh_obj.data)
    deform = bm.verts.layers.deform.verify()
    head_vg = mesh_obj.vertex_groups["head"].index

    temp = bmesh.new()
    if role == "baker":
        kit.add_cylinder(temp, 0.14, 0.15, 0.11, 16, (0.0, 0.0, 1.66), mat_idx=hat_idx)
        kit.add_icosphere(temp, 0.18, 2, (0.0, 0.0, 1.77), (1.05, 1.05, 0.68), mat_idx=hat_idx, smooth=True)
    elif role == "farmer":
        kit.add_cylinder(temp, 0.32, 0.34, 0.03, 20, (0.0, 0.0, 1.63), mat_idx=hat_idx)
        kit.add_cylinder(temp, 0.17, 0.14, 0.14, 16, (0.0, 0.0, 1.71), mat_idx=hat_idx)
    elif role == "woman":
        # Stylized linen headscarf + back hair bun
        kit.add_icosphere(temp, 0.178, 2, (0.0, -0.02, 1.57), (1.04, 1.08, 0.85), mat_idx=hat_idx, smooth=True)
        kit.add_icosphere(temp, 0.085, 2, (0.0, -0.18, 1.48), (0.95, 0.90, 0.90), mat_idx=8, smooth=True)
    else:
        # Builder leather cap with visor
        kit.add_icosphere(temp, 0.175, 2, (0.0, -0.01, 1.60), (1.02, 1.05, 0.72), mat_idx=hat_idx, smooth=True)
        kit.add_box(temp, (0.20, 0.14, 0.025), (0.0, 0.15, 1.59), mat_idx=hat_idx, bevel=0.008)

    vmap = {}
    for v in temp.verts:
        nv = bm.verts.new(v.co)
        nv[deform][head_vg] = 1.0
        vmap[v] = nv
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(mesh_obj.data)
    bm.free()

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
    print(f"Exported role {role} -> {out_path}")


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "charaktere")
    os.makedirs(out_dir, exist_ok=True)
    build_role_villager(os.path.join(out_dir, "villager_builder.glb"), "builder")
    build_role_villager(os.path.join(out_dir, "villager_baker.glb"), "baker")
    build_role_villager(os.path.join(out_dir, "villager_farmer.glb"), "farmer")
    build_role_villager(os.path.join(out_dir, "villager_woman.glb"), "woman")
