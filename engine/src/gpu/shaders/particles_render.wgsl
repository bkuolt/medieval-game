// Instanced HDR billboard render shader for GPU-simulated particles.
struct GpuParticle {
    posSize : vec4<f32>,
    velLife : vec4<f32>,
    color : vec4<f32>,
    params : vec4<f32>,
};

struct ParticleRenderUniforms {
    viewProj : mat4x4<f32>,
    camRight : vec4<f32>,
    camUp : vec4<f32>,
};

@group(0) @binding(0) var<uniform> ubo : ParticleRenderUniforms;
@group(0) @binding(1) var<storage, read> particles : array<GpuParticle>;

struct VertexOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) uv : vec2<f32>,
    @location(1) color : vec4<f32>,
};

@vertex
fn vs_particle(@builtin(vertex_index) vIdx : u32, @builtin(instance_index) instIdx : u32) -> VertexOut {
    let corners = array<vec2<f32>, 6>(
        vec2<f32>(-0.5, -0.5), vec2<f32>( 0.5, -0.5), vec2<f32>( 0.5,  0.5),
        vec2<f32>(-0.5, -0.5), vec2<f32>( 0.5,  0.5), vec2<f32>(-0.5,  0.5)
    );
    let p = particles[instIdx];
    var out : VertexOut;
    if (p.velLife.w <= 0.0 || p.posSize.w <= 0.0) {
        out.clipPos = vec4<f32>(0.0, 0.0, 2.0, 1.0);
        out.uv = vec2<f32>(0.0);
        out.color = vec4<f32>(0.0);
        return out;
    }

    let c = corners[vIdx];
    let lifeRatio = clamp(p.velLife.w / max(p.params.x, 0.001), 0.0, 1.0);
    let ageT = 1.0 - lifeRatio;

    // Size-over-life: quick pop-in, gentle expansion for smoke/clouds, taper at end
    let sizeCurve = smoothstep(0.0, 0.12, ageT) * mix(1.35, 0.55, ageT);
    let baseSize = p.posSize.w * max(sizeCurve, 0.25);

    // Velocity-aligned streaks for fast sparks, nitro plasma, rain spray (> 1.5 m/s)
    let vel = p.velLife.xyz;
    let speed = length(vel);
    let camR = ubo.camRight.xyz;
    let camU = ubo.camUp.xyz;
    var axisX = camR;
    var axisY = camU;
    var scaleX = baseSize;
    var scaleY = baseSize;

    if (speed > 1.5) {
        let vx = dot(vel, camR);
        let vy = dot(vel, camU);
        let projLen = sqrt(vx * vx + vy * vy);
        if (projLen > 0.25) {
            let dir2 = vec2<f32>(vx, vy) / projLen;
            let stretch = clamp(1.0 + (speed - 1.5) * 0.18, 1.0, 4.2);
            let narrow = mix(1.0, 0.24, clamp((speed - 1.5) * 0.14, 0.0, 1.0));
            axisX = camR * dir2.x + camU * dir2.y;
            axisY = camR * (-dir2.y) + camU * dir2.x;
            scaleX = baseSize * stretch;
            scaleY = baseSize * narrow;
        }
    }

    let worldPos = p.posSize.xyz + axisX * (c.x * scaleX) + axisY * (c.y * scaleY);
    out.clipPos = ubo.viewProj * vec4<f32>(worldPos, 1.0);
    out.uv = c + vec2<f32>(0.5);
    out.color = vec4<f32>(p.color.rgb, p.color.a * smoothstep(0.0, 0.15, lifeRatio));
    return out;
}

@fragment
fn fs_particle(in : VertexOut) -> @location(0) vec4<f32> {
    let d = length(in.uv - vec2<f32>(0.5)) * 2.0;
    let falloff = pow(max(0.0, 1.0 - d), 1.8);
    if (falloff <= 0.001 || in.color.a <= 0.001) {
        discard;
    }
    let hotCore = pow(max(0.0, 1.0 - d), 3.6);
    let col = in.color.rgb + vec3<f32>(hotCore * 0.45) * min(length(in.color.rgb), 2.0);
    return vec4<f32>(col, in.color.a * falloff);
}
