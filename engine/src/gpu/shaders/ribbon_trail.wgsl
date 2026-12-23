struect RibbonVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) uv : vec2<f32>,
    @location(2) alpha : f32,
};

struct RibbonUniforms {
    viewProj : mat4x4<f32>,
    baseColor : vec4<f32>,
};

@group(0) @binding(0) var<uniform> ribbonUbo : RibbonUniforms;

struct RibbonVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) uv : vec2<f32>,
    @location(1) alpha : f32,
};

@vertex
fn vs_ribbon(in : RibbonVertexInput) -> RibbonVsOut {
    var out : RibbonVsOut;
    out.clipPos = ribbonUbo.viewProj * vec4<f32>(in.position, 1.0);
    out.uv = in.uv;
    out.alpha = in.alpha;
    return out;
}

@fragment
fn fs_ribbon(in : RibbonVsOut) -> @location(0) vec4<f32> {
    let edge = 1.0 - abs(in.uv.x * 2.0 - 1.0);
    let edgeSoft = smoothstep(0.0, 0.25, edge);
    let a = clamp(in.alpha * edgeSoft * ribbonUbo.baseColor.a, 0.0, 1.0);
    if (a <= 0.01) {
        discard;
    }
    return vec4<f32>(ribbonUbo.baseColor.rgb, a);
}

