"""Reusable Blender 5.x normalization & GLB export utility for games/3d-racer.

Can be used standalone:
  blender -b --python-exit-code 1 --python games/3d-racer/tools/assets/normalize_glb.py -- input.glb output.glb --height 8.5
Or imported as a helper module by gen_*.py scripts.
"""

import math
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for col in list(bpy.data.collections):
        bpy.data.collections.remove(col)
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for mesh in list(bpy.data.meshes):
        bpy.data.meshes.remove(mesh)
    for mat in list(bpy.data.materials):
        bpy.data.materials.remove(mat)
    for img in list(bpy.data.images):
        bpy.data.images.remove(img)
    for ng in list(bpy.data.node_groups):
        bpy.data.node_groups.remove(ng)


def srgb_to_linear(hex_str: str) -> tuple[float, float, float, float]:
    h = hex_str.lstrip("#")
    r, g, b = (int(h[i : i + 2], 16) / 255.0 for i in (0, 2, 4))

    def to_lin(c: float) -> float:
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    return (to_lin(r), to_lin(g), to_lin(b), 1.0)


def make_pbr_mat(
    name: str,
    hex_color: str,
    roughness: float = 0.5,
    metallic: float = 0.0,
    clearcoat: float = 0.0,
    clearcoat_roughness: float = 0.08,
    transmission: float = 0.0,
    ior: float = 1.5,
    emissive_hex: str | None = None,
    emissive_strength: float = 0.0,
    double_sided: bool = False,
) -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.use_backface_culling = not double_sided
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    def set_inp(names, val):
        for n in names:
            if n in bsdf.inputs:
                bsdf.inputs[n].default_value = val
                return

    set_inp(("Base Color",), srgb_to_linear(hex_color))
    set_inp(("Metallic",), metallic)
    set_inp(("Roughness",), roughness)
    set_inp(("IOR",), ior)
    if clearcoat > 0.0:
        set_inp(("Coat Weight", "Clearcoat"), clearcoat)
        set_inp(("Coat Roughness", "Clearcoat Roughness"), clearcoat_roughness)
    if transmission > 0.0:
        set_inp(("Transmission Weight", "Transmission"), transmission)
    if emissive_hex and emissive_strength > 0.0:
        set_inp(("Emission Color", "Emission"), srgb_to_linear(emissive_hex))
        set_inp(("Emission Strength",), emissive_strength)
    return mat


def _ensure_gltf_settings_group():
    ng_name = "glTF Settings"
    if ng_name in bpy.data.node_groups:
        return bpy.data.node_groups[ng_name]
    ng = bpy.data.node_groups.new(ng_name, "ShaderNodeTree")
    ng.interface.new_socket(name="Occlusion", in_out="INPUT", socket_type="NodeSocketFloat")
    return ng


def _load_packed_image(path: str, colorspace: str):
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = colorspace
    try:
        if not img.packed_file:
            img.pack()
    except Exception:
        pass
    return img


def make_textured_pbr_mat(
    name: str,
    tex_paths: dict[str, str],
    tint_hex: str | None = None,
    normal_strength: float = 1.0,
    clearcoat: float = 0.0,
    clearcoat_roughness: float = 0.06,
    sheen: float = 0.0,
    sheen_roughness: float = 0.55,
    transmission: float = 0.0,
    ior: float = 1.5,
    emissive_strength: float = 0.0,
    uv_scale: float = 1.0,
    double_sided: bool = False,
    alpha_mask_cutoff: float | None = None,
) -> bpy.types.Material:
    """Create a glTF-2.0 compliant textured PBR material with embedded PNG maps (Base/Normal/MR/Occ/Emissive)."""
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.use_backface_culling = not double_sided
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    def set_inp(names, val):
        for n in names:
            if n in bsdf.inputs:
                bsdf.inputs[n].default_value = val
                return

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    mapping = nt.nodes.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (uv_scale, uv_scale, 1.0)
    nt.links.new(tex_coord.outputs["UV"], mapping.inputs["Vector"])

    if "base" in tex_paths:
        n_base = nt.nodes.new("ShaderNodeTexImage")
        n_base.image = _load_packed_image(tex_paths["base"], "sRGB")
        nt.links.new(mapping.outputs["Vector"], n_base.inputs["Vector"])
        if tint_hex:
            mix = nt.nodes.new("ShaderNodeMix")
            mix.data_type = "RGBA"
            mix.blend_type = "MULTIPLY"
            mix.inputs["Factor"].default_value = 1.0
            mix.inputs["B"].default_value = srgb_to_linear(tint_hex)
            nt.links.new(n_base.outputs["Color"], mix.inputs["A"])
            nt.links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])
        else:
            nt.links.new(n_base.outputs["Color"], bsdf.inputs["Base Color"])
        if alpha_mask_cutoff is not None:
            math_gt = nt.nodes.new("ShaderNodeMath")
            math_gt.operation = "GREATER_THAN"
            math_gt.inputs[1].default_value = float(alpha_mask_cutoff)
            nt.links.new(n_base.outputs["Alpha"], math_gt.inputs[0])
            nt.links.new(math_gt.outputs["Value"], bsdf.inputs["Alpha"])
            if hasattr(mat, "blend_method"):
                mat.blend_method = "CLIP"
            if hasattr(mat, "alpha_threshold"):
                mat.alpha_threshold = float(alpha_mask_cutoff)

    if "mr" in tex_paths:
        n_mr = nt.nodes.new("ShaderNodeTexImage")
        n_mr.image = _load_packed_image(tex_paths["mr"], "Non-Color")
        nt.links.new(mapping.outputs["Vector"], n_mr.inputs["Vector"])
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(n_mr.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

    if "normal" in tex_paths:
        n_nrm = nt.nodes.new("ShaderNodeTexImage")
        n_nrm.image = _load_packed_image(tex_paths["normal"], "Non-Color")
        nt.links.new(mapping.outputs["Vector"], n_nrm.inputs["Vector"])
        nm_node = nt.nodes.new("ShaderNodeNormalMap")
        nm_node.inputs["Strength"].default_value = normal_strength
        nt.links.new(n_nrm.outputs["Color"], nm_node.inputs["Color"])
        nt.links.new(nm_node.outputs["Normal"], bsdf.inputs["Normal"])

    if "occ" in tex_paths:
        n_occ = nt.nodes.new("ShaderNodeTexImage")
        n_occ.image = _load_packed_image(tex_paths["occ"], "Non-Color")
        nt.links.new(mapping.outputs["Vector"], n_occ.inputs["Vector"])
        gltf_node = nt.nodes.new("ShaderNodeGroup")
        gltf_node.node_tree = _ensure_gltf_settings_group()
        nt.links.new(n_occ.outputs["Color"], gltf_node.inputs["Occlusion"])

    if "emissive" in tex_paths and emissive_strength > 0.0:
        n_em = nt.nodes.new("ShaderNodeTexImage")
        n_em.image = _load_packed_image(tex_paths["emissive"], "sRGB")
        nt.links.new(mapping.outputs["Vector"], n_em.inputs["Vector"])
        em_in = bsdf.inputs["Emission Color"] if "Emission Color" in bsdf.inputs else bsdf.inputs["Emission"]
        nt.links.new(n_em.outputs["Color"], em_in)
        set_inp(("Emission Strength",), emissive_strength)

    set_inp(("IOR",), ior)
    if clearcoat > 0.0:
        set_inp(("Coat Weight", "Clearcoat"), clearcoat)
        set_inp(("Coat Roughness", "Clearcoat Roughness"), clearcoat_roughness)
    if sheen > 0.0:
        set_inp(("Sheen Weight", "Sheen"), sheen)
        set_inp(("Sheen Roughness",), sheen_roughness)
    if transmission > 0.0:
        set_inp(("Transmission Weight", "Transmission"), transmission)
    return mat


def ensure_uvs_and_triangulate(obj):
    if obj.type != "MESH" or not obj.data:
        return
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    uv_layer = bm.loops.layers.uv.active
    if uv_layer is None:
        uv_layer = bm.loops.layers.uv.new("UVMap")
        for face in bm.faces:
            n = face.normal
            ax = max(abs(n.x), abs(n.y), abs(n.z))
            for loop in face.loops:
                co = loop.vert.co
                if abs(n.z) >= ax - 1e-4:
                    loop[uv_layer].uv = (co.x * 0.5 + 0.5, co.y * 0.5 + 0.5)
                elif abs(n.x) >= ax - 1e-4:
                    loop[uv_layer].uv = (co.z * 0.5 + 0.5, co.y * 0.5 + 0.5)
                else:
                    loop[uv_layer].uv = (co.x * 0.5 + 0.5, co.z * 0.5 + 0.5)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def prepare_and_export_glb(out_path: str):
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    for obj in list(bpy.data.objects):
        if obj.type == "MESH":
            ensure_uvs_and_triangulate(obj)
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        export_yup=True,
        export_apply=False,
        export_tangents=True,
        export_normals=True,
        export_texcoords=True,
        export_materials="EXPORT",
        export_image_format="AUTO",
        export_draco_mesh_compression_enable=False,
    )


def main():
    if "--" not in sys.argv:
        return
    args = sys.argv[sys.argv.index("--") + 1 :]
    if len(args) < 2:
        print("Usage: blender -b --python normalize_glb.py -- <input.glb> <output.glb> [--height H] [--yaw-deg D]")
        sys.exit(2)
    in_path, out_path = args[0], args[1]
    target_h = None
    yaw_deg = 0.0
    i = 2
    while i < len(args):
        if args[i] == "--height" and i + 1 < len(args):
            target_h = float(args[i + 1])
            i += 2
        elif args[i] == "--yaw-deg" and i + 1 < len(args):
            yaw_deg = float(args[i + 1])
            i += 2
        else:
            i += 1

    reset_scene()
    bpy.ops.import_scene.gltf(filepath=in_path)
    for obj in list(bpy.data.objects):
        if obj.type in {"CAMERA", "LIGHT"}:
            bpy.data.objects.remove(obj, do_unlink=True)

    mesh_objs = [o for o in bpy.data.objects if o.type == "MESH"]
    if not mesh_objs:
        raise RuntimeError("No meshes in imported file")

    bpy.ops.object.select_all(action="DESELECT")
    for o in mesh_objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = mesh_objs[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    if abs(yaw_deg) > 1e-3:
        rot = Matrix.Rotation(math.radians(yaw_deg), 4, "Z")
        for o in mesh_objs:
            o.data.transform(rot)

    min_v = Vector((1e9, 1e9, 1e9))
    max_v = Vector((-1e9, -1e9, -1e9))
    for o in mesh_objs:
        for corner in o.bound_box:
            w = o.matrix_world @ Vector(corner)
            min_v.x = min(min_v.x, w.x)
            min_v.y = min(min_v.y, w.y)
            min_v.z = min(min_v.z, w.z)
            max_v.x = max(max_v.x, w.x)
            max_v.y = max(max_v.y, w.y)
            max_v.z = max(max_v.z, w.z)

    cur_h = max(1e-4, max_v.z - min_v.z)
    scale = (target_h / cur_h) if target_h else 1.0
    cx = (min_v.x + max_v.x) * 0.5
    cy = (min_v.y + max_v.y) * 0.5
    base_z = min_v.z

    xform = Matrix.Diagonal((scale, scale, scale, 1.0)) @ Matrix.Translation((-cx, -cy, -base_z))
    for o in mesh_objs:
        o.data.transform(xform)

    prepare_and_export_glb(out_path)
    print(f"Normalized {in_path} -> {out_path} (scale={scale:.3f})")


if __name__ == "__main__":
    main()
