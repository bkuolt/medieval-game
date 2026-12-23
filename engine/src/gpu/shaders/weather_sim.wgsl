// Camera-centered wrapped 3D weather particle box (40 x 22 x 40 m) for Rain streaks & Alpine snowflakes.

struct GpuParticle {
    posSize : vec4<f32>,
    velLife : vec4<f32>,
    color : vec4<f32>,
    params : vec4<f32>, // x = maxLife, y = gravityScale, z = drag, w = floorY
    misc : vec4<f32>,   // x = typeId, y = rotRad, z = angularVel, w = growthOrHeat
};

struct WeatherSimUniforms {
    camPosDt : vec4<f32>,  // xyz = cameraPos, w = dt
    boxParams : vec4<f32>, // x = boxHalfX, y = boxHalfY, z = boxHalfZ, w = mode (1=Rain, 2=Snow)
    windTime : vec4<f32>,  // xyz = windVel, w = timeSec
    counts : vec4<f32>,    // x = maxParticles, y = intensity [0..1]
};

struct DrawIndirectArgs {
    vertexCount : u32,
    instanceCount : atomic<u32>,
    firstVertex : u32,
    firstInstance : u32,
};

@group(0) @binding(0) var<uniform> ubo : WeatherSimUniforms;
@group(0) @binding(1) var<storage, read_write> particles : array<GpuParticle>;
@group(0) @binding(2) var<storage, read_write> aliveIndices : array<u32>;
@group(0) @binding(3) var<storage, read_write> drawArgs : DrawIndirectArgs;

fn hash11(n : f32) -> f32 {
    return fract(sin(n * 127.1 + 311.7) * 43758.5453123);
}

@compute @workgroup_size(64, 1, 1)
fn cs_weather(@builtin(global_invocation_id) gid : vec3<u32>) {
    let idx = gid.x;
    let count = u32(ubo.counts.x);
    if (idx >= count) {
        return;
    }

    var p = particles[idx];
    let intensity = clamp(ubo.counts.y, 0.0, 1.0);
    if (intensity <= 0.01) {
        p.velLife.w = 0.0;
        particles[idx] = p;
        return;
    }

    let dt = clamp(ubo.camPosDt.w, 0.0, 0.05);
    let cam = ubo.camPosDt.xyz;
    let halfExt = ubo.boxParams.xyz;
    let fullExt = halfExt * 2.0;
    let mode = ubo.boxParams.w;
    let fi = f32(idx);

    if (p.velLife.w <= 0.0) {
        // Initialize deterministic position inside camera box
        let rx = hash11(fi * 1.13 + 3.1) - 0.5;
        let ry = hash11(fi * 2.71 + 7.3) - 0.5;
        let rz = hash11(fi * 3.97 + 1.9) - 0.5;
        p.posSize.x = cam.x + rx * fullExt.x;
        p.posSize.y = cam.y + ry * fullExt.y + 4.0;
        p.posSize.z = cam.z + rz * fullExt.z;
    }

    let isSnow = mode > 1.5;
    if (isSnow) {
        let sway = sin(ubo.windTime.w * 1.8 + fi * 0.71) * 1.4;
        p.velLife.x = ubo.windTime.x + sway;
        p.velLife.y = -2.6 - hash11(fi * 5.1) * 1.6;
        p.velLife.z = ubo.windTime.z + cos(ubo.windTime.w * 1.4 + fi * 0.53) * 1.2;
        p.posSize.w = 0.14 + hash11(fi * 7.3) * 0.10;
        p.color = vec4<f32>(0.95, 0.98, 1.0, 0.72 * intensity);
    } else {
        p.velLife.x = ubo.windTime.x;
        p.velLife.y = -26.0 - hash11(fi * 4.3) * 6.0;
        p.velLife.z = ubo.windTime.z;
        p.posSize.w = 0.10 + hash11(fi * 6.1) * 0.06;
        p.color = vec4<f32>(0.82, 0.92, 1.08, 0.42 * intensity);
    }

    p.posSize.x += p.velLife.x * dt;
    p.posSize.y += p.velLife.y * dt;
    p.posSize.z += p.velLife.z * dt;

    // Wrap cleanly modulo box size around camera position
    let relX = p.posSize.x - cam.x;
    let relY = p.posSize.y - (cam.y + 4.0);
    let relZ = p.posSize.z - cam.z;
    p.posSize.x = cam.x + (relX - floor((relX + halfExt.x) / fullExt.x) * fullExt.x);
    p.posSize.y = (cam.y + 4.0) + (relY - floor((relY + halfExt.y) / fullExt.y) * fullExt.y);
    p.posSize.z = cam.z + (relZ - floor((relZ + halfExt.z) / fullExt.z) * fullExt.z);

    p.velLife.w = 1.0;
    p.params = vec4<f32>(1.0, 0.0, 0.0, -9999.0);
    p.misc = vec4<f32>(select(2.0, 4.0, isSnow), fi * 0.37, select(0.0, 0.8, isSnow), 0.3);
    particles[idx] = p;
    let slot = atomicAdd(&drawArgs.instanceCount, 1u);
    aliveIndices[slot] = idx;
}
