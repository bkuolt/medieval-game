// Ring-buffered tire skidmark decal shader (HDR transparent pass).

struct SkidUniforms {
    viewProj : mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> ubo : SkidUniforms;

struct SkidVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) uv : vec2<f32>,
    @location(2) alpha : f32,
};

struct SkidVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) uv : vec2<f32>,
    @location(1) alpha : f32,
};

@vertex
fn vs_skid(in : SkidVertexInput) -> SkidVsOut {
    var out : SkidVsOut;
    out.clipPos = ubo.viewProj * vec4<f32>(in.position, 1.0);
    out.uv = in.uv;
    out.alpha = in.alpha;
    return out;
}

@fragment
fn fs_skid(in : SkidVsOut) -> @location(0) vec4<f32> {
    let edgeFade = 1.0 - smoothstep(0.32, 0.50, abs(in.uv.x - 0.5));
    let tread = 0.85 + 0.15 * sin(in.uv.x * 28.0);
    let a = clamp(in.alpha * edgeFade * 0.68, 0.0, 0.78);
    return vec4<f32>(vec3<f32>(0.04, 0.045, 0.05) * tread, a);
}
