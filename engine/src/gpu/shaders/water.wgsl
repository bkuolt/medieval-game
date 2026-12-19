struct WaterVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) tangent : vec4<f32>, // x = bedDepth (waterLevel - terrainHeight)
    @location(3) uv : vec2<f32>,
};

struct WaterUniforms {
    viewProj : mat4x4<f32>,
    waterParams : vec4<f32>, // x = timeSec, y = waterLevel, z = rainIntensity, w = 0
    sunDir : vec4<f32>,      // xyz = normalized sunDir, w = 0
};

@group(0) @binding(0) var<uniform> waterUbo : WaterUniforms;

struct WaterVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) bedDepth : f32,
    @location(2) uv : vec2<f32>,
};

@vertex
fn vs_water(in : WaterVertexInput) -> WaterVsOut {
    var out : WaterVsOut;
    let t = waterUbo.waterParams.x;
    let wave = sin(in.position.x * 1.4 + t * 2.1) * 0.018 + cos(in.position.z * 1.8 - t * 1.7) * 0.014;
    let displaced = vec3<f32>(in.position.x, in.position.y + wave * clamp(in.tangent.x * 2.5, 0.0, 1.0), in.position.z);
    out.clipPos = waterUbo.viewProj * vec4<f32>(displaced, 1.0);
    out.worldPos = displaced;
    out.bedDepth = in.tangent.x;
    out.uv = in.uv;
    return out;
}

@fragment
fn fs_water(in : WaterVsOut) -> @location(0) vec4<f32> {
    if (in.bedDepth <= 0.005) {
        discard;
    }

    let t = waterUbo.waterParams.x;
    let flowUv = vec2<f32>(in.worldPos.x * 0.35 - t * 0.32, in.worldPos.z * 0.45);
    let ripple = sin(flowUv.x * 6.0 + sin(flowUv.y * 4.0)) * 0.5 + 0.5;

    let shallowColor = vec3<f32>(0.31, 0.66, 0.72);
    let deepColor = vec3<f32>(0.12, 0.37, 0.45);
    let depthFactor = clamp(in.bedDepth / 0.85, 0.0, 1.0);
    var col = mix(shallowColor, deepColor, depthFactor);

    // Subtle specular shimmer from sun
    let sunN = normalize(waterUbo.sunDir.xyz);
    let shimmer = pow(max(ripple * sunN.y, 0.0), 3.0) * 0.28;
    col += vec3<f32>(0.95, 0.92, 0.80) * shimmer;

    // Shoreline foam where water is shallow
    let foamLine = 1.0 - smoothstep(0.03, 0.22, in.bedDepth + (ripple - 0.5) * 0.06);
    col = mix(col, vec3<f32>(0.92, 0.96, 0.98), foamLine * 0.78);

    let alpha = clamp(0.45 + depthFactor * 0.42 + foamLine * 0.25, 0.0, 0.92);
    return vec4<f32>(col, alpha);
}
