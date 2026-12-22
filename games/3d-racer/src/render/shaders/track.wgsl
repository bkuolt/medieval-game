// Self-contained procedural track shader for 3D Arcade Racer (WGSL + SPIR-V).

struct GpuPunctualLight {
    posOrDir : vec4<f32>,
    colorInt : vec4<f32>,
    spotParams : vec4<f32>,
};

struct SceneLightingUniforms {
    shIrradiance : array<vec4<f32>, 9>,
    lights : array<GpuPunctualLight, 32>,
    spotAngles : array<vec4<f32>, 32>,
    clusterMasks : array<vec4<u32>, 256>,
    gridParams : vec4<f32>,
    envParams : vec4<f32>,
    viewMatrix : mat4x4<f32>,
    weatherParams : vec4<f32>,
    cameraPos : vec4<f32>,
    lightDir : vec4<f32>,
    renderParams : vec4<f32>,
    horizonFogColor : vec4<f32>,
    horizonFogParams : vec4<f32>,
    styleParams : vec4<f32>,
};

struct TrackUniforms {
    viewProj : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    params : vec4<f32>, // x = timeSec, y = trackWidthM, z = isNight
};

@group(0) @binding(0) var<uniform> sceneLighting : SceneLightingUniforms;
@group(0) @binding(2) var shadowMap : texture_depth_2d;
@group(0) @binding(3) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> trackUbo : TrackUniforms;

struct TrackVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) uv : vec2<f32>,
    @location(3) attrs : vec4<f32>, // x = surfaceId, y = curvature, z = side, w = ao
};

struct TrackVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) worldNormal : vec3<f32>,
    @location(2) uv : vec2<f32>,
    @location(3) attrs : vec4<f32>,
};

@vertex
fn vs_track(in : TrackVertexInput) -> TrackVsOut {
    var out : TrackVsOut;
    out.clipPos = trackUbo.viewProj * vec4<f32>(in.position, 1.0);
    out.worldPos = in.position;
    out.worldNormal = normalize(in.normal);
    out.uv = in.uv;
    out.attrs = in.attrs;
    return out;
}

fn hash21(p : vec2<f32>) -> f32 {
    let h = sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453123;
    return fract(h);
}

fn evaluateDiurnalSunRadiance(elev : f32) -> vec3<f32> {
    let dayFactor = smoothstep(-0.08, 0.25, elev);
    let noonColor = vec3<f32>(1.30, 1.24, 1.12);
    let sunsetColor = vec3<f32>(1.35, 0.72, 0.36);
    let twilightMix = smoothstep(0.02, 0.32, elev);
    return mix(sunsetColor, noonColor, twilightMix) * dayFactor + vec3<f32>(0.04, 0.06, 0.12) * (1.0 - dayFactor);
}

fn evaluateDiurnalAmbientScale(elev : f32) -> vec3<f32> {
    let dayFactor = smoothstep(-0.10, 0.22, elev);
    return mix(vec3<f32>(0.16, 0.20, 0.34), vec3<f32>(1.0, 1.0, 1.0), dayFactor);
}

fn computeTentPcfShadow(worldPos : vec3<f32>, normal : vec3<f32>, sunL : vec3<f32>) -> f32 {
    let ndotl = max(dot(normal, sunL), 0.0);
    let normalOffset = normal * (0.025 + 0.065 * (1.0 - ndotl));
    let sClip = trackUbo.lightViewProj * vec4<f32>(worldPos + normalOffset, 1.0);
    if (abs(sClip.w) < 1e-6) {
        return 1.0;
    }
    let sNdc = sClip.xyz / sClip.w;
    let sUv = vec2<f32>(sNdc.x * 0.5 + 0.5, 0.5 - sNdc.y * 0.5);
    if (sUv.x < 0.0 || sUv.x > 1.0 || sUv.y < 0.0 || sUv.y > 1.0 || sNdc.z < 0.0 || sNdc.z > 1.0) {
        return 1.0;
    }
    let texel = 1.0 / 2048.0;
    let bias = 0.00045 + 0.0010 * (1.0 - ndotl);
    let cmpZ = sNdc.z - bias;
    var sum = 0.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(-texel, -texel), cmpZ) * 1.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(0.0, -texel), cmpZ) * 2.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(texel, -texel), cmpZ) * 1.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(-texel, 0.0), cmpZ) * 2.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv, cmpZ) * 4.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(texel, 0.0), cmpZ) * 2.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(-texel, texel), cmpZ) * 1.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(0.0, texel), cmpZ) * 2.0;
    sum += textureSampleCompareLevel(shadowMap, shadowSampler, sUv + vec2<f32>(texel, texel), cmpZ) * 1.0;
    let edgeDist = min(min(sUv.x, 1.0 - sUv.x), min(sUv.y, 1.0 - sUv.y));
    let edgeFade = smoothstep(0.0, 0.035, edgeDist);
    return mix(1.0, sum / 16.0, edgeFade);
}

@fragment
fn fs_track(in : TrackVsOut) -> @location(0) vec4<f32> {
    let surfaceId = i32(floor(in.attrs.x + 0.5));
    let u = in.uv.x;
    let s = in.uv.y;
    let fwU = max(fwidth(u), 0.0015);
    let fwS = max(fwidth(s), 0.01);

    var albedo = vec3<f32>(0.18, 0.19, 0.21);
    var specStrength = 0.08;
    var emissive = vec3<f32>(0.0);

    if (surfaceId == 0) {
        // Cool road asphalt with fine longitudinal grain (high frequency, no blocky texels)
        let grainFine = hash21(floor(vec2<f32>(u * 520.0, s * 14.0)));
        let grainStreak = sin(u * 260.0 + sin(s * 0.35) * 2.5) * 0.5 + 0.5;
        albedo = vec3<f32>(0.145, 0.155, 0.175) * (0.93 + 0.07 * grainFine + 0.04 * grainStreak);

        // Subtle dark rubber racing line shifting opposite curvature
        let idealU = 0.5 - clamp(in.attrs.y * 8.5, -0.34, 0.34);
        let curveWeight = smoothstep(0.0025, 0.013, abs(in.attrs.y));
        let lineDist = abs(u - idealU);
        let rubberMask = (1.0 - smoothstep(0.05, 0.20, lineDist)) * (0.22 + 0.58 * curveWeight);
        albedo = mix(albedo, vec3<f32>(0.095, 0.102, 0.118), rubberMask);

        // White edge lines (smooth via fwidth)
        let leftEdge = 1.0 - smoothstep(0.024 - fwU, 0.024 + fwU, abs(u - 0.032));
        let rightEdge = 1.0 - smoothstep(0.024 - fwU, 0.024 + fwU, abs(u - 0.968));
        // Dashed center line (4.0 m dash / 9.0 m period)
        let centerU = 1.0 - smoothstep(0.011 - fwU, 0.011 + fwU, abs(u - 0.5));
        let dashPhase = fract(s / 9.0);
        let centerDash = (1.0 - smoothstep(0.42 - fwS * 0.05, 0.42 + fwS * 0.05, dashPhase)) *
                         smoothstep(0.0, 0.04, dashPhase);
        let paintMask = clamp(leftEdge + rightEdge + centerU * centerDash, 0.0, 1.0);
        albedo = mix(albedo, vec3<f32>(0.90, 0.92, 0.94), paintMask * 0.92);
        specStrength = mix(0.07, 0.14, rubberMask);
    } else if (surfaceId == 1) {
        // 3D Red/White Curbs every 1.8 m
        let stripe = step(0.5, fract(s / 3.6));
        let redCol = vec3<f32>(0.84, 0.16, 0.14);
        let whiteCol = vec3<f32>(0.93, 0.93, 0.92);
        albedo = mix(redCol, whiteCol, stripe);
    } else if (surfaceId == 2) {
        // ConcreteCyanWhite NJ Barrier (3.0 m alternating blocks + dark seam + shaded lower toe)
        let blockPhase = fract(s / 3.0);
        let pairPhase = step(0.5, fract(s / 6.0));
        let cyanCol = vec3<f32>(0.08, 0.72, 0.74);
        let whiteCol = vec3<f32>(0.92, 0.94, 0.96);
        let topFace = smoothstep(0.50, 0.80, u);
        albedo = mix(cyanCol, whiteCol, pairPhase) * mix(0.86, 1.05, topFace);
        let seam = 1.0 - smoothstep(0.02, 0.055, blockPhase);
        albedo = mix(albedo, vec3<f32>(0.15, 0.19, 0.22), seam * 0.72);
    } else if (surfaceId == 3) {
        // Metal guardrail
        albedo = vec3<f32>(0.58, 0.62, 0.66);
        specStrength = 0.45;
    } else if (surfaceId == 4) {
        // Sandy coastal shoulder curb/verge
        let grit = hash21(floor(in.worldPos.xz * 3.0));
        albedo = vec3<f32>(0.74, 0.66, 0.52) * (0.90 + 0.14 * grit);
    } else {
        // Boost Pad (scrolling glowing cyan chevrons -> feeds HDR Bloom!)
        let scrollV = fract(in.uv.y * 3.0 - trackUbo.params.x * 2.8);
        let chevDist = abs((abs(u - 0.5) * 1.4) - scrollV);
        let chev = 1.0 - smoothstep(0.14, 0.24, chevDist);
        albedo = vec3<f32>(0.04, 0.22, 0.30);
        emissive = mix(vec3<f32>(0.08, 0.75, 0.95), vec3<f32>(0.35, 2.20, 2.80), chev);
    }

    let N = normalize(in.worldNormal);
    let sunL = normalize(sceneLighting.lightDir.xyz);
    let solarElev = sceneLighting.lightDir.w;
    let V = normalize(sceneLighting.cameraPos.xyz - in.worldPos);
    let ndotl = max(dot(N, sunL), 0.0);
    let shadow = computeTentPcfShadow(in.worldPos, N, sunL);

    let sunRadiance = evaluateDiurnalSunRadiance(solarElev);
    let ambientScale = evaluateDiurnalAmbientScale(solarElev);
    let ao = in.attrs.w;

    // Diffuse + skyFill matching pbr.wgsl
    let skyFill = vec3<f32>(0.55, 0.72, 0.95) * sceneLighting.styleParams.w * max(0.35 + 0.65 * N.y, 0.25);
    let hemiAmbient = mix(vec3<f32>(0.24, 0.30, 0.38), vec3<f32>(0.42, 0.50, 0.62), N.y * 0.5 + 0.5) * ambientScale;
    let H = normalize(sunL + V);
    let spec = pow(max(dot(N, H), 0.0), 48.0) * specStrength * shadow;

    var color = albedo * ao * (hemiAmbient + sunRadiance * ndotl * shadow + skyFill)
              + sunRadiance * spec + emissive;

    // Configurable horizon haze matching pbr.wgsl
    let horizonDist = length(in.worldPos - sceneLighting.cameraPos.xyz);
    let fogStart = sceneLighting.horizonFogColor.w;
    let fogDensity = sceneLighting.horizonFogParams.x;
    let fogMax = sceneLighting.horizonFogParams.y;
    let fogHeightTop = sceneLighting.horizonFogParams.z;
    let heightWeight = select(1.0, smoothstep(fogHeightTop, -2.0, in.worldPos.y), sceneLighting.horizonFogParams.w > 0.5);
    let horizonFog = clamp((1.0 - exp(-max(horizonDist - fogStart, 0.0) * fogDensity)) * heightWeight, 0.0, fogMax);
    let hazeBase = select(sceneLighting.horizonFogColor.rgb, vec3<f32>(0.48, 0.54, 0.62), sceneLighting.weatherParams.x == 1.0);
    color = mix(color, hazeBase * max(ambientScale, vec3<f32>(0.35)), horizonFog);

    return vec4<f32>(color, 1.0);
}
