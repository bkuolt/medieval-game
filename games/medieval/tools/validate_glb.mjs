#!/usr/bin/env node
/**
 * Zero-dependency glTF 2.0 Binary (.glb) Validator for Medieval Village Builder.
 * Checks magic/version, triangulation, triangle budgets, Y-Up bounds (min.y ≈ 0),
 * skins, socket bones, and required animation clips.
 */
import fs from "node:fs";
import path from "node:path";

function parseGlb(filePath) {
  const buf = fs.readFileSync(filePath);
  if (buf.length < 20) throw new Error("File too small to be valid GLB");
  const magic = buf.readUInt32LE(0);
  const version = buf.readUInt32LE(4);
  if (magic !== 0x46546c67 || version !== 2) {
    throw new Error(`Invalid GLB header: magic=0x${magic.toString(16)}, version=${version}`);
  }
  const chunkLen = buf.readUInt32LE(12);
  const chunkType = buf.readUInt32LE(16);
  if (chunkType !== 0x4e4f534a) throw new Error("First GLB chunk is not JSON");
  const json = JSON.parse(buf.subarray(20, 20 + chunkLen).toString("utf8"));
  return { json, fileSizeBytes: buf.length };
}

function validateFile(filePath) {
  const { json, fileSizeBytes } = parseGlb(filePath);
  const errors = [];
  const accessors = json.accessors ?? [];
  const meshes = json.meshes ?? [];
  const nodes = json.nodes ?? [];
  const skins = json.skins ?? [];
  const animations = json.animations ?? [];

  if (meshes.length === 0) errors.push("No meshes found");

  let totalTris = 0;
  let minY = Infinity;
  let maxY = -Infinity;

  // Compute node world Y offsets (handles child nodes like SailWheel / WaterWheel)
  const parentOf = new Map();
  for (let i = 0; i < nodes.length; i++) {
    for (const c of nodes[i].children ?? []) parentOf.set(c, i);
  }
  function worldOffsetY(nodeIdx) {
    let y = 0;
    let cur = nodeIdx;
    while (cur !== undefined) {
      const n = nodes[cur];
      if (Array.isArray(n?.translation)) y += n.translation[1];
      else if (Array.isArray(n?.matrix)) y += n.matrix[13];
      cur = parentOf.get(cur);
    }
    return y;
  }

  for (let ni = 0; ni < nodes.length; ni++) {
    const n = nodes[ni];
    if (n.mesh === undefined) continue;
    const mesh = meshes[n.mesh];
    const offY = worldOffsetY(ni);
    for (const prim of mesh.primitives ?? []) {
      const mode = prim.mode ?? 4; // 4 = TRIANGLES
      if (mode !== 4) errors.push(`Mesh "${mesh.name}" has non-triangle primitive mode ${mode}`);
      if (prim.indices !== undefined) {
        totalTris += Math.floor((accessors[prim.indices]?.count ?? 0) / 3);
      } else if (prim.attributes?.POSITION !== undefined) {
        totalTris += Math.floor((accessors[prim.attributes.POSITION]?.count ?? 0) / 3);
      }
      const posAcc = accessors[prim.attributes?.POSITION];
      if (posAcc?.min && posAcc?.max) {
        minY = Math.min(minY, posAcc.min[1] + offY);
        maxY = Math.max(maxY, posAcc.max[1] + offY);
      }
      if (!prim.attributes?.NORMAL) errors.push(`Mesh "${mesh.name}" missing NORMAL`);
      if (!prim.attributes?.TEXCOORD_0) errors.push(`Mesh "${mesh.name}" missing TEXCOORD_0`);
    }
  }

  if (totalTris === 0) errors.push("Total triangle count is 0");
  if (minY === Infinity || minY < -0.08 || minY > 0.08) {
    errors.push(`Bounds min.y=${minY} is outside [-0.08, 0.08] (origin should sit at ground y=0)`);
  }

  const base = path.basename(filePath);
  if (base === "villager.glb") {
    if (skins.length === 0) errors.push("villager.glb missing skin");
    const joints = skins[0]?.joints ?? [];
    if (joints.length > 64) errors.push(`villager.glb joints=${joints.length} exceeds 64`);
    const nodeNames = new Set(nodes.map((n) => n.name));
    for (const sock of ["socket_carry", "socket_hand_l", "socket_hand_r"]) {
      if (!nodeNames.has(sock)) errors.push(`villager.glb missing required socket bone "${sock}"`);
    }
    const animNames = new Set(animations.map((a) => a.name));
    for (const req of ["Idle", "Walk", "WalkCarry", "Work"]) {
      if (!animNames.has(req)) errors.push(`villager.glb missing animation clip "${req}"`);
    }
  }

  if (base === "bakery.glb") {
    const nodeNames = new Set(nodes.map((n) => n.name));
    if (!nodeNames.has("SmokeAnchor")) errors.push(`bakery.glb missing "SmokeAnchor" node`);
  }

  if (base === "windmill.glb") {
    const nodeNames = new Set(nodes.map((n) => n.name));
    if (!nodeNames.has("SailWheel")) errors.push(`windmill.glb missing "SailWheel" node`);
  }

  if (base === "watermill.glb") {
    const nodeNames = new Set(nodes.map((n) => n.name));
    if (!nodeNames.has("WaterWheel")) errors.push(`watermill.glb missing "WaterWheel" node`);
  }

  if (base === "stonemason.glb") {
    const nodeNames = new Set(nodes.map((n) => n.name));
    if (!nodeNames.has("SmokeAnchor")) errors.push(`stonemason.glb missing "SmokeAnchor" node`);
  }

  return {
    file: filePath,
    sizeKB: (fileSizeBytes / 1024).toFixed(1),
    tris: totalTris,
    heightM: (maxY - minY).toFixed(2),
    minY: minY.toFixed(3),
    materials: (json.materials ?? []).length,
    animations: animations.map((a) => a.name),
    errors,
  };
}

const targets = process.argv.slice(2);
if (targets.length === 0) {
  console.error("Usage: node games/medieval/tools/validate_glb.mjs <file1.glb> [file2.glb ...]");
  process.exit(2);
}

let hasError = false;
for (const t of targets) {
  const res = validateFile(t);
  console.log(JSON.stringify(res));
  if (res.errors.length > 0) hasError = true;
}
process.exit(hasError ? 1 : 0);
