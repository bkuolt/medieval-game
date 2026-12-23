struct WaterVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) tangent : vec4<f32>, // x = bedDepth, yz = flowDir.xz, w = cascadeFactor
    @location(3) uv : vec2<f32>,
};

struct WaterUniforms {
    viewProj : mat4x4<f32>,
    waterParams : vec4<f32>, // x = timeSec, y = waterLevel, z = rainIntensity, w = 0
    sunDir : vec4<f32>,      // xyz = normalized sunDir, w = 0
    cameraPos : vec4<f32>,   // xyz = camera world position
};

@group(0) @binding(0) var<uniform> waterUbo : WaterUniforms;
@group(0) @binding(1) var envCubemap : texture_cube<f32>;
@group(0) @binding(2) var envSampler : sampler;

struct WaterVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) bedDepth : f32,
    @location(2) uv : vec2<f32>,
    @location(3) flowCascade : vec3<f32>, // xy = flowDir, z = cascadeFactor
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
    out.flowCascade = vec3<f32>(in.tangent.y, in.tangent.z, in.tangent.w);
    return out;
}

@fragment
fn fs_water(in : WaterVsOut) -> @location(0) vec4<f32> {
    if (in.bedDepth <= 0.005) {
        discard;
    }

    let t = waterUbo.waterParams.x;
    let flowDir = in.flowCascade.xy;
    let cascade = in.flowCascade.z;

    // Dual scrolling normal-ripple waves aligned with stream flow
    let p1 = in.worldPos.xz * 1.15 - flowDir * (t * (0.45 + cascade * 0.7));
    let p2 = in.worldPos.xz * 2.35 + vec2<f32>(-flowDir.y, flowDir.x) * (t * 0.28) - flowDir * (t * 0.35);

    let nx1 = cos(p1.x * 3.1 + sin(p1.y * 2.4)) * 0.065;
    let nz1 = sin(p1.y * 3.4 - cos(p1.x * 2.1)) * 0.065;
    let nx2 = cos(p2.x * 4.7 - sin(p2.y * 4.2)) * 0.040;
    let nz2 = sin(p2.y * 5.1 + cos(p2.x * 3.8)) * 0.040;
    let rippleAmp = 1.0 + cascade * 1.5;
    let N = normalize(vec3<f32>((nx1 + nx2) * rippleAmp, 1.0, (nz1 + nz2) * rippleAmp));

    let V = normalize(waterUbo.cameraPos.xyz - in.worldPos);
    let L = normalize(waterUbo.sunDir.xyz);
    let H = normalize(V + L);

    // Schlick Fresnel
    let NdotV = max(dot(N, V), 0.0);
    let fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);

    // Cubemap sky/environment reflection
    let R = reflect(-V, N);
    let envRefl = textureSampleLevel(envCubemap, envSampler, R, 0.25).rgb;

    // Beer-Lambert depth absorption
    let absorption = exp(-in.bedDepth * vec3<f32>(0.55, 0.22, 0.14));
    let shallowCol = vec3<f32>(0.24, 0.56, 0.60);
    let deepCol = vec3<f32>(0.05, 0.20, 0.28);
    let waterBody = mix(deepCol, shallowCol, absorption);

    // Subtle caustic bands in shallow water
    let rippleScalar = (nx1 + nz2) * 5.0 + 0.5;
    let caustic = smoothstep(0.55, 0.95, rippleScalar) * absorption.g * 0.16;

    // Sharp GGX-like sun specular glints (HDR > 1.0 for subtle bloom)
    let NdotH = max(dot(N, H), 0.0);
    let sunSpec = vec3<f32>(1.0, 0.94, 0.80) * pow(NdotH, 160.0) * 2.2 * max(L.y, 0.0);

    var col = mix(waterBody + caustic, envRefl, clamp(fresnel * 0.85, 0.08, 0.88)) + sunSpec;

    // Raindrop splash rings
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

    // Shoreline & cascade whitewater foam
    let shoreFoam = 1.0 - smoothstep(0.02, 0.22, in.bedDepth + (rippleScalar - 0.5) * 0.08);
    let cascadeFoam = cascade * smoothstep(0.25, 0.85, sin(p1.x * 6.0 + p2.y * 5.0) * 0.5 + 0.5) * 0.85;
    let totalFoam = clamp(shoreFoam * 0.72 + cascadeFoam + rainRings * 0.55, 0.0, 0.92);
    col = mix(col, vec3<f32>(0.90, 0.95, 0.97), totalFoam);

    let depthAlpha = clamp(1.0 - exp(-in.bedDepth * 2.2), 0.35, 0.94);
    let alpha = clamp(max(depthAlpha, fresnel * 0.65) + totalFoam * 0.25, 0.0, 0.95);
    return vec4<f32>(col, alpha);
}
