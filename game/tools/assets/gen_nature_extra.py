"""Generate rock_01.glb, rock_cluster.glb, iron_vein.glb, tree_stump.glb, hedge_row.glb -> game/assets/models/natur/."""

import math
import os
import random
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "tools", "templates"))

import bmesh
import bpy
import medieval_kit as kit


def make_tex_mat(name: str, tex_file: str, roughness: float = 0.80) -> bpy.types.Material:
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(ROOT_DIR, "assets", "textures", tex_file))
    tex.image.colorspace_settings.name = "sRGB"
    bsdf.inputs["Roughness"].default_value = roughness
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def apply_box_uvs(bm: bmesh.types.BMesh, scale: float = 0.65):
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            p = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv_layer].uv = (p.x * scale, p.y * scale)
            elif ax >= ay:
                loop[uv_layer].uv = (p.y * scale, p.z * scale)
            else:
                loop[uv_layer].uv = (p.x * scale, p.z * scale)


def _finalize_ground_zero(bm: bmesh.types.BMesh, name: str, mats: list, out_path: str, uv_scale: float = 0.55):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    apply_box_uvs(bm, scale=uv_scale)
    obj = kit.bmesh_to_object(bm, name, mats)
    min_z = min(v.co.z for v in obj.data.vertices)
    if abs(min_z) > 1e-4:
        for v in obj.data.vertices:
            v.co.z -= min_z
    kit.finalize_and_export(out_path, include_animations=False)


def build_rock_01(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    granite = make_tex_mat("mat_rock_granite", "rock_granite.png", roughness=0.84)
    mats = [granite, pal["stone_dark"], pal["roof_moss"]]
    bm = bmesh.new()
    kit.add_icosphere(bm, 0.62, 2, (0, 0, 0.36), (1.28, 1.02, 0.66), jitter=0.22, seed=11, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 0.38, 2, (-0.36, 0.24, 0.24), (1.12, 0.90, 0.68), jitter=0.18, seed=12, mat_idx=1, smooth=False)
    kit.add_icosphere(bm, 0.34, 2, (0.06, -0.02, 0.66), (1.15, 0.95, 0.30), jitter=0.14, seed=13, mat_idx=2, smooth=False)
    _finalize_ground_zero(bm, "Rock01", mats, out_path, uv_scale=0.65)


def build_rock_cluster(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    granite = make_tex_mat("mat_rock_granite_cl", "rock_granite.png", roughness=0.84)
    mats = [granite, pal["stone_dark"], pal["roof_moss"]]
    bm = bmesh.new()
    kit.add_icosphere(bm, 0.72, 2, (-0.38, 0.10, 0.52), (1.12, 0.98, 0.80), jitter=0.22, seed=21, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 0.54, 2, (0.52, -0.24, 0.42), (1.18, 0.94, 0.70), jitter=0.20, seed=22, mat_idx=1, smooth=False)
    kit.add_icosphere(bm, 0.40, 2, (0.10, 0.52, 0.32), (1.12, 1.08, 0.62), jitter=0.18, seed=23, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 0.38, 2, (-0.36, 0.10, 0.98), (1.08, 0.98, 0.28), jitter=0.15, seed=24, mat_idx=2, smooth=False)
    _finalize_ground_zero(bm, "RockCluster", mats, out_path, uv_scale=0.55)


def build_cliff_slab(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    granite = make_tex_mat("mat_cliff_granite", "rock_granite.png", roughness=0.86)
    moss = make_tex_mat("mat_cliff_moss", "foliage_leaf_deep.png", roughness=0.84)
    mats = [granite, pal["stone_dark"], moss]
    bm = bmesh.new()
    kit.add_icosphere(bm, 1.65, 2, (0.0, 0.0, 1.35), (1.42, 0.85, 1.05), jitter=0.24, seed=101, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 1.15, 2, (-1.25, 0.25, 0.95), (1.25, 0.95, 0.95), jitter=0.22, seed=102, mat_idx=1, smooth=False)
    kit.add_icosphere(bm, 1.10, 2, (1.25, -0.22, 0.88), (1.22, 0.90, 0.92), jitter=0.22, seed=103, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 1.05, 2, (0.05, 0.0, 2.75), (1.35, 0.80, 0.32), jitter=0.14, seed=104, mat_idx=2, smooth=True)
    _finalize_ground_zero(bm, "CliffSlab", mats, out_path, uv_scale=0.40)


def build_mossy_boulder_large(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    granite = make_tex_mat("mat_boulder_granite", "rock_granite.png", roughness=0.85)
    moss = make_tex_mat("mat_boulder_moss", "foliage_leaf_canopy.png", roughness=0.82)
    mats = [granite, pal["stone_dark"], moss]
    bm = bmesh.new()
    kit.add_icosphere(bm, 1.08, 2, (-0.15, 0.05, 0.72), (1.28, 1.08, 0.76), jitter=0.22, seed=201, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 0.68, 2, (0.78, -0.25, 0.44), (1.15, 0.95, 0.72), jitter=0.18, seed=202, mat_idx=1, smooth=False)
    kit.add_icosphere(bm, 0.88, 2, (-0.12, 0.06, 1.38), (1.15, 0.98, 0.28), jitter=0.14, seed=203, mat_idx=2, smooth=True)
    _finalize_ground_zero(bm, "MossyBoulderLarge", mats, out_path, uv_scale=0.50)


def build_river_pebbles_cluster(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    granite = make_tex_mat("mat_pebble_granite", "rock_granite.png", roughness=0.38)
    wet_stone = kit.make_pbr_material("mat_wet_pebble", "#575B58", roughness=0.32)
    mats = [granite, wet_stone, pal["roof_moss"]]
    bm = bmesh.new()
    rng = random.Random(305)
    for i in range(9):
        ang = i * (math.tau / 9.0) + rng.uniform(-0.2, 0.2)
        dist = 0.0 if i == 0 else rng.uniform(0.28, 0.68)
        rad = rng.uniform(0.14, 0.28)
        kit.add_icosphere(
            bm,
            rad,
            2,
            (math.cos(ang) * dist, math.sin(ang) * dist, rad * 0.45),
            (1.25, 0.95, 0.56),
            jitter=0.10,
            seed=300 + i,
            mat_idx=i % 2,
            smooth=True,
        )
    kit.add_icosphere(bm, 0.16, 1, (0.12, -0.10, 0.24), (1.0, 1.0, 0.4), jitter=0.1, seed=320, mat_idx=2, smooth=True)
    _finalize_ground_zero(bm, "RiverPebblesCluster", mats, out_path, uv_scale=0.90)


def build_iron_vein(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    granite = make_tex_mat("mat_vein_granite", "rock_granite.png", roughness=0.84)
    ore_mat = kit.make_pbr_material("mat_iron_ore", "#546273", roughness=0.32, metallic=0.86)
    mats = [pal["stone_dark"], granite, ore_mat]
    bm = bmesh.new()
    kit.add_icosphere(bm, 0.76, 2, (0, 0, 0.56), (1.20, 1.05, 0.86), jitter=0.22, seed=31, mat_idx=0, smooth=False)
    kit.add_icosphere(bm, 0.44, 2, (0.48, 0.28, 0.36), (1.10, 1.00, 0.72), jitter=0.18, seed=32, mat_idx=1, smooth=False)
    for ox, oy, oz, rz in ((-0.35, -0.45, 0.54, 0.4), (0.35, -0.35, 0.66, -0.5), (0.0, 0.45, 0.70, 0.8), (-0.45, 0.2, 0.42, 0.2)):
        kit.add_box(bm, (0.24, 0.22, 0.38), (ox, oy, oz), (0.35, rz, rz), mat_idx=2, bevel=0.03)
    _finalize_ground_zero(bm, "IronVein", mats, out_path, uv_scale=0.65)


def build_tree_stump(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    bark_mat = make_tex_mat("mat_stump_bark", "bark_oak.png", roughness=0.88)
    mats = [bark_mat, pal["wood_light"]]
    bm = bmesh.new()
    kit.add_cylinder(bm, 0.28, 0.34, 0.48, 16, (0, 0, 0.24), mat_idx=0, smooth=True)
    kit.add_cylinder(bm, 0.26, 0.26, 0.04, 16, (0, 0, 0.48), mat_idx=1)
    for i in range(4):
        ang = i * (math.pi * 0.5) + 0.3
        kit.add_box(bm, (0.32, 0.14, 0.18), (math.cos(ang) * 0.28, math.sin(ang) * 0.28, 0.09), (0, 0.25, ang), mat_idx=0, bevel=0.03)
    apply_box_uvs(bm, scale=0.8)
    kit.bmesh_to_object(bm, "TreeStump", mats)
    kit.finalize_and_export(out_path, include_animations=False)


def build_hedge_row(out_path: str):
    kit.reset_scene()
    pal = kit.create_palette()
    leaf_a = make_tex_mat("mat_hedge_leaf_a", "foliage_leaf_canopy.png", roughness=0.78)
    leaf_b = make_tex_mat("mat_hedge_leaf_b", "foliage_leaf_warm.png", roughness=0.76)
    mats = [leaf_a, leaf_b, pal["flower_white"], pal["flower_red"]]
    bm = bmesh.new()
    rng = random.Random(77)
    for i in range(7):
        x = -0.78 + i * 0.26
        kit.add_icosphere(bm, 0.30, 2, (x, rng.uniform(-0.06, 0.06), 0.34), (1.05, 0.98, 1.08), jitter=0.18, seed=70 + i, mat_idx=i % 2, smooth=True)
        for _ in range(2):
            fx = x + rng.uniform(-0.18, 0.18)
            fy = rng.choice([-0.22, 0.22])
            fz = rng.uniform(0.28, 0.56)
            kit.add_icosphere(bm, 0.040, 1, (fx, fy, fz), (1, 1, 1), mat_idx=2 if rng.random() > 0.35 else 3, smooth=True)
    apply_box_uvs(bm, scale=0.75)
    kit.bmesh_to_object(bm, "HedgeRow", mats)
    kit.finalize_and_export(out_path, include_animations=False)


if __name__ == "__main__":
    out_dir = os.path.join(ROOT_DIR, "assets", "models", "natur")
    os.makedirs(out_dir, exist_ok=True)
    build_rock_01(os.path.join(out_dir, "rock_01.glb"))
    build_rock_cluster(os.path.join(out_dir, "rock_cluster.glb"))
    build_cliff_slab(os.path.join(out_dir, "cliff_slab.glb"))
    build_mossy_boulder_large(os.path.join(out_dir, "mossy_boulder_large.glb"))
    build_river_pebbles_cluster(os.path.join(out_dir, "river_pebbles_cluster.glb"))
    build_iron_vein(os.path.join(out_dir, "iron_vein.glb"))
    build_tree_stump(os.path.join(out_dir, "tree_stump.glb"))
    build_hedge_row(os.path.join(out_dir, "hedge_row.glb"))
