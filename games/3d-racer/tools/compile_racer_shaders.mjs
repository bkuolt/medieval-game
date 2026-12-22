#!/usr/bin/env node
/**
 * Compiles all WGSL shaders under games/3d-racer/src/render/shaders/*.wgsl
 * into Vulkan 1.3 SPIR-V binaries under spirv/*.spv using naga-wasm + spirv-val.
 */
import { execFileSync } from "node:child_process";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const racerRoot = path.resolve(__dirname, "..");
const repoRoot = path.resolve(racerRoot, "../..");

async function loadNaga() {
    const candidates = [
        process.env.NAGA_WASM_PATH,
        path.join(repoRoot, "engine/node_modules/naga-wasm/dist/node.js"),
        "naga-wasm",
    ].filter(Boolean);
    for (const candidate of candidates) {
        try {
            const spec = candidate.startsWith("/") ? pathToFileURL(candidate).href : candidate;
            return await import(spec);
        } catch {
            // Try next
        }
    }
    throw new Error("Could not load 'naga-wasm'.");
}

function sanitizeSpirvExplicitLayouts(words) {
    const OP_DECORATE = 71;
    const OP_TYPE_ARRAY = 28;
    const OP_TYPE_RUNTIME_ARRAY = 29;
    const OP_TYPE_STRUCT = 30;
    const OP_TYPE_POINTER = 32;
    const DEC_BLOCK = 2;
    const DEC_BUFFER_BLOCK = 3;
    const DEC_ARRAY_STRIDE = 6;

    const blockStructs = new Set();
    const structMembers = new Map();
    const arrayElemTypes = new Map();
    const explicitPtrTargets = new Set();

    for (let i = 5; i < words.length; ) {
        const w0 = words[i];
        const count = w0 >>> 16;
        const op = w0 & 0xffff;
        if (count === 0) break;
        if (op === OP_DECORATE && count >= 3) {
            if (words[i + 2] === DEC_BLOCK || words[i + 2] === DEC_BUFFER_BLOCK) blockStructs.add(words[i + 1]);
        } else if (op === OP_TYPE_STRUCT && count >= 2) {
            const members = [];
            for (let m = 2; m < count; m++) members.push(words[i + m]);
            structMembers.set(words[i + 1], members);
        } else if ((op === OP_TYPE_ARRAY && count >= 4) || (op === OP_TYPE_RUNTIME_ARRAY && count >= 3)) {
            arrayElemTypes.set(words[i + 1], words[i + 2]);
        } else if (op === OP_TYPE_POINTER && count >= 4) {
            const sc = words[i + 2];
            if (sc === 2 || sc === 9 || sc === 12 || sc === 5349) explicitPtrTargets.add(words[i + 3]);
        }
        i += count;
    }

    const requiresExplicit = new Set([...blockStructs, ...explicitPtrTargets]);
    const queue = [...requiresExplicit];
    while (queue.length > 0) {
        const curr = queue.pop();
        for (const m of structMembers.get(curr) ?? []) {
            if (!requiresExplicit.has(m)) {
                requiresExplicit.add(m);
                queue.push(m);
            }
        }
        const elem = arrayElemTypes.get(curr);
        if (elem !== undefined && !requiresExplicit.has(elem)) {
            requiresExplicit.add(elem);
            queue.push(elem);
        }
    }

    const out = [words[0], words[1], words[2], words[3], words[4]];
    for (let i = 5; i < words.length; ) {
        const w0 = words[i];
        const count = w0 >>> 16;
        const op = w0 & 0xffff;
        if (count === 0) break;
        const skip = op === OP_DECORATE && count >= 3 && words[i + 2] === DEC_ARRAY_STRIDE && !requiresExplicit.has(words[i + 1]);
        if (!skip) {
            for (let k = 0; k < count; k++) out.push(words[i + k]);
        }
        i += count;
    }
    return new Uint32Array(out);
}

async function main() {
    const naga = await loadNaga();
    const shaderDir = path.join(racerRoot, "src/render/shaders");
    const outDir = path.join(shaderDir, "spirv");
    fs.mkdirSync(outDir, { recursive: true });

    const files = fs.readdirSync(shaderDir).filter((f) => f.endsWith(".wgsl")).sort();
    const hasSpirvVal = fs.existsSync("/usr/bin/spirv-val");

    for (const f of files) {
        const stem = f.replace(/\.wgsl$/, "");
        const src = fs.readFileSync(path.join(shaderDir, f), "utf8");
        let spvWords = naga.translate({
            from: "wgsl",
            source: src,
            to: "spirv",
            options: { flags: { adjustCoordinateSpace: true, labelVaryings: true, clampFragDepth: true } },
        });
        spvWords = sanitizeSpirvExplicitLayouts(spvWords);
        const outPath = path.join(outDir, `${stem}.spv`);
        fs.writeFileSync(outPath, Buffer.from(spvWords.buffer, spvWords.byteOffset, spvWords.byteLength));
        if (hasSpirvVal) {
            execFileSync("/usr/bin/spirv-val", ["--target-env", "vulkan1.3", outPath], { stdio: "pipe" });
        }
        console.log(`Compiled ${f} -> spirv/${stem}.spv (${spvWords.byteLength} bytes)`);
    }
}

main().catch((e) => {
    console.error(e);
    process.exit(1);
});
