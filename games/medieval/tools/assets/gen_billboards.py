"""Generate textured 3-plane crossed billboard GLBs for grass & wildflowers."""

import math
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_DIR = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
sys.path.insert(0, os.path.join(GAME_DIR, "tools", "templates"))

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector
import medieval_kit as kit


def make_alpha_billboard_material(name: str, tex_path: str) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    mat.blend_method = "CLIP"
    if hasattr(mat, "alpha_threshold"):
        mat.alpha_threshold = 0.45
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(tex_path)
    tex.image.colorspace_settings.name = "sRGB"

    bsdf.inputs["Roughness"].default_value = 0.80
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tex.outputs["Alpha"], bsdf.inputs["Alpha"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def build_crossed_billboard(name: str, tex_name: str, out_filename: str, w: float, h: float):
    kit.reset_scene()
    tex_path = os.path.join(GAME_DIR, "assets", "textures", tex_name)
    mat = make_alpha_billboard_material(f"mat_{name}", tex_path)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # 3 crossed planes at 0, 60, 120 deg, each subdivided vertically (3 strips) for gentle curvature
    for k in range(3):
        ang = k * (math.pi / 3.0)
        rot = Euler((0.0, 0.0, ang), "XYZ").to_matrix()
        rows = 3
        cols = 2
        grid = []
        for r in range(rows + 1):
            v_coord = r / rows  # 0 bottom .. 1 top
            row_verts = []
            for c in range(cols + 1):
                u_coord = c / cols  # 0 left .. 1 right
                lx = (u_coord - 0.5) * w
                # Subtle organic outward bend near top
                ly = 0.06 * (v_coord ** 2) * (1 if k % 2 == 0 else -1)
                lz = v_coord * h
                p = rot @ Vector((lx, ly, lz))
                row_verts.append((bm.verts.new(p), (u_coord, v_coord)))
            grid.append(row_verts)

        for r in range(rows):
            for c in range(cols):
                v00, uv00 = grid[r][c]
                v10, uv10 = grid[r][c + 1]
                v11, uv11 = grid[r + 1][c + 1]
                v01, uv01 = grid[r + 1][c]
                # Double-sided quads (front + back) so WebGPU backface culling never hides blades
                f1 = bm.faces.new((v00, v10, v11, v01))
                for loop, uv in zip(f1.loops, (uv00, uv10, uv11, uv01)):
                    loop[uv_layer].uv = uv
                # Back side with slightly duplicated offset verts not needed if doubleSided material,
                # OR set material doubleSided in glTF via backface culling off:
        mat.use_backface_culling = False

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(mat)

    # Point all vertex normals straight up (+Z in Blender -> +Y in glTF) so crossed cards
    # receive uniform sunlit shading with zero dark seams between planes.
    up_normals = [(0.0, 0.0, 1.0)] * len(mesh.vertices)
    if hasattr(mesh, "normals_split_custom_set_from_vertices"):
        mesh.normals_split_custom_set_from_vertices(up_normals)

    obj = bpy.data.objects.new(name, mesh)
    kit.link_obj(obj)

    out_path = os.path.join(GAME_DIR, "assets", "models", "natur", out_filename)
    kit.finalize_and_export(out_path, include_animations=False)
    print(f"Exported {out_path} ({len(mesh.polygons)} tris)")


if __name__ == "__main__":
    build_crossed_billboard("GrassBillboardClump", "billboard_grass_tuft.png", "grass_billboard_clump.glb", w=0.52, h=0.32)
    build_crossed_billboard("FlowerBillboardClump", "billboard_wildflower.png", "flower_billboard_clump.glb", w=0.58, h=0.38)
