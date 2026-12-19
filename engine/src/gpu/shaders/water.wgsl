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
    let flowUv1 = vec2<f32>(in.worldPos.x * 0.45 - t * 0.38, in.worldPos.z * 0.55);
    let flowUv2 = vec2<f32>(in.worldPos.x * 0.85 - t * 0.22, in.worldPos.z * 0.95 + sin(in.worldPos.x * 0.7) * 0.4);
    let ripple1 = sin(flowUv1.x * 5.2 + sin(flowUv1.y * 3.8)) * 0.5 + 0.5;
    let ripple2 = cos(flowUv2.x * 7.5 - sin(flowUv2.y * 6.0)) * 0.5 + 0.5;
    let ripple = ripple1 * 0.6 + ripple2 * 0.4;

    let shallowColor = vec3<f32>(0.26, 0.58, 0.64);
    let deepColor = vec3<f32>(0.10, 0.32, 0.42);
    let depthFactor = clamp(in.bedDepth / 0.80, 0.0, 1.0);
    var col = mix(shallowColor, deepColor, depthFactor);

    // Subtle caustic bands & sun sparkle
    let sunN = normalize(waterUbo.sunDir.xyz);
    let caustic = smoothstep(0.62, 0.92, ripple) * (1.0 - depthFactor * 0.55);
    col += vec3<f32>(0.14, 0.24, 0.26) * caustic;
    let shimmer = pow(max(ripple * sunN.y, 0.0), 4.0) * 0.36;
    col += vec3<f32>(1.0, 0.95, 0.82) * shimmer;

    // Animated concentric raindrop splash rings when raining
    let rainIntensity = waterUbo.waterParams.z;
    var rainRings = 0.0;
    if (rainIntensity > 0.01) {
        let cell = floor(in.worldPos.xz * 1.4);
        let rnd = fract(sin(dot(cell, vec2<f32>(12.9898, 78.233))) * 43758.5453);
        let local = fract(in.worldPos.xz * 1.4) - vec2<f32>(0.5);
        let cycle = fract(t * 1.35 + rnd);
        let ringDist = abs(length(local) - cycle * 0.42);
        rainRings = (1.0 - smoothstep(0.01, 0.055, ringDist)) * (1.0 - cycle) * rainIntensity;
    }

    // Animated shoreline foam where water meets creek bank
    let foamLine = 1.0 - smoothstep(0.02, 0.20, in.bedDepth + (ripple - 0.5) * 0.07);
    col = mix(col, vec3<f32>(0.90, 0.95, 0.97), clamp(foamLine * 0.72 + rainRings * 0.55, 0.0, 0.92));

    let alpha = clamp(0.46 + depthFactor * 0.42 + foamLine * 0.25 + rainRings * 0.20, 0.0, 0.92);
    return vec4<f32>(col, alpha);
}
