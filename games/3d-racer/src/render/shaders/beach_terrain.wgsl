// Procedural coastal beach, grass, and faceted ochre cliff terrain shader (WGSL + SPIR-V).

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

struct TerrainUniforms {
    viewProj : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    params : vec4<f32>, // x = timeSec, y = oceanLevelY
};

@group(0) @binding(0) var<uniform> sceneLighting : SceneLightingUniforms;
@group(0) @binding(2) var shadowMap : texture_depth_2d;
@group(0) @binding(3) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> terrainUbo : TerrainUniforms;

struct TerrainVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) zones : vec4<f32>, // x = sandWeight, y = cliffWeight, z = grassWeight, w = shoreSignedY
};

struct TerrainVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) worldNormal : vec3<f32>,
    @location(2) zones : vec4<f32>,
};

@vertex
fn vs_terrain(in : TerrainVertexInput) -> TerrainVsOut {
    var out : TerrainVsOut;
    out.clipPos = terrainUbo.viewProj * vec4<f32>(in.position, 1.0);
    out.worldPos = in.position;
    out.worldNormal = normalize(in.normal);
    out.zones = in.zones;
    return out;
}

fn hash21(p : vec2<f32>) -> f32 {
    let h = sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453123;
    return fract(h);
}

fn valueNoise(p : vec2<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    let a = hash21(i);
    let b = hash21(i + vec2<f32>(1.0, 0.0));
    let c = hash21(i + vec2<f32>(0.0, 1.0));
    let d = hash21(i + vec2<f32>(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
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
    let normalOffset = normal * (0.04 + 0.09 * (1.0 - ndotl));
    let sClip = terrainUbo.lightViewProj * vec4<f32>(worldPos + normalOffset, 1.0);
    if (abs(sClip.w) < 1e-6) {
        return 1.0;
    }
    let sNdc = sClip.xyz / sClip.w;
    let sUv = vec2<f32>(sNdc.x * 0.5 + 0.5, 0.5 - sNdc.y * 0.5);
    if (sUv.x < 0.0 || sUv.x > 1.0 || sUv.y < 0.0 || sUv.y > 1.0 || sNdc.z < 0.0 || sNdc.z > 1.0) {
        return 1.0;
    }
    let texel = 1.0 / 2048.0;
    let bias = 0.00055 + 0.0011 * (1.0 - ndotl);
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
    let edgeFade = smoothstep(0.0, 0.04, edgeDist);
    return mix(1.0, sum / 16.0, edgeFade);
}

@fragment
fn fs_terrain(in : TerrainVsOut) -> @location(0) vec4<f32> {
    let nSmooth = normalize(in.worldNormal);
    let dpdxPos = dpdx(in.worldPos);
    let dpdyPos = dpdy(in.worldPos);
    var nFlat = cross(dpdxPos, dpdyPos);
    let nFlatLen = length(nFlat);
    if (nFlatLen > 1e-6) {
        nFlat = nFlat / nFlatLen;
        if (dot(nFlat, nSmooth) < 0.0) {
            nFlat = -nFlat;
        }
    } else {
        nFlat = nSmooth;
    }

    let sandW = in.zones.x;
    let cliffW = in.zones.y;
    let grassW = in.zones.z;
    let shoreY = in.zones.w;

    // Faceted rock look on ochre cliffs matching stylized postcard art
    let N = normalize(mix(nSmooth, nFlat, 0.72 * cliffW));

    let macroNoise = valueNoise(in.worldPos.xz * 0.035);
    let microNoise = valueNoise(in.worldPos.xz * 0.35);

    // 1. Dry golden beach sand + wet shoreline band (linear PBR albedo values)
    let drySand = vec3<f32>(0.68, 0.54, 0.34) * (0.93 + 0.12 * microNoise);
    let wetSand = vec3<f32>(0.38, 0.30, 0.19) * (0.94 + 0.08 * microNoise);
    let wetMask = 1.0 - smoothstep(-0.25, 0.55, shoreY);
    let sandCol = mix(drySand, wetSand, wetMask);

    // 2. Faceted ochre sandstone cliffs with strata bands (linear PBR albedo)
    let strata = sin(in.worldPos.y * 1.45 + macroNoise * 2.8) * 0.5 + 0.5;
    let cliffLight = vec3<f32>(0.54, 0.35, 0.20);
    let cliffDark = vec3<f32>(0.34, 0.21, 0.12);
    let cliffCol = mix(cliffDark, cliffLight, 0.35 + 0.50 * strata + 0.15 * microNoise);

    // 3. Sunny coastal grass
    let grassA = vec3<f32>(0.15, 0.36, 0.11);
    let grassB = vec3<f32>(0.24, 0.44, 0.15);
    let grassCol = mix(grassA, grassB, macroNoise * 0.7 + microNoise * 0.3);

    let totalW = max(sandW + cliffW + grassW, 0.001);
    let albedo = (sandCol * sandW + cliffCol * cliffW + grassCol * grassW) / totalW;

    let sunL = normalize(sceneLighting.lightDir.xyz);
    let solarElev = sceneLighting.lightDir.w;
    let V = normalize(sceneLighting.cameraPos.xyz - in.worldPos);
    let ndotl = max(dot(N, sunL), 0.0);
    let shadow = computeTentPcfShadow(in.worldPos, N, sunL);

    let sunRadiance = evaluateDiurnalSunRadiance(solarElev);
    let ambientScale = evaluateDiurnalAmbientScale(solarElev);

    let skyFill = vec3<f32>(0.55, 0.72, 0.95) * sceneLighting.styleParams.w * max(0.35 + 0.65 * N.y, 0.25);
    let hemiAmbient = mix(vec3<f32>(0.26, 0.32, 0.40), vec3<f32>(0.44, 0.52, 0.64), N.y * 0.5 + 0.5) * ambientScale;

    let H = normalize(sunL + V);
    let specStrength = mix(0.03, 0.26, wetMask * sandW);
    let spec = pow(max(dot(N, H), 0.0), 42.0) * specStrength * shadow;

    var color = albedo * (hemiAmbient + sunRadiance * ndotl * shadow + skyFill) + sunRadiance * spec;

    // Matching configurable horizon fog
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
