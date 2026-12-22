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
    let worldPos = p.posSize.xyz + (ubo.camRight.xyz * c.x + ubo.camUp.xyz * c.y) * p.posSize.w;
    out.clipPos = ubo.viewProj * vec4<f32>(worldPos, 1.0);
    out.uv = c + vec2<f32>(0.5);
    out.color = vec4<f32>(p.color.rgb, p.color.a * lifeRatio);
    return out;
}

@fragment
fn fs_particle(in : VertexOut) -> @location(0) vec4<f32> {
    let d = length(in.uv - vec2<f32>(0.5)) * 2.0;
    let falloff = pow(max(0.0, 1.0 - d), 1.8);
    if (falloff <= 0.001 || in.color.a <= 0.001) {
        discard;
    }
    return vec4<f32>(in.color.rgb, in.color.a * falloff);
}
