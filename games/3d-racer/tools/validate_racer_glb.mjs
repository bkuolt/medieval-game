#!/usr/bin/env node
/**
 * Zero-dependency glTF 2.0 Binary (.glb) Validator for 3D Arcade Racer.
 * Validates GLB header, triangulation, NORMAL + TEXCOORD_0 attributes,
 * Y-up ground bounds (min.y ≈ 0), coupe.glb sockets/wheels, and foliage wind material names.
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
  const warnings = [];
  const accessors = json.accessors ?? [];
  const meshes = json.meshes ?? [];
  const nodes = json.nodes ?? [];
  const materials = json.materials ?? [];

  if (meshes.length === 0) errors.push("No meshes found");

  let totalTris = 0;
  let minY = Infinity;
  let maxY = -Infinity;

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
      const mode = prim.mode ?? 4;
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
  const nodeMap = new Map(nodes.map((n, idx) => [n.name, { node: n, idx }]));

  if (base === "coupe.glb" || base === "apex_s.glb" || base === "phantom_r.glb") {
    const requiredNodes = [
      "Car_Root",
      "Chassis_Sprung",
      "Body_Mesh",
      "Headlight_LED",
      "Taillight_Cyan_LED",
      "Brakelight_Red_LED",
      "Wheel_Hub_FL",
      "Wheel_Hub_FR",
      "Wheel_Hub_RL",
      "Wheel_Hub_RR",
      "Caliper_FL",
      "Caliper_FR",
      "Caliper_RL",
      "Caliper_RR",
      "Wheel_FL",
      "Wheel_FR",
      "Wheel_RL",
      "Wheel_RR",
      "Socket_Exhaust_L",
      "Socket_Exhaust_R",
      "Socket_Smoke_RL",
      "Socket_Smoke_RR",
    ];
    for (const req of requiredNodes) {
      if (!nodeMap.has(req)) errors.push(`${base} missing required node "${req}"`);
    }
    for (const wName of ["Wheel_FL", "Wheel_FR", "Wheel_RL", "Wheel_RR"]) {
      const entry = nodeMap.get(wName);
      if (entry) {
        const wy = worldOffsetY(entry.idx);
        if (wy < 0.25 || wy > 0.45) {
          errors.push(`${base} "${wName}" world Y pivot=${wy.toFixed(3)} expected near wheelRadius ~0.34 m`);
        }
        const t = entry.node.translation;
        if (Array.isArray(t) && Math.hypot(t[0], t[1], t[2]) > 0.01) {
          errors.push(`${base} "${wName}" local offset relative to Wheel_Hub must be (0,0,0), got ${JSON.stringify(t)}`);
        }
      }
    }
    if (totalTris > 110000) {
      warnings.push(`${base} has ${totalTris} tris (> 110000 budget)`);
    }
  }

  if (
    base.startsWith("palm_") ||
    base.startsWith("pine_") ||
    base.startsWith("shrub_") ||
    base.startsWith("city_tree") ||
    base.includes("grass") ||
    base.includes("fern") ||
    base.includes("hibiscus") ||
    base.includes("wildflower") ||
    base.includes("agave") ||
    base.includes("desert_shrub")
  ) {
    const hasFoliageMat = materials.some((m) => {
      const name = (m.name ?? "").toLowerCase();
      return (
        m.alphaMode === "MASK" ||
        ((!name.includes("bark") && !name.includes("trunk")) &&
          (name.includes("leaf") ||
            name.includes("foliage") ||
            name.includes("pine") ||
            name.includes("bush") ||
            name.includes("grass") ||
            name.includes("fern") ||
            name.includes("flower")))
      );
    });
    if (!hasFoliageMat) {
      errors.push(`${base} needs a foliage material ('leaf'/'foliage'/'pine'/'bush'/'grass'/'fern'/'flower' or alphaMode MASK)`);
    }
  }

  return {
    file: filePath,
    sizeKB: (fileSizeBytes / 1024).toFixed(1),
    tris: totalTris,
    heightM: (maxY - minY).toFixed(2),
    minY: minY.toFixed(3),
    materials: materials.length,
    errors,
    warnings,
  };
}

const targets = process.argv.slice(2);
if (targets.length === 0) {
  console.error("Usage: node games/3d-racer/tools/validate_racer_glb.mjs <file1.glb> [...]");
  process.exit(2);
}

let hasError = false;
for (const t of targets) {
  const res = validateFile(t);
  console.log(JSON.stringify(res));
  if (res.errors.length > 0) hasError = true;
}
process.exit(hasError ? 1 : 0);
