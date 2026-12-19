"""Reusable Blender (bpy) kitbashing & material library for stylized medieval assets.

Implements the style bible and reusable building blocks defined in
`plan/asset_beschreibung.md` and `plan/05_asset_spezifikation_fuer_ki.md`.
"""

import math
import random
import bpy
import bmesh
from mathutils import Matrix, Vector, Euler


def reset_scene():
    """Clear the Blender scene and orphan data blocks."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for collection in list(bpy.data.collections):
        bpy.data.collections.remove(collection)
    for obj in list(bpy.data.objects):
        bpy.data.objects.remove(obj, do_unlink=True)
    for mesh in list(bpy.data.meshes):
        bpy.data.meshes.remove(mesh)
    for mat in list(bpy.data.materials):
        bpy.data.materials.remove(mat)


def srgb_to_linear(hex_str: str) -> tuple[float, float, float, float]:
    """Convert #RRGGBB sRGB hex string to Blender linear RGBA tuple."""
    h = hex_str.lstrip("#")
    r, g, b = (int(h[i : i + 2], 16) / 255.0 for i in (0, 2, 4))

    def to_lin(c: float) -> float:
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    return (to_lin(r), to_lin(g), to_lin(b), 1.0)


def _set_bsdf(bsdf, names: tuple[str, ...], val):
    for n in names:
        if n in bsdf.inputs:
            bsdf.inputs[n].default_value = val
            return


def make_pbr_material(
    name: str,
    hex_color: str,
    roughness: float = 0.78,
    metallic: float = 0.0,
    emissive_hex: str | None = None,
    emissive_strength: float = 0.0,
    noise_scale: float = 0.0,
    noise_darken: float = 0.12,
) -> bpy.types.Material:
    """Create a glTF-compatible PBR material with optional procedural surface variation."""
    if name in bpy.data.materials:
        return bpy.data.materials[name]

    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    out.location = (300, 0)
    bsdf.location = (0, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    base_col = srgb_to_linear(hex_color)
    _set_bsdf(bsdf, ("Metallic",), metallic)
    _set_bsdf(bsdf, ("Roughness",), roughness)

    if noise_scale > 0.0:
        tex_coord = nt.nodes.new("ShaderNodeTexCoord")
        noise = nt.nodes.new("ShaderNodeTexNoise")
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        tex_coord.location = (-600, 120)
        noise.location = (-400, 120)
        mix.location = (-200, 120)
        noise.inputs["Scale"].default_value = noise_scale
        noise.inputs["Detail"].default_value = 4.0
        dark_col = (
            max(0.0, base_col[0] * (1.0 - noise_darken)),
            max(0.0, base_col[1] * (1.0 - noise_darken)),
            max(0.0, base_col[2] * (1.0 - noise_darken)),
            1.0,
        )
        mix.inputs[6].default_value = dark_col
        mix.inputs[7].default_value = base_col
        nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])
        nt.links.new(noise.outputs["Fac"], mix.inputs[0])
        nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
    else:
        _set_bsdf(bsdf, ("Base Color",), base_col)

    if emissive_hex and emissive_strength > 0.0:
        _set_bsdf(bsdf, ("Emission Color", "Emission"), srgb_to_linear(emissive_hex))
        _set_bsdf(bsdf, ("Emission Strength",), emissive_strength)

    return mat


def create_palette() -> dict[str, bpy.types.Material]:
    """Create the shared medieval diorama PBR material palette."""
    return {
        "oak_dark": make_pbr_material("mat_oak_dark", "#5A3A22", roughness=0.78),
        "wood_warm": make_pbr_material("mat_wood_warm", "#92673D", roughness=0.74),
        "wood_light": make_pbr_material("mat_wood_light", "#B68B59", roughness=0.72),
        "plaster_cream": make_pbr_material("mat_plaster_cream", "#DFD3B8", roughness=0.90),
        "stone_cobble": make_pbr_material("mat_stone_cobble", "#827E76", roughness=0.85),
        "stone_dark": make_pbr_material("mat_stone_dark", "#625F59", roughness=0.88),
        "roof_tile_a": make_pbr_material("mat_roof_tile_a", "#BC5C35", roughness=0.68),
        "roof_tile_b": make_pbr_material("mat_roof_tile_b", "#CE6D40", roughness=0.68),
        "roof_tile_c": make_pbr_material("mat_roof_tile_c", "#9E482A", roughness=0.70),
        "roof_moss": make_pbr_material("mat_roof_moss", "#61763B", roughness=0.85),
        "brick_oven": make_pbr_material("mat_brick_oven", "#A64B32", roughness=0.80),
        "iron_dark": make_pbr_material("mat_iron_dark", "#2B2E33", roughness=0.42, metallic=0.88),
        "brass": make_pbr_material("mat_brass", "#C99A3B", roughness=0.35, metallic=0.90),
        "window_glow": make_pbr_material(
            "mat_window_glow", "#FFB85C", roughness=0.25, emissive_hex="#FFA03A", emissive_strength=2.2
        ),
        "oven_embers": make_pbr_material(
            "mat_oven_embers", "#FF6A1A", roughness=0.35, emissive_hex="#FF5500", emissive_strength=3.5
        ),
        "awning_cream": make_pbr_material("mat_awning_cream", "#EAE0C8", roughness=0.88),
        "awning_ochre": make_pbr_material("mat_awning_ochre", "#C9893F", roughness=0.88),
        "sack_linen": make_pbr_material("mat_sack_linen", "#D4C6A8", roughness=0.90),
        "bread_crust": make_pbr_material("mat_bread_crust", "#C47D36", roughness=0.64),
        "bread_flour": make_pbr_material("mat_bread_flour", "#E5D3B3", roughness=0.82),
        "flower_leaf": make_pbr_material("mat_flower_leaf", "#4B7C34", roughness=0.78),
        "flower_red": make_pbr_material("mat_flower_red", "#C93B3B", roughness=0.65),
        "flower_yellow": make_pbr_material("mat_flower_yellow", "#E6BD3B", roughness=0.65),
        "foliage_a": make_pbr_material("mat_foliage_a", "#4B7A33", roughness=0.76),
        "foliage_b": make_pbr_material("mat_foliage_b", "#5E8E3E", roughness=0.74),
        "foliage_c": make_pbr_material("mat_foliage_c", "#3E692A", roughness=0.78),
        "foliage_birch": make_pbr_material("mat_foliage_birch", "#7BA84B", roughness=0.74),
        "foliage_pine_a": make_pbr_material("mat_foliage_pine_a", "#2F542B", roughness=0.80),
        "foliage_pine_b": make_pbr_material("mat_foliage_pine_b", "#3B6634", roughness=0.78),
        "bark_brown": make_pbr_material("mat_bark_brown", "#5C4028", roughness=0.88),
        "bark_birch": make_pbr_material("mat_bark_birch", "#E0DDD3", roughness=0.82),
        "soil_dark": make_pbr_material("mat_soil_dark", "#4D3723", roughness=0.94),
        "wheat_gold": make_pbr_material("mat_wheat_gold", "#D9B654", roughness=0.82),
        "wheat_stalk": make_pbr_material("mat_wheat_stalk", "#C39E42", roughness=0.84),
        "pumpkin_orange": make_pbr_material("mat_pumpkin_orange", "#DC6D1C", roughness=0.52),
        "cabbage_outer": make_pbr_material("mat_cabbage_outer", "#4D8A38", roughness=0.68),
        "cabbage_inner": make_pbr_material("mat_cabbage_inner", "#76B056", roughness=0.62),
        "berry_red": make_pbr_material("mat_berry_red", "#C92434", roughness=0.28),
        "flower_blue": make_pbr_material("mat_flower_blue", "#446FC9", roughness=0.64),
        "flower_white": make_pbr_material("mat_flower_white", "#F4EFE2", roughness=0.66),
        "sunflower_petal": make_pbr_material("mat_sunflower_petal", "#F0BA24", roughness=0.60),
        "sunflower_center": make_pbr_material("mat_sunflower_center", "#4A2E1A", roughness=0.88),
        "reed_head": make_pbr_material("mat_reed_head", "#4E3422", roughness=0.88),
        "sail_linen": make_pbr_material("mat_sail_linen", "#E8DFC9", roughness=0.88),
        "stone_quarry": make_pbr_material("mat_stone_quarry", "#9C9A93", roughness=0.80),
        "apple_red": make_pbr_material("mat_apple_red", "#C92D25", roughness=0.28),
        "skin_warm": make_pbr_material("mat_skin_warm", "#E2AF88", roughness=0.68),
        "tunic_blue": make_pbr_material("mat_tunic_blue", "#3F6384", roughness=0.82),
        "tunic_green": make_pbr_material("mat_tunic_green", "#4A6E44", roughness=0.82),
        "apron_cream": make_pbr_material("mat_apron_cream", "#DDD2BA", roughness=0.86),
        "pants_brown": make_pbr_material("mat_pants_brown", "#5D4938", roughness=0.84),
        "boots_dark": make_pbr_material("mat_boots_dark", "#3C2A1D", roughness=0.68),
    }


def link_obj(obj: bpy.types.Object, col_name: str = "Asset"):
    """Ensure object is linked to the specified collection."""
    if col_name not in bpy.data.collections:
        col = bpy.data.collections.new(col_name)
        bpy.context.scene.collection.children.link(col)
    else:
        col = bpy.data.collections[col_name]
    if obj.name not in col.objects:
        col.objects.link(obj)
    return obj


def add_box(
    bm: bmesh.types.BMesh,
    size: tuple[float, float, float],
    center: tuple[float, float, float],
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
    mat_idx: int = 0,
    bevel: float = 0.0,
):
    """Append a centered, optionally beveled box into an existing BMesh."""
    temp = bmesh.new()
    bmesh.ops.create_cube(temp, size=1.0)
    sx, sy, sz = size
    for v in temp.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz
    if bevel > 0.0:
        bmesh.ops.bevel(
            temp,
            geom=list(temp.edges),
            offset=min(bevel, min(sx, sy, sz) * 0.25),
            segments=1,
            affect="EDGES",
            clamp_overlap=True,
        )
    rot_mat = Euler(rot_euler, "XYZ").to_matrix().to_4x4()
    xform = Matrix.Translation(Vector(center)) @ rot_mat
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    for f in temp.faces:
        f.material_index = mat_idx

    # Merge into target BMesh (key by BMVert object, never v.index which defaults to -1!)
    vert_map = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        try:
            nf = bm.faces.new([vert_map[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
        except ValueError:
            pass
    temp.free()


def add_cylinder(
    bm: bmesh.types.BMesh,
    radius_bottom: float,
    radius_top: float,
    depth: float,
    segments: int,
    center: tuple[float, float, float],
    rot_euler: tuple[float, float, float] = (0.0, 0.0, 0.0),
    mat_idx: int = 0,
    smooth: bool = True,
):
    """Append a tapered cylinder into an existing BMesh."""
    temp = bmesh.new()
    bmesh.ops.create_cone(
        temp,
        cap_ends=True,
        cap_tris=False,
        segments=segments,
        radius1=radius_bottom,
        radius2=radius_top,
        depth=depth,
    )
    rot_mat = Euler(rot_euler, "XYZ").to_matrix().to_4x4()
    xform = Matrix.Translation(Vector(center)) @ rot_mat
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    for f in temp.faces:
        f.material_index = mat_idx
        f.smooth = smooth

    vert_map = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        try:
            nf = bm.faces.new([vert_map[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
        except ValueError:
            pass
    temp.free()


def add_icosphere(
    bm: bmesh.types.BMesh,
    radius: float,
    subdivisions: int,
    center: tuple[float, float, float],
    scale: tuple[float, float, float] = (1.0, 1.0, 1.0),
    jitter: float = 0.0,
    seed: int = 1,
    mat_idx: int = 0,
    smooth: bool = False,
):
    """Append an optionally organically-jittered icosphere into a BMesh."""
    temp = bmesh.new()
    bmesh.ops.create_icosphere(temp, subdivisions=subdivisions, radius=radius)
    rng = random.Random(seed)
    for v in temp.verts:
        if jitter > 0.0:
            v.co *= 1.0 + rng.uniform(-jitter, jitter)
        v.co.x *= scale[0]
        v.co.y *= scale[1]
        v.co.z *= scale[2]
        v.co += Vector(center)
    for f in temp.faces:
        f.material_index = mat_idx
        f.smooth = smooth

    vert_map = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        try:
            nf = bm.faces.new([vert_map[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
        except ValueError:
            pass
    temp.free()


def add_branch_segment(
    bm: bmesh.types.BMesh,
    p0: Vector,
    p1: Vector,
    r0: float,
    r1: float,
    segs: int = 12,
    mat_idx: int = 0,
    smooth: bool = True,
):
    """Append a tapered branch/limb segment between two 3D points."""
    vec = p1 - p0
    length = vec.length
    if length < 1e-4:
        return
    mid = (p0 + p1) * 0.5
    quat = Vector((0, 0, 1)).rotation_difference(vec.normalized())
    temp = bmesh.new()
    bmesh.ops.create_cone(
        temp,
        cap_ends=True,
        cap_tris=False,
        segments=segs,
        radius1=r0,
        radius2=r1,
        depth=length,
    )
    bmesh.ops.transform(temp, matrix=Matrix.Translation(mid) @ quat.to_matrix().to_4x4(), verts=temp.verts)
    for f in temp.faces:
        f.material_index = mat_idx
        f.smooth = smooth
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        try:
            nf = bm.faces.new([vmap[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = f.smooth
        except ValueError:
            pass
    temp.free()


def add_wooden_fence_run(
    bm: bmesh.types.BMesh,
    p0: tuple[float, float, float],
    p1: tuple[float, float, float],
    mat_post: int,
    mat_rail: int,
    height: float = 0.72,
    post_spacing: float = 1.15,
):
    """Build a detailed post-and-rail wooden fence segment between p0 and p1."""
    v0, v1 = Vector(p0), Vector(p1)
    delta = v1 - v0
    length = delta.length
    if length < 0.2:
        return
    ang = math.atan2(delta.y, delta.x)
    count = max(2, int(round(length / post_spacing)) + 1)
    for i in range(count):
        t = i / (count - 1)
        px, py, pz = v0.lerp(v1, t)
        add_box(bm, (0.11, 0.11, height), (px, py, pz + height * 0.5), (0, 0, ang), mat_idx=mat_post, bevel=0.012)
    mid = (v0 + v1) * 0.5
    for rz in (height * 0.36, height * 0.76):
        add_box(bm, (length, 0.05, 0.09), (mid.x, mid.y, mid.z + rz), (0, 0, ang), mat_idx=mat_rail, bevel=0.008)


def bmesh_to_object(
    bm: bmesh.types.BMesh,
    name: str,
    materials: list[bpy.types.Material],
    col_name: str = "Asset",
) -> bpy.types.Object:
    """Convert BMesh into a Mesh Object with assigned material slots and auto UVs."""
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    for m in materials:
        mesh.materials.append(m)

    obj = bpy.data.objects.new(name, mesh)
    link_obj(obj, col_name)

    # Generate simple box-projected UVs so glTF exporter always outputs TEXCOORD_0
    if obj.data.polygons:
        uv_layer = obj.data.uv_layers.new(name="UVMap")
        for poly in obj.data.polygons:
            n = poly.normal
            ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
            for li in poly.loop_indices:
                v = obj.data.vertices[obj.data.loops[li].vertex_index].co
                if az >= ax and az >= ay:
                    uv_layer.data[li].uv = (v.x * 0.5, v.y * 0.5)
                elif ax >= ay:
                    uv_layer.data[li].uv = (v.y * 0.5, v.z * 0.5)
                else:
                    uv_layer.data[li].uv = (v.x * 0.5, v.z * 0.5)

    return obj


def add_stone_plinth(
    bm: bmesh.types.BMesh,
    w: float,
    d: float,
    h: float = 0.45,
    mat_cobble: int = 0,
    mat_dark: int = 1,
    seed: int = 7,
):
    """Build a beveled core plinth surrounded by protruding fieldstones."""
    rng = random.Random(seed)
    add_box(bm, (w - 0.10, d - 0.10, h), (0.0, 0.0, h * 0.5), mat_idx=mat_dark, bevel=0.03)
    # Stone rings along all 4 sides
    step = 0.42
    for row in (0, 1):
        z_c = 0.13 + row * 0.21
        row_h = 0.20
        # Front/back (-Y, +Y)
        nx = max(3, int(w / step))
        for i in range(nx):
            x = -w * 0.5 + (i + 0.5) * (w / nx) + rng.uniform(-0.03, 0.03)
            for side in (-1.0, 1.0):
                sw = (w / nx) * rng.uniform(0.86, 0.98)
                sd = rng.uniform(0.18, 0.26)
                y = side * (d * 0.5 - 0.03)
                m = mat_cobble if rng.random() > 0.25 else mat_dark
                add_box(bm, (sw, sd, row_h), (x, y, z_c), (0, 0, rng.uniform(-0.05, 0.05)), mat_idx=m, bevel=0.035)
        # Left/right (-X, +X)
        ny = max(3, int(d / step))
        for j in range(ny):
            y = -d * 0.5 + (j + 0.5) * (d / ny) + rng.uniform(-0.03, 0.03)
            for side in (-1.0, 1.0):
                sd = (d / ny) * rng.uniform(0.86, 0.98)
                sw = rng.uniform(0.18, 0.26)
                x = side * (w * 0.5 - 0.03)
                m = mat_cobble if rng.random() > 0.25 else mat_dark
                add_box(bm, (sw, sd, row_h), (x, y, z_c), (0, 0, rng.uniform(-0.05, 0.05)), mat_idx=m, bevel=0.035)


def add_fachwerk_box(
    bm: bmesh.types.BMesh,
    w: float,
    d: float,
    h: float,
    base_z: float = 0.45,
    bays_x: int = 3,
    bays_y: int = 2,
    mat_plaster: int = 0,
    mat_oak: int = 1,
):
    """Build plaster core with proud dark oak timber posts, plates, and diagonal braces."""
    add_box(bm, (w - 0.08, d - 0.08, h), (0.0, 0.0, base_z + h * 0.5), mat_idx=mat_plaster)
    beam = 0.16
    # Horizontal sill & top plates
    for z_pos in (base_z + beam * 0.5, base_z + h - beam * 0.5, base_z + h * 0.55):
        add_box(bm, (w + 0.04, beam, beam), (0.0, -d * 0.5, z_pos), mat_idx=mat_oak, bevel=0.015)
        add_box(bm, (w + 0.04, beam, beam), (0.0, d * 0.5, z_pos), mat_idx=mat_oak, bevel=0.015)
        add_box(bm, (beam, d + 0.04, beam), (-w * 0.5, 0.0, z_pos), mat_idx=mat_oak, bevel=0.015)
        add_box(bm, (beam, d + 0.04, beam), (w * 0.5, 0.0, z_pos), mat_idx=mat_oak, bevel=0.015)

    # Vertical posts along X
    for i in range(bays_x + 1):
        x = -w * 0.5 + i * (w / bays_x)
        for y in (-d * 0.5, d * 0.5):
            add_box(bm, (beam, beam, h), (x, y, base_z + h * 0.5), mat_idx=mat_oak, bevel=0.015)
    # Vertical posts along Y
    for j in range(1, bays_y):
        y = -d * 0.5 + j * (d / bays_y)
        for x in (-w * 0.5, w * 0.5):
            add_box(bm, (beam, beam, h), (x, y, base_z + h * 0.5), mat_idx=mat_oak, bevel=0.015)

    # Corner diagonal braces on front & back
    brace_len = math.hypot(w / bays_x * 0.7, h * 0.42)
    angle = math.atan2(h * 0.42, w / bays_x * 0.7)
    for y in (-d * 0.5, d * 0.5):
        for sx, s_ang in ((-1.0, 1.0), (1.0, -1.0)):
            bx = sx * (w * 0.5 - (w / bays_x) * 0.45)
            bz = base_z + h * 0.76
            add_box(bm, (brace_len, beam * 0.85, 0.11), (bx, y, bz), (0.0, s_ang * angle, 0.0), mat_idx=mat_oak, bevel=0.01)


def add_gable_roof_tiled(
    bm: bmesh.types.BMesh,
    w: float,
    d: float,
    ridge_h: float,
    base_z: float,
    overhang_x: float = 0.42,
    overhang_y: float = 0.45,
    tile_rows: int = 7,
    mat_plaster: int = 0,
    mat_oak: int = 1,
    mat_tiles: tuple[int, ...] = (2, 3, 4),
    mat_moss: int = 5,
    seed: int = 12,
):
    """Build gable walls, timber vergeboards, and staggered clay shingle rows."""
    rng = random.Random(seed)
    half_d = d * 0.5
    slope_len = math.hypot(half_d + overhang_y, ridge_h * ((half_d + overhang_y) / half_d))
    pitch = math.atan2(ridge_h, half_d)
    roof_w = w + overhang_x * 2.0

    # Gable triangles at -X and +X (ridge runs along X)
    for side in (-1.0, 1.0):
        gx = side * (w * 0.5 - 0.05)
        v1 = bm.verts.new((gx, -half_d + 0.04, base_z))
        v2 = bm.verts.new((gx, half_d - 0.04, base_z))
        v3 = bm.verts.new((gx, 0.0, base_z + ridge_h))
        verts = [v1, v2, v3] if side > 0 else [v3, v2, v1]
        f = bm.faces.new(verts)
        f.material_index = mat_plaster
        # Gable verge beams + center king post (-sy * pitch slopes down away from ridge!)
        for sy in (-1.0, 1.0):
            mid_s = slope_len * 0.5
            cy = sy * (mid_s * math.cos(pitch))
            cz = base_z + ridge_h - mid_s * math.sin(pitch)
            add_box(bm, (0.16, slope_len, 0.16), (side * (w * 0.5 + overhang_x * 0.55), cy, cz), (-sy * pitch, 0, 0), mat_idx=mat_oak, bevel=0.015)
        add_box(bm, (0.14, 0.14, ridge_h * 0.92), (side * w * 0.5, 0.0, base_z + ridge_h * 0.46), mat_idx=mat_oak, bevel=0.01)

    # Roof sheathing boards underneath tiles
    for sy in (-1.0, 1.0):
        mid_s = slope_len * 0.5
        cy = sy * (mid_s * math.cos(pitch))
        cz = base_z + ridge_h - mid_s * math.sin(pitch) - 0.04
        add_box(bm, (roof_w - 0.04, slope_len, 0.10), (0.0, cy, cz), (-sy * pitch, 0.0, 0.0), mat_idx=mat_oak)

    # Staggered beveled clay roof tiles on both slopes (High Poly)
    tile_w = 0.28
    cols = max(10, int(roof_w / tile_w))
    actual_tw = roof_w / cols
    row_step = slope_len / tile_rows
    for sy in (-1.0, 1.0):
        for r in range(tile_rows):
            dist_from_ridge = (r + 0.5) * row_step
            cy = sy * (dist_from_ridge * math.cos(pitch))
            cz = base_z + ridge_h - dist_from_ridge * math.sin(pitch) + 0.035
            x_offset = (actual_tw * 0.5) if (r % 2 == 1) else 0.0
            for c in range(cols):
                cx = -roof_w * 0.5 + (c + 0.5) * actual_tw + x_offset * 0.35
                if cx > roof_w * 0.5 + 0.05 or cx < -roof_w * 0.5 - 0.05:
                    continue
                m = mat_moss if rng.random() < 0.07 else rng.choice(mat_tiles)
                tilt = -sy * (pitch - 0.04) + rng.uniform(-0.02, 0.02)
                add_box(
                    bm,
                    (actual_tw * 0.94, row_step * 1.18, 0.048),
                    (cx, cy, cz),
                    (tilt, rng.uniform(-0.02, 0.02), 0.0),
                    mat_idx=m,
                    bevel=0.009,
                )

    # Ridge cap stones/tiles along top (smooth 12-seg cylinders)
    ridge_cols = max(8, int(roof_w / 0.34))
    for c in range(ridge_cols):
        cx = -roof_w * 0.5 + (c + 0.5) * (roof_w / ridge_cols)
        add_cylinder(
            bm,
            0.12,
            0.12,
            (roof_w / ridge_cols) * 0.95,
            12,
            (cx, 0.0, base_z + ridge_h + 0.06),
            (0.0, math.pi * 0.5, 0.0),
            mat_idx=mat_tiles[2],
            smooth=True,
        )


def add_stone_chimney(
    bm: bmesh.types.BMesh,
    pos: tuple[float, float, float],
    height: float,
    mat_cobble: int,
    mat_dark: int,
) -> tuple[float, float, float]:
    """Add a masonry chimney with stepped crown and return top SmokeAnchor position."""
    x, y, z = pos
    add_box(bm, (0.68, 0.68, height), (x, y, z + height * 0.5), mat_idx=mat_cobble, bevel=0.03)
    # Crown ring
    add_box(bm, (0.84, 0.84, 0.16), (x, y, z + height - 0.06), mat_idx=mat_dark, bevel=0.02)
    add_box(bm, (0.44, 0.44, 0.12), (x, y, z + height + 0.05), mat_idx=mat_dark, bevel=0.01)
    return (x, y, z + height + 0.14)


def add_arched_door(
    bm: bmesh.types.BMesh,
    pos: tuple[float, float, float],
    rot_z: float,
    mat_oak: int,
    mat_wood: int,
    mat_iron: int,
    mat_brass: int,
):
    """Build recessed plank door with timber frame, iron strap hinges, and brass ring."""
    temp = bmesh.new()
    # Frame
    add_box(temp, (1.16, 0.16, 1.85), (0.0, 0.0, 0.92), mat_idx=mat_oak, bevel=0.02)
    # Planks
    for i in range(4):
        px = -0.33 + i * 0.22
        add_box(temp, (0.20, 0.08, 1.68), (px, -0.05, 0.86), mat_idx=mat_wood, bevel=0.008)
    # Iron hinge straps
    for hz in (0.45, 1.35):
        add_box(temp, (0.72, 0.04, 0.07), (-0.08, -0.09, hz), mat_idx=mat_iron, bevel=0.005)
    # Brass handle ring
    add_cylinder(temp, 0.06, 0.06, 0.04, 10, (0.30, -0.10, 0.90), (math.pi * 0.5, 0, 0), mat_idx=mat_brass)

    xform = Matrix.Translation(Vector(pos)) @ Euler((0, 0, rot_z), "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def add_glowing_window(
    bm: bmesh.types.BMesh,
    pos: tuple[float, float, float],
    rot_z: float,
    w: float,
    h: float,
    mat_oak: int,
    mat_glow: int,
    mat_wood: int,
    mat_leaf: int,
    mat_flower: int,
    flower_box: bool = True,
):
    """Build paned glowing cottage window with optional sill flower box."""
    temp = bmesh.new()
    add_box(temp, (w + 0.14, 0.12, h + 0.14), (0, 0, 0), mat_idx=mat_oak, bevel=0.015)
    add_box(temp, (w - 0.06, 0.06, h - 0.06), (0, -0.04, 0), mat_idx=mat_glow)
    # Crossbars
    add_box(temp, (0.06, 0.09, h), (0, -0.06, 0), mat_idx=mat_oak)
    add_box(temp, (w, 0.09, 0.06), (0, -0.06, 0), mat_idx=mat_oak)

    if flower_box:
        add_box(temp, (w + 0.16, 0.24, 0.18), (0, -0.14, -h * 0.5 - 0.10), mat_idx=mat_wood, bevel=0.01)
        for i in range(4):
            fx = -w * 0.35 + i * (w * 0.23)
            add_icosphere(temp, 0.09, 1, (fx, -0.16, -h * 0.5 + 0.03), (1.1, 1.0, 0.8), 0.15, i + 3, mat_leaf)
            add_icosphere(temp, 0.045, 1, (fx, -0.19, -h * 0.5 + 0.08), (1, 1, 1), 0.1, i + 9, mat_flower)

    xform = Matrix.Translation(Vector(pos)) @ Euler((0, 0, rot_z), "XYZ").to_matrix().to_4x4()
    bmesh.ops.transform(temp, matrix=xform, verts=temp.verts)
    vmap = {v: bm.verts.new(v.co) for v in temp.verts}
    for f in temp.faces:
        nf = bm.faces.new([vmap[v] for v in f.verts])
        nf.material_index = f.material_index
        nf.smooth = f.smooth
    temp.free()


def add_barrel(bm: bmesh.types.BMesh, pos: tuple[float, float, float], mat_wood: int, mat_iron: int, scale: float = 1.0):
    """Add a High-Poly coopered wooden barrel with 24 segments and beveled iron hoops."""
    x, y, z = pos
    h = 0.72 * scale
    r = 0.27 * scale
    add_cylinder(bm, r * 0.85, r, h * 0.5, 24, (x, y, z + h * 0.25), mat_idx=mat_wood)
    add_cylinder(bm, r, r * 0.85, h * 0.5, 24, (x, y, z + h * 0.75), mat_idx=mat_wood)
    for hz in (0.16, 0.56):
        add_cylinder(bm, r * 1.02, r * 1.02, 0.045 * scale, 24, (x, y, z + hz * scale), mat_idx=mat_iron)


def add_flour_sack(bm: bmesh.types.BMesh, pos: tuple[float, float, float], rot_z: float, mat_sack: int, mat_tie: int):
    """Add a High-Poly plump tied flour/grain sack."""
    x, y, z = pos
    add_icosphere(bm, 0.26, 3, (x, y, z + 0.24), (0.95, 0.85, 1.15), jitter=0.05, seed=int(abs(x * 10 + y * 7)) + 1, mat_idx=mat_sack, smooth=True)
    add_cylinder(bm, 0.09, 0.15, 0.11, 16, (x, y, z + 0.52), (0, 0, rot_z), mat_idx=mat_sack, smooth=True)
    add_cylinder(bm, 0.095, 0.095, 0.032, 16, (x, y, z + 0.48), mat_idx=mat_tie)


def finalize_and_export(filepath: str, include_animations: bool = True):
    """Apply transforms, triangulate all meshes, and export valid glTF 2.0 Binary (.glb)."""
    bpy.ops.object.select_all(action="DESELECT")
    for obj in bpy.context.scene.objects:
        if obj.type == "MESH":
            obj.select_set(True)
            bpy.context.view_layer.objects.active = obj
            bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
            mod = obj.modifiers.new(name="Triangulate", type="TRIANGULATE")
            bpy.ops.object.modifier_apply(modifier=mod.name)
            obj.select_set(False)

    bpy.ops.export_scene.gltf(
        filepath=filepath,
        export_format="GLB",
        export_yup=True,
        export_apply=True,
        export_tangents=True,
        export_materials="EXPORT",
        export_animations=include_animations,
        export_skins=include_animations,
    )
