// Stylized tropical coastal ocean shader with turquoise shallow absorption & multi-crest surf waves.

struct OceanUniforms {
    viewProj : mat4x4<f32>,
    oceanParams : vec4<f32>,      // x = timeSec, y = oceanLevelY, z = waveScale, w = 0
    sunDir : vec4<f32>,           // xyz = unit sun dir, w = solarElev
    cameraPos : vec4<f32>,        // xyz = camera world pos
    horizonFogColor : vec4<f32>,  // xyz = linear haze color, w = fogStartM
    horizonFogParams : vec4<f32>, // x = density, y = maxBlend
};

@group(0) @binding(0) var<uniform> ubo : OceanUniforms;
@group(0) @binding(1) var envCubemap : texture_cube<f32>;
@group(0) @binding(2) var envSampler : sampler;

struct OceanVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) shoreDepth : f32,
};

struct OceanVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) shoreDepth : f32,
};

@vertex
fn vs_ocean(in : OceanVertexInput) -> OceanVsOut {
    var out : OceanVsOut;
    let t = ubo.oceanParams.x;
    let swellAmp = clamp(in.shoreDepth * 0.04, 0.0, 0.14);
    let swell = sin(in.position.x * 0.045 + t * 1.35) * cos(in.position.z * 0.038 - t * 1.05) * swellAmp;
    let wp = vec3<f32>(in.position.x, ubo.oceanParams.y + swell, in.position.z);
    out.clipPos = ubo.viewProj * vec4<f32>(wp, 1.0);
    out.worldPos = wp;
    out.shoreDepth = in.shoreDepth;
    return out;
}

@fragment
fn fs_ocean(in : OceanVsOut) -> @location(0) vec4<f32> {
    let t = ubo.oceanParams.x;
    let depth = max(in.shoreDepth, 0.0);

    // Dual-layer animated wave normals
    let p1 = in.worldPos.xz * 0.22 + vec2<f32>(t * 0.55, -t * 0.35);
    let p2 = in.worldPos.xz * 0.48 + vec2<f32>(-t * 0.42, t * 0.62);
    let nx = (sin(p1.x) * cos(p1.y) * 0.055) + (cos(p2.x + p2.y) * 0.035);
    let nz = (cos(p1.x) * sin(p1.y) * 0.055) + (sin(p2.x - p2.y) * 0.035);
    let N = normalize(vec3<f32>(nx, 1.0, nz));

    let V = normalize(ubo.cameraPos.xyz - in.worldPos);
    let sunL = normalize(ubo.sunDir.xyz);
    let NdotV = max(dot(N, V), 0.001);

    // Tropical depth absorption: turquoise shallows -> rich azure open sea
    let shallowCol = vec3<f32>(0.10, 0.78, 0.78);
    let midCol = vec3<f32>(0.05, 0.49, 0.70);
    let deepCol = vec3<f32>(0.04, 0.28, 0.56);
    let tShallow = smoothstep(0.0, 4.5, depth);
    let tDeep = smoothstep(3.5, 16.0, depth);
    var waterCol = mix(shallowCol, midCol, tShallow);
    waterCol = mix(waterCol, deepCol, tDeep);

    // Fresnel environment reflection
    let R = reflect(-V, N);
    let envRefl = textureSampleLevel(envCubemap, envSampler, R, 1.2).rgb;
    let fresnel = 0.03 + 0.97 * pow(1.0 - NdotV, 4.2);
    waterCol = mix(waterCol, envRefl * 0.92, clamp(fresnel * 0.62, 0.0, 0.68));

    // Crisp sun sparkle across ocean ripples
    let H = normalize(sunL + V);
    let sparkle = pow(max(dot(N, H), 0.0), 170.0) * 2.4;
    let broadSpec = pow(max(dot(N, H), 0.0), 28.0) * 0.22;
    waterCol += vec3<f32>(1.25, 1.18, 1.05) * (sparkle + broadSpec);

    // 2-3 staggered white surf wave crests approaching shore + shoreline foam
    let shorePerturb = sin(in.worldPos.x * 0.038 + in.worldPos.z * 0.031) * 0.45 +
                       cos(in.worldPos.x * 0.09 - in.worldPos.z * 0.07) * 0.18;
    let surfPhase = (depth + shorePerturb) * 2.15 - t * 1.95;
    let waveCrest = pow(max(0.0, sin(surfPhase)), 7.0) *
                    smoothstep(4.8, 0.35, depth) * smoothstep(0.03, 0.22, depth);
    let shoreFoam = (1.0 - smoothstep(0.06, 0.32, depth)) *
                    (0.75 + 0.25 * sin(in.worldPos.x * 0.25 - t * 2.4));
    let foamMask = clamp(waveCrest * 0.92 + shoreFoam * 0.85, 0.0, 1.0);
    let foamCol = vec3<f32>(0.96, 0.98, 1.00);
    waterCol = mix(waterCol, foamCol, foamMask);

    // Horizon fog matching terrain/track/pbr
    let horizonDist = length(in.worldPos - ubo.cameraPos.xyz);
    let fogStart = ubo.horizonFogColor.w;
    let fogDensity = ubo.horizonFogParams.x;
    let fogMax = ubo.horizonFogParams.y;
    let horizonFog = clamp(1.0 - exp(-max(horizonDist - fogStart, 0.0) * fogDensity), 0.0, fogMax);
    waterCol = mix(waterCol, ubo.horizonFogColor.rgb, horizonFog);

    let alpha = clamp(max(smoothstep(0.0, 0.24, depth) * 0.90 + 0.08 * tDeep, foamMask), 0.0, 0.98);
    return vec4<f32>(waterCol, alpha);
}
