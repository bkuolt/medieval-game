// Compute simulation shader for GPU ring-buffer particle system.
struct GpuParticle {
    posSize : vec4<f32>, // xyz = world pos, w = size (m)
    velLife : vec4<f32>, // xyz = velocity, w = remaining life (sec)
    color : vec4<f32>,   // rgba HDR linear
    params : vec4<f32>,  // x = maxLife, y = gravityScale, z = drag, w = floorY
};

struct ParticleSimUniforms {
    simParams : vec4<f32>, // x = dt, y = maxCount, z = timeSec, w = 0
};

@group(0) @binding(0) var<uniform> ubo : ParticleSimUniforms;
@group(0) @binding(1) var<storage, read_write> particles : array<GpuParticle>;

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
    var pos = p.posSize.xyz;
    var vel = p.velLife.xyz;
    vel.y = vel.y - 9.81 * p.params.y * dt;

    // Gentle 3D curl turbulence for buoyant smoke, ocean spray, and pollen
    let turbWeight = clamp(1.0 - abs(p.params.y) * 0.7, 0.0, 1.0);
    if (turbWeight > 0.05) {
        let curl = vec3<f32>(sin(pos.z * 1.9 + time * 2.1), 0.25 * sin(pos.x * 1.3 + pos.z * 1.1 + time * 1.5),
                             cos(pos.x * 1.9 - time * 1.7));
        vel = vel + curl * (1.15 * turbWeight * dt);
    }

    vel = vel * max(0.0, 1.0 - p.params.z * dt);

    pos = pos + vel * dt;
    if (pos.y < p.params.w && vel.y < 0.0) {
        pos.y = p.params.w;
        vel.y = -vel.y * 0.42;
        vel.x = vel.x * 0.80;
        vel.z = vel.z * 0.80;
    }

    p.posSize = vec4<f32>(pos, p.posSize.w);
    p.velLife = vec4<f32>(vel, life);
    particles[idx] = p;
}
