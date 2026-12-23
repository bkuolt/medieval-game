// Tire skidmark decal shader with twin tread grooves & soft feathered edges.

struct SkidUniforms {
    viewProj : mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> ubo : SkidUniforms;

struct SkidIn {
    @location(0) position : vec3<f32>,
    @location(1) uv : vec2<f32>,
    @location(2) alpha : f32,
};

struct SkidOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) uv : vec2<f32>,
    @location(1) alpha : f32,
};

@vertex
fn vs_skid(in : SkidIn) -> SkidOut {
    var out : SkidOut;
    out.clipPos = ubo.viewProj * vec4<f32>(in.position, 1.0);
    out.uv = in.uv;
    out.alpha = in.alpha;
    return out;
}

@fragment
fn fs_skid(in : SkidOut) -> @location(0) vec4<f32> {
    if (in.uv.y < -0.5) {
        // Soft elliptical ground contact AO decal under vehicles (Beta-11)
        let p = in.uv.xy * vec2<f32>(2.0, 2.0) - vec2<f32>(1.0, -2.0);
        let d = length(vec2<f32>(p.x * 1.05, p.y * 0.96));
        let ao = pow(clamp(1.0 - d, 0.0, 1.0), 1.65) * in.alpha;
        if (ao <= 0.01) {
            discard;
        }
        return vec4<f32>(0.015, 0.018, 0.025, ao);
    }
    let edge = smoothstep(0.0, 0.18, in.uv.x) * (1.0 - smoothstep(0.82, 1.0, in.uv.x));
    // 3 longitudinal tire tread grooves across the rubber strip
    let g1 = 1.0 - 0.55 * exp(-pow((in.uv.x - 0.30) * 16.0, 2.0));
    let g2 = 1.0 - 0.65 * exp(-pow((in.uv.x - 0.50) * 18.0, 2.0));
    let g3 = 1.0 - 0.55 * exp(-pow((in.uv.x - 0.70) * 16.0, 2.0));
    let a = edge * g1 * g2 * g3 * in.alpha * 0.62;
    if (a <= 0.01) {
        discard;
    }
    return vec4<f32>(0.035, 0.038, 0.044, a);
}
