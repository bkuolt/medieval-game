// Multi-Biome (Beach / Alpine / Canyon) Comic-PBR Terrain Shader with L2 SH, Forward+ Lights, 3-Cascade CSM, IBL & Rain.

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
    cascadeViewProj : array<mat4x4<f32>, 3>,
    cascadeSplits : vec4<f32>,
};

struct TerrainUniforms {
    viewProj : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    params : vec4<f32>, // x = timeSec, y = oceanLevelY, z = biomeId (0=Beach, 1=Alpine, 2=Canyon)
};

@group(0) @binding(0) var<uniform> sceneLighting : SceneLightingUniforms;
@group(0) @binding(1) var envCubemap : texture_cube<f32>;
@group(0) @binding(2) var shadowMap : texture_depth_2d;
@group(0) @binding(3) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> terrainUbo : TerrainUniforms;
@group(1) @binding(1) var envSampler : sampler;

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
    return fract(sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453123);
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

fn fbm2D(p : vec2<f32>) -> f32 {
    var val = 0.0;
    var amp = 0.5;
    var pos = p;
    for (var i = 0; i < 4; i = i + 1) {
        val += amp * valueNoise(pos);
        pos = pos * 2.03 + vec2<f32>(13.7, 29.3);
        amp *= 0.5;
    }
    return val;
}

fn applySpecularAA(N : vec3<f32>, baseRoughness : f32) -> f32 {
    let dNdx = dpdx(N);
    let dNdy = dpdy(N);
    let variance = min(0.5 * (dot(dNdx, dNdx) + dot(dNdy, dNdy)), 0.18);
    return sqrt(clamp(baseRoughness * baseRoughness + variance, 0.0016, 1.0));
}

fn rotateY(v : vec3<f32>, angle : f32) -> vec3<f32> {
    let c = cos(angle);
    let s = sin(angle);
    return vec3<f32>(c * v.x + s * v.z, v.y, -s * v.x + c * v.z);
}

fn evaluateSHIrradiance(n : vec3<f32>) -> vec3<f32> {
    var irr = sceneLighting.shIrradiance[0].xyz * 0.886227
            + sceneLighting.shIrradiance[1].xyz * (1.023327 * n.y)
            + sceneLighting.shIrradiance[2].xyz * (1.023327 * n.z)
            + sceneLighting.shIrradiance[3].xyz * (1.023327 * n.x)
            + sceneLighting.shIrradiance[4].xyz * (0.858086 * n.x * n.y)
            + sceneLighting.shIrradiance[5].xyz * (0.858086 * n.y * n.z)
            + sceneLighting.shIrradiance[6].xyz * (0.247708 * (3.0 * n.z * n.z - 1.0))
            + sceneLighting.shIrradiance[7].xyz * (0.858086 * n.x * n.z)
            + sceneLighting.shIrradiance[8].xyz * (0.429043 * (n.x * n.x - n.y * n.y));
    return max(irr, vec3<f32>(0.0));
}

fn getClusterLightMask(fragCoord : vec4<f32>, worldPos : vec3<f32>) -> u32 {
    if (sceneLighting.envParams.z < 0.5) {
        return 0xFFFFFFFFu;
    }
    let vpW = max(sceneLighting.gridParams.x, 1.0);
    let vpH = max(sceneLighting.gridParams.y, 1.0);
    let zNear = max(sceneLighting.gridParams.z, 0.05);
    let zFar = max(sceneLighting.gridParams.w, zNear + 1.0);

    let tileX = clamp(u32((fragCoord.x / vpW) * 16.0), 0u, 15u);
    let tileY = clamp(u32((fragCoord.y / vpH) * 8.0), 0u, 7u);

    let viewPos = sceneLighting.viewMatrix * vec4<f32>(worldPos, 1.0);
    let viewZ = max(-viewPos.z, zNear);
    let logRatio = log(viewZ / zNear) / max(log(zFar / zNear), 1e-4);
    let sliceZ = clamp(u32(clamp(logRatio, 0.0, 0.9999) * 8.0), 0u, 7u);

    let clusterIdx = (sliceZ * 8u + tileY) * 16u + tileX;
    let vecIdx = clusterIdx >> 2u;
    let compIdx = clusterIdx & 3u;
    let maskVec = sceneLighting.clusterMasks[vecIdx];
    if (compIdx == 0u) { return maskVec.x; }
    if (compIdx == 1u) { return maskVec.y; }
    if (compIdx == 2u) { return maskVec.z; }
    return maskVec.w;
}

fn calculateRainRipples(pos : vec2<f32>, time : f32) -> vec3<f32> {
    let uvCoord = pos * 9.0;
    let iuv = floor(uvCoord);
    let fuv = fract(uvCoord);
    var rippleVec = vec2<f32>(0.0);
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            let g = vec2<f32>(f32(x), f32(y));
            let h = hash21(iuv + g);
            let t = fract(time * 2.1 + h);
            let center = g + vec2<f32>(0.5) + vec2<f32>(sin(h * 6.28), cos(h * 6.28)) * 0.25;
            let d = length(fuv - center);
            let wave = sin(d * 22.0 - t * 13.0) * exp(-d * 4.5) * (1.0 - t);
            let dir = normalize(fuv - center + vec2<f32>(1e-4));
            rippleVec += dir * wave * 0.4;
        }
    }
    return normalize(vec3<f32>(rippleVec, 1.0));
}

fn calculateRainPuddleMask(worldPos : vec3<f32>, normalY : f32, intensity : f32) -> f32 {
    let upwardMask = smoothstep(0.62, 0.88, normalY);
    if (upwardMask <= 0.001 || intensity <= 0.001) {
        return 0.0;
    }
    let puddleNoise = fbm2D(worldPos.xz * 0.12);
    let threshold = mix(0.74, 0.38, clamp(intensity, 0.0, 1.5) * 0.66);
    return upwardMask * smoothstep(threshold, threshold + 0.16, puddleNoise);
}

fn evaluateDiurnalSunRadiance(solarElev : f32) -> vec3<f32> {
    let noonSun = vec3<f32>(1.0, 0.98, 0.95) * 1.45;
    let goldenSun = vec3<f32>(1.0, 0.52, 0.22) * 1.35;
    let nightMoon = vec3<f32>(0.24, 0.40, 0.72) * 0.30;
    if (solarElev >= 0.30) {
        return mix(goldenSun, noonSun, clamp((solarElev - 0.30) / 0.50, 0.0, 1.0));
    } else if (solarElev >= -0.10) {
        return mix(nightMoon, goldenSun, clamp((solarElev + 0.10) / 0.40, 0.0, 1.0));
    }
    return nightMoon;
}

fn evaluateDiurnalAmbientScale(solarElev : f32) -> vec3<f32> {
    let dayScale = vec3<f32>(1.0, 1.0, 1.0);
    let duskScale = vec3<f32>(0.84, 0.62, 0.54);
    let nightScale = vec3<f32>(0.18, 0.24, 0.42);
    if (solarElev >= 0.25) {
        return mix(duskScale, dayScale, clamp((solarElev - 0.25) / 0.55, 0.0, 1.0));
    } else if (solarElev >= -0.15) {
        return mix(nightScale, duskScale, clamp((solarElev + 0.15) / 0.40, 0.0, 1.0));
    }
    return nightScale;
}

fn computePCFShadow(worldPos : vec3<f32>, N : vec3<f32>, L : vec3<f32>, fragCoord : vec2<f32>) -> f32 {
    let shadowBias = max(sceneLighting.renderParams.y, 0.00055);
    let NdotL = max(dot(N, L), 0.0);
    let normalOffset = N * clamp(shadowBias * 5.0, 0.004, 0.035) * (1.0 - NdotL);
    let offsetPos = worldPos + normalOffset;
    var lightClip = terrainUbo.lightViewProj * vec4<f32>(offsetPos, 1.0);
    var atlasOffset = vec2<f32>(0.0, 0.0);
    var atlasScale = 1.0;

    if (sceneLighting.cascadeSplits.w > 1.5) {
        let camDist = length(worldPos - sceneLighting.cameraPos.xyz);
        if (camDist < sceneLighting.cascadeSplits.x) {
            lightClip = sceneLighting.cascadeViewProj[0] * vec4<f32>(offsetPos, 1.0);
            atlasOffset = vec2<f32>(0.0, 0.0);
        } else if (camDist < sceneLighting.cascadeSplits.y) {
            lightClip = sceneLighting.cascadeViewProj[1] * vec4<f32>(offsetPos, 1.0);
            atlasOffset = vec2<f32>(0.5, 0.0);
        } else {
            lightClip = sceneLighting.cascadeViewProj[2] * vec4<f32>(offsetPos, 1.0);
            atlasOffset = vec2<f32>(0.0, 0.5);
        }
        atlasScale = 0.5;
    }

    if (abs(lightClip.w) < 1e-6) {
        return 1.0;
    }
    let projCoords = lightClip.xyz / lightClip.w;
    let rawUv = vec2<f32>(projCoords.x * 0.5 + 0.5, 0.5 - projCoords.y * 0.5);
    if (rawUv.x < 0.0 || rawUv.x > 1.0 || rawUv.y < 0.0 || rawUv.y > 1.0 || projCoords.z < 0.0 || projCoords.z > 1.0) {
        return 1.0;
    }
    let uv = atlasOffset + rawUv * atlasScale;
    let slopeBias = max(shadowBias * (1.0 - NdotL), shadowBias * 0.35);
    let compareDepth = projCoords.z - slopeBias;
    let texelSize = 1.0 / 2048.0;

    let ign = fract(52.9829189 * fract(dot(fragCoord, vec2<f32>(0.06711056, 0.00583715))));
    let rotAng = ign * 6.2831853;
    let c = cos(rotAng);
    let s = sin(rotAng);
    let rotMat = mat2x2<f32>(vec2<f32>(c, -s), vec2<f32>(s, c));
    let filterRadius = texelSize * 2.15;

    let poisson12 = array<vec2<f32>, 12>(
        vec2<f32>(-0.326212, -0.405810), vec2<f32>(-0.840144, -0.073580),
        vec2<f32>(-0.695914,  0.457137), vec2<f32>(-0.203345,  0.620716),
        vec2<f32>( 0.962340, -0.194983), vec2<f32>( 0.473434, -0.480026),
        vec2<f32>( 0.519456,  0.767022), vec2<f32>( 0.185461, -0.893124),
        vec2<f32>( 0.507431,  0.064425), vec2<f32>( 0.896420,  0.412458),
        vec2<f32>(-0.321940, -0.932615), vec2<f32>(-0.791559, -0.597710)
    );
    var shadow = 0.0;
    for (var i = 0; i < 12; i = i + 1) {
        let offset = (rotMat * poisson12[i]) * filterRadius;
        shadow += textureSampleCompareLevel(shadowMap, shadowSampler, uv + offset, compareDepth);
    }
    shadow *= (1.0 / 12.0);
    let edgeDist = min(min(rawUv.x, 1.0 - rawUv.x), min(rawUv.y, 1.0 - rawUv.y));
    let borderFade = smoothstep(0.0, 0.04, edgeDist);
    return mix(1.0, shadow, borderFade);
}

@fragment
fn fs_terrain(in : TerrainVsOut) -> @location(0) vec4<f32> {
    let nSmooth = normalize(in.worldNormal);
    let biomeId = i32(floor(terrainUbo.params.z + 0.5));
    let sandW = in.zones.x;
    let cliffW = in.zones.y;
    let grassW = in.zones.z;
    let shoreY = in.zones.w;
    let camDist = length(in.worldPos - sceneLighting.cameraPos.xyz);

    var N = nSmooth;
    let macroNoise = valueNoise(in.worldPos.xz * 0.032);
    let microRollOff = 1.0 - smoothstep(24.0, 95.0, camDist);
    let microNoise = valueNoise(in.worldPos.xz * 0.28);

    var albedo = vec3<f32>(0.5, 0.5, 0.5);
    var baseRoughness = 0.84;
    var wetSandMask = 0.0;

    if (biomeId == 1) {
        // ALPINE: two-tone vibrant alpine meadows + triplanar granite rock + snow above 38 m
        let meadowA = vec3<f32>(0.16, 0.42, 0.14);
        let meadowB = vec3<f32>(0.26, 0.50, 0.18);
        let meadowCol = mix(meadowA, meadowB, macroNoise * 0.75 + microNoise * 0.25 * microRollOff);

        let graniteNoise = valueNoise(in.worldPos.xy * 0.14) * 0.5 + valueNoise(in.worldPos.zy * 0.14) * 0.5;
        let graniteCol = mix(vec3<f32>(0.24, 0.27, 0.32), vec3<f32>(0.46, 0.50, 0.56), graniteNoise);

        let snowMask = smoothstep(32.0, 44.0, in.worldPos.y + (macroNoise - 0.5) * 8.0) * smoothstep(0.45, 0.78, N.y);
        let snowCol = vec3<f32>(0.88, 0.93, 0.98);

        let rockW = smoothstep(0.18, 0.44, 1.0 - N.y);
        albedo = mix(meadowCol, graniteCol, rockW);
        albedo = mix(albedo, snowCol, snowMask);
        baseRoughness = mix(0.84, 0.42, snowMask);
    } else if (biomeId == 2) {
        // CANYON: warm desert sand + red (#B84E2C) / ochre (#E0864B) terraced sandstone strata
        let desertSand = vec3<f32>(0.72, 0.48, 0.30) * (0.94 + 0.08 * microNoise * microRollOff);
        let strata = sin(in.worldPos.y * 0.95 + macroNoise * 3.0) * 0.5 + 0.5;
        let redRock = vec3<f32>(0.48, 0.13, 0.06);   // linear approx of #B84E2C
        let ochreRock = vec3<f32>(0.74, 0.31, 0.11); // linear approx of #E0864B
        let canyonRock = mix(redRock, ochreRock, 0.30 + 0.55 * strata + 0.15 * microNoise * microRollOff);
        let cliffBlend = clamp(cliffW + smoothstep(5.0, 12.0, in.worldPos.y) * 0.65, 0.0, 1.0);
        albedo = mix(desertSand, canyonRock, cliffBlend);
        baseRoughness = 0.86;
    } else if (biomeId == 3) {
        // CITY: concrete harbor seawall, urban asphalt plaza & green boulevard parks
        let plazaNoise = valueNoise(in.worldPos.xz * 0.09);
        let parkMask = smoothstep(0.60, 0.72, macroNoise);
        let asphaltCol = vec3<f32>(0.15, 0.16, 0.19) * (0.92 + 0.12 * plazaNoise);
        let parkCol = vec3<f32>(0.16, 0.39, 0.15) * (0.90 + 0.16 * microNoise * microRollOff);
        let quayWall = vec3<f32>(0.42, 0.44, 0.47) * (0.88 + 0.18 * sin(in.worldPos.y * 1.4));
        let topCol = mix(asphaltCol, parkCol, parkMask);
        albedo = mix(quayWall, topCol, smoothstep(0.55, 0.85, nSmooth.y));
        baseRoughness = mix(0.84, 0.68, smoothstep(0.55, 0.85, nSmooth.y));
    } else {
        // BEACH: clean golden sand ripples + pulsing swash zone + stratified ochre cliffs + sunny grass
        let ripple = sin(in.worldPos.x * 1.1 + in.worldPos.z * 0.45 + macroNoise * 3.0) * 0.5 + 0.5;
        let drySand = vec3<f32>(0.72, 0.58, 0.37) * (0.94 + 0.06 * ripple * microRollOff + 0.05 * microNoise * microRollOff);
        let wetSand = vec3<f32>(0.36, 0.28, 0.18) * (0.95 + 0.05 * microNoise * microRollOff);
        let swashWave = sin(terrainUbo.params.x * 1.15 - in.worldPos.z * 0.06) * 0.55;
        wetSandMask = (1.0 - smoothstep(-0.30, 1.15 + swashWave, shoreY)) * sandW;
        let sandCol = mix(drySand, wetSand, wetSandMask);

        let strata = sin(in.worldPos.y * 1.35 + macroNoise * 2.8) * 0.5 + 0.5;
        let cliffLight = vec3<f32>(0.56, 0.36, 0.21);
        let cliffDark = vec3<f32>(0.35, 0.21, 0.12);
        let cliffCol = mix(cliffDark, cliffLight, 0.35 + 0.50 * strata + 0.15 * microNoise * microRollOff);

        let grassA = vec3<f32>(0.15, 0.38, 0.11);
        let grassB = vec3<f32>(0.25, 0.46, 0.16);
        let grassCol = mix(grassA, grassB, macroNoise * 0.72 + microNoise * 0.28 * microRollOff);

        let totalW = max(sandW + cliffW + grassW, 0.001);
        albedo = (sandCol * sandW + cliffCol * cliffW + grassCol * grassW) / totalW;
        baseRoughness = mix(0.84, 0.04, wetSandMask);
    }

    // Procedural rock micro-normal perturbation on steep cliff walls
    let steepMask = smoothstep(0.22, 0.58, 1.0 - nSmooth.y) * (1.0 - smoothstep(40.0, 140.0, camDist));
    if (steepMask > 0.02) {
        let hA = valueNoise(in.worldPos.xy * 0.42 + in.worldPos.zy * 0.31);
        let hB = valueNoise(in.worldPos.xy * 0.42 + vec2<f32>(0.18, 0.0) + in.worldPos.zy * 0.31);
        let hC = valueNoise(in.worldPos.xy * 0.42 + vec2<f32>(0.0, 0.18) + in.worldPos.zy * 0.31);
        N = normalize(N + vec3<f32>(hA - hB, hA - hC, (hB - hC) * 0.5) * (0.45 * steepMask));
    }

    // Rain storm puddles & ripples
    let rainIntensity = select(0.0, clamp(sceneLighting.weatherParams.y, 0.0, 1.5), sceneLighting.weatherParams.x == 1.0);
    var puddleMask = 0.0;
    if (rainIntensity > 0.01) {
        puddleMask = calculateRainPuddleMask(in.worldPos, N.y, rainIntensity);
        albedo *= mix(1.0, 0.68, clamp(rainIntensity * 0.6, 0.0, 0.6) + puddleMask * 0.3);
        baseRoughness = mix(baseRoughness, 0.24, clamp(rainIntensity * 0.7, 0.0, 0.7));
        baseRoughness = mix(baseRoughness, 0.035, puddleMask);
        if (puddleMask > 0.05) {
            let rippleN = calculateRainRipples(in.worldPos.xz, sceneLighting.weatherParams.w);
            let worldRipple = normalize(vec3<f32>(rippleN.x * 0.20, 1.0, rippleN.y * 0.20));
            N = normalize(mix(N, worldRipple, puddleMask * 0.6));
        }
    }

    let effRoughness = applySpecularAA(N, baseRoughness);
    let sunL = normalize(sceneLighting.lightDir.xyz);
    let solarElev = sceneLighting.lightDir.w;
    let V = normalize(sceneLighting.cameraPos.xyz - in.worldPos);
    let NdotV = max(dot(N, V), 0.001);
    let NdotL = max(dot(N, sunL), 0.0);
    let shadow = computePCFShadow(in.worldPos, N, sunL, in.clipPos.xy);

    let sunRadiance = evaluateDiurnalSunRadiance(solarElev);
    let ambientScale = evaluateDiurnalAmbientScale(solarElev);

    // L2 SH Irradiance
    let rotN = rotateY(N, sceneLighting.envParams.x);
    let shDiffuse = evaluateSHIrradiance(rotN) * ambientScale;

    // Fresnel Cubemap Reflection (wet sand & rain puddles)
    let F0 = vec3<f32>(0.04);
    let F_env = F0 + (max(vec3<f32>(1.0 - effRoughness), F0) - F0) * pow(clamp(1.0 - NdotV, 0.0, 1.0), 5.0);
    let R = rotateY(reflect(-V, N), sceneLighting.envParams.x);
    let maxMip = max(sceneLighting.renderParams.x - 1.0, 1.0);
    let envRefl = textureSampleLevel(envCubemap, envSampler, R, effRoughness * min(maxMip, 6.5)).rgb * ambientScale;
    let reflWeight = max(wetSandMask, puddleMask);

    let H = normalize(sunL + V);
    let shininess = mix(14.0, 220.0, pow(1.0 - effRoughness, 2.0));
    let sunSpec = pow(max(dot(N, H), 0.0), shininess) * mix(0.03, 0.72, 1.0 - effRoughness) * shadow;

    // Clustered Forward+ Punctual Lights
    var punctualLo = vec3<f32>(0.0);
    let lightCount = min(u32(sceneLighting.envParams.y), 32u);
    let clusterMask = getClusterLightMask(in.clipPos, in.worldPos);
    for (var li : u32 = 0u; li < lightCount; li = li + 1u) {
        if ((clusterMask & (1u << li)) == 0u) {
            continue;
        }
        let lt = sceneLighting.lights[li];
        let lType = lt.posOrDir.w;
        if (lType < 0.5) {
            continue;
        }
        let toL = lt.posOrDir.xyz - in.worldPos;
        let distSq = max(dot(toL, toL), 0.01);
        let dist = sqrt(distSq);
        let range = lt.colorInt.w;
        if (range > 0.0 && dist > range) {
            continue;
        }
        let L = toL / dist;
        var atten = 1.0 / (1.0 + distSq * 0.08);
        if (range > 0.0) {
            let ratio = dist / range;
            let fall = clamp(1.0 - ratio * ratio * ratio * ratio, 0.0, 1.0);
            atten *= fall * fall;
        }
        if (lType > 1.5) {
            let cd = dot(normalize(lt.spotParams.xyz), -L);
            let sa = sceneLighting.spotAngles[li];
            let spotAtten = clamp(cd * sa.x + sa.y, 0.0, 1.0);
            atten *= spotAtten * spotAtten;
        }
        let ndl = max(dot(N, L), 0.0);
        if (ndl > 0.0 && atten > 0.0005) {
            punctualLo += albedo * (1.0 / 3.14159265) * ndl * lt.colorInt.xyz * atten;
        }
    }

    let skyFill = vec3<f32>(0.52, 0.72, 0.98) * sceneLighting.styleParams.w * max(0.35 + 0.65 * N.y, 0.25);
    let rimTerm = pow(1.0 - NdotV, 3.6) * sceneLighting.styleParams.y * 0.22 * max(N.y, 0.0);

    var color = albedo * (shDiffuse * 0.58 + sunRadiance * NdotL * shadow + skyFill)
              + envRefl * F_env * (0.12 + 0.88 * reflWeight)
              + sunRadiance * sunSpec
              + punctualLo
              + vec3<f32>(0.72, 0.86, 1.0) * rimTerm * ambientScale;

    // Horizon fog
    let fogStart = sceneLighting.horizonFogColor.w;
    let fogDensity = sceneLighting.horizonFogParams.x;
    let fogMax = sceneLighting.horizonFogParams.y;
    let fogHeightTop = sceneLighting.horizonFogParams.z;
    let heightWeight = select(1.0, smoothstep(fogHeightTop, -2.0, in.worldPos.y), sceneLighting.horizonFogParams.w > 0.5);
    let horizonFog = clamp((1.0 - exp(-max(camDist - fogStart, 0.0) * fogDensity)) * heightWeight, 0.0, fogMax);
    let hazeBase = select(sceneLighting.horizonFogColor.rgb, vec3<f32>(0.42, 0.48, 0.58), sceneLighting.weatherParams.x == 1.0);
    color = mix(color, hazeBase * max(ambientScale, vec3<f32>(0.22)), horizonFog);

    return vec4<f32>(color, 1.0);
}
