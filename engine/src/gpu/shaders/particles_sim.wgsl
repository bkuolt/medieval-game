// Compute simulation shader for 80-byte GPU ring-buffer particle system 2.0 (wake turbulence, rotation, bounce scatter).
struct GpuParticle {
    posSize : vec4<f32>, // xyz = world pos, w = startSize (m)
    velLife : vec4<f32>, // xyz = velocity, w = remaining life (sec)
    color : vec4<f32>,   // rgba HDR linear
    params : vec4<f32>,  // x = maxLife, y = gravityScale, z = drag, w = floorY
    misc : vec4<f32>,    // x = typeId, y = rotRad, z = angularVelRadSec, w = growthOrHeatParam
};

struct ParticleSimUniforms {
    simParams : vec4<f32>,        // x = dt, y = maxCount, z = timeSec, w = 0
    carWakePosRadius : vec4<f32>, // xyz = carPos, w = wakeRadius
    carWakeVelSpeed : vec4<f32>,  // xyz = carVel, w = speedMs
};

struct DrawIndirectArgs {
    vertexCount : u32,
    instanceCount : atomic<u32>,
    firstVertex : u32,
    firstInstance : u32,
};

@group(0) @binding(0) var<uniform> ubo : ParticleSimUniforms;
@group(0) @binding(1) var<storage, read_write> particles : array<GpuParticle>;
@group(0) @binding(2) var<storage, read_write> aliveIndices : array<u32>;
@group(0) @binding(3) var<storage, read_write> drawArgs : DrawIndirectArgs;

fn hash11Sim(n : f32) -> f32 {
    return fract(sin(n * 127.1 + 311.7) * 43758.5453123);
}

@compute @workgroup_size(64)
fn cs_simulate(@builtin(global_invocation_id) gid : vec3<u32>) {
    let idx = gid.x;
    let maxCount = u32(ubo.simParams.y);
    if (idx >= maxCount) {
        return;
    }

    var p = particles[idx];
    let dt = ubo.simParams.x;
    if (p.velLife.w <= 0.0 || dt <= 0.0) {
        return;
    }

    let life = max(p.velLife.w - dt, 0.0);
    let time = ubo.simParams.z;
    let typeId = u32(p.misc.x + 0.5);
    var pos = p.posSize.xyz;
    var vel = p.velLife.xyz;
    var rotRad = p.misc.y + p.misc.z * dt;
    vel.y = vel.y - 9.81 * p.params.y * dt;

    // 3D curl turbulence for buoyant smoke, dust, mist and leaves
    let turbWeight = clamp(1.0 - abs(p.params.y) * 0.7, 0.0, 1.0);
    if (turbWeight > 0.05 && typeId != 3u) {
        let curl = vec3<f32>(sin(pos.z * 1.9 + time * 2.1), 0.25 * sin(pos.x * 1.3 + pos.z * 1.1 + time * 1.5),
                             cos(pos.x * 1.9 - time * 1.7));
        vel = vel + curl * (1.25 * turbWeight * dt);
    }

    // Car wake turbulence pushes smoke, mist & leaves outward and into the slipstream behind the car
    if (ubo.carWakeVelSpeed.w > 4.0 && (typeId == 0u || typeId == 2u || typeId == 4u)) {
        let toP = pos.xz - ubo.carWakePosRadius.xz;
        let dist = length(toP);
        if (dist > 0.1 && dist < 4.5) {
            let wakeW = (1.0 - dist / 4.5) * clamp(ubo.carWakeVelSpeed.w / 30.0, 0.0, 1.2);
            let outDir = toP / dist;
            vel.x += outDir.x * 6.5 * wakeW * dt - ubo.carWakeVelSpeed.x * 0.18 * wakeW * dt;
            vel.z += outDir.y * 6.5 * wakeW * dt - ubo.carWakeVelSpeed.z * 0.18 * wakeW * dt;
            vel.y += 1.4 * wakeW * dt;
        }
    }

    vel = vel * max(0.0, 1.0 - p.params.z * dt);
    pos = pos + vel * dt;

    if (pos.y < p.params.w && vel.y < 0.0) {
        pos.y = p.params.w;
        if (typeId == 1u) {
            // Spark asymmetric bounce scatter + extra friction
            let rx = (hash11Sim(f32(idx) * 1.73 + time * 19.0) - 0.5) * 0.56;
            let rz = (hash11Sim(f32(idx) * 2.91 + time * 23.0) - 0.5) * 0.56;
            vel.y = -vel.y * 0.36;
            vel.x = vel.x * (0.64 + rx);
            vel.z = vel.z * (0.64 + rz);
        } else {
            vel.y = -vel.y * 0.35;
            vel.x = vel.x * 0.78;
            vel.z = vel.z * 0.78;
        }
    }

    p.posSize = vec4<f32>(pos, p.posSize.w);
    p.velLife = vec4<f32>(vel, life);
    p.misc.y = rotRad;
    particles[idx] = p;
    if (life > 0.0) {
        let slot = atomicAdd(&drawArgs.instanceCount, 1u);
        aliveIndices[slot] = idx;
    }
}
