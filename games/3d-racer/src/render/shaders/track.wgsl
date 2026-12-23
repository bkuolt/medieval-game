// High-Poly Comic-PBR Zero-Aliasing Track Shader for 3D Arcade Racer (WGSL + SPIR-V, self-contained).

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

struct TrackUniforms {
    viewProj : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    params : vec4<f32>, // x = timeSec, y = trackWidthM, z = isNight
};

@group(0) @binding(0) var<uniform> sceneLighting : SceneLightingUniforms;
@group(0) @binding(1) var envCubemap : texture_cube<f32>;
@group(0) @binding(2) var shadowMap : texture_depth_2d;
@group(0) @binding(3) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> trackUbo : TrackUniforms;
@group(1) @binding(1) var envSampler : sampler;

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
    return fract(sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453123);
}

fn valueNoise2D(p : vec2<f32>) -> f32 {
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
        val += amp * valueNoise2D(pos);
        pos = pos * 2.03 + vec2<f32>(13.7, 29.3);
        amp *= 0.5;
    }
    return val;
}

fn aaStripe(coord : f32, period : f32) -> f32 {
    let x = coord / period;
    let w = max(fwidth(x), 0.001);
    let p = fract(x);
    let edge0 = smoothstep(0.5 - w, 0.5 + w, p);
    let edge1 = smoothstep(1.0 - w, 1.0, p) + (1.0 - smoothstep(0.0, w, p));
    let raw = clamp(edge0 - edge1 * 0.5, 0.0, 1.0);
    // Fade gracefully to 0.5 average when sub-pixel frequency exceeds Nyquist
    return mix(raw, 0.5, smoothstep(0.25, 0.75, w));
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
    let uvCoord = pos * 10.0;
    let iuv = floor(uvCoord);
    let fuv = fract(uvCoord);
    var rippleVec = vec2<f32>(0.0);
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            let g = vec2<f32>(f32(x), f32(y));
            let h = hash21(iuv + g);
            let t = fract(time * 2.2 + h);
            let center = g + vec2<f32>(0.5) + vec2<f32>(sin(h * 6.28), cos(h * 6.28)) * 0.25;
            let d = length(fuv - center);
            let wave = sin(d * 24.0 - t * 14.0) * exp(-d * 4.5) * (1.0 - t);
            let dir = normalize(fuv - center + vec2<f32>(1e-4));
            rippleVec += dir * wave * 0.45;
        }
    }
    return normalize(vec3<f32>(rippleVec, 1.0));
}

fn calculateRainPuddleMask(worldPos : vec3<f32>, normalY : f32, intensity : f32) -> f32 {
    let upwardMask = smoothstep(0.55, 0.85, normalY);
    if (upwardMask <= 0.001 || intensity <= 0.001) {
        return 0.0;
    }
    let puddleNoise = fbm2D(worldPos.xz * 0.14);
    let threshold = mix(0.72, 0.36, clamp(intensity, 0.0, 1.5) * 0.66);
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
    let shadowBias = max(sceneLighting.renderParams.y, 0.0005);
    let NdotL = max(dot(N, L), 0.0);
    let normalOffset = N * clamp(shadowBias * 4.0, 0.003, 0.025) * (1.0 - NdotL);
    let offsetPos = worldPos + normalOffset;
    var lightClip = trackUbo.lightViewProj * vec4<f32>(offsetPos, 1.0);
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
fn fs_track(in : TrackVsOut) -> @location(0) vec4<f32> {
    let surfaceId = i32(floor(in.attrs.x + 0.5));
    let u = in.uv.x;
    let s = in.uv.y;
    let fwU = max(fwidth(u), 0.0012);
    let fwS = max(fwidth(s), 0.008);
    let camDist = length(in.worldPos - sceneLighting.cameraPos.xyz);

    var albedo = vec3<f32>(0.18, 0.19, 0.21);
    var baseRoughness = 0.72;
    var metallic = 0.0;
    var emissive = vec3<f32>(0.0);

    if (surfaceId == 0) {
        // Dark anthracite photorealistic asphalt with 2-scale aggregate grain + longitudinal tar seam
        let grainRollOff = 1.0 - smoothstep(16.0, 58.0, camDist);
        let aggMacro = fbm2D(in.worldPos.xz * 3.8);
        let aggMicro = valueNoise2D(in.worldPos.xz * 26.0);
        let macroTone = valueNoise2D(vec2<f32>(u * 4.5, s * 0.08));
        albedo = vec3<f32>(0.072, 0.075, 0.081) *
                 (0.90 + 0.12 * (aggMacro - 0.5) + 0.10 * (aggMicro - 0.5) * grainRollOff + 0.08 * macroTone);

        // Subtle longitudinal tar joint near road centerline
        let tarWobble = sin(s * 0.35) * 0.0025;
        let tarSeam = 1.0 - smoothstep(0.004, 0.009, abs(u - 0.5 + tarWobble));
        albedo = mix(albedo, vec3<f32>(0.025, 0.026, 0.028), tarSeam * 0.55);

        // Ideal racing line + braking zone rubber build-up before corners
        let idealU = 0.5 - clamp(in.attrs.y * 8.5, -0.34, 0.34);
        let curveWeight = smoothstep(0.005, 0.014, abs(in.attrs.y));
        let lineDist = abs(u - idealU);
        let rubberMask = (1.0 - smoothstep(0.05, 0.22, lineDist)) * (0.28 + 0.62 * curveWeight);
        albedo = mix(albedo, vec3<f32>(0.036, 0.038, 0.042), rubberMask);

        let leftEdge = 1.0 - smoothstep(0.022 - fwU, 0.022 + fwU, abs(u - 0.032));
        let rightEdge = 1.0 - smoothstep(0.022 - fwU, 0.022 + fwU, abs(u - 0.968));
        let centerU = 1.0 - smoothstep(0.010 - fwU, 0.010 + fwU, abs(u - 0.5));
        let dashPhase = fract(s / 9.0);
        let centerDash = (1.0 - smoothstep(0.42 - fwS * 0.05, 0.42 + fwS * 0.05, dashPhase)) *
                         smoothstep(0.0, 0.04, dashPhase);
        let paintWear = 0.62 + 0.26 * valueNoise2D(vec2<f32>(u * 18.0, s * 0.55));
        let paintMask = clamp(leftEdge + rightEdge + centerU * centerDash, 0.0, 1.0) * paintWear;
        albedo = mix(albedo, vec3<f32>(0.84, 0.85, 0.86), paintMask);

        // Reflective road cat's-eyes every 12 m along edge lanes
        let studPhase = abs(fract(s / 12.0) - 0.5);
        let studU = min(abs(u - 0.055), abs(u - 0.945));
        let studMask = (1.0 - smoothstep(0.008, 0.022, studPhase)) * (1.0 - smoothstep(0.008, 0.018, studU));
        if (studMask > 0.01) {
            metallic = max(metallic, studMask * 0.9);
            if (trackUbo.params.z > 0.5) {
                let studCol = select(vec3<f32>(0.15, 2.2, 2.6), vec3<f32>(2.4, 1.25, 0.18), abs(in.attrs.y) > 0.008);
                emissive += studCol * studMask;
            }
        }

        // Anti-aliased Start/Finish Checkerboard across s in [10.0, 14.0]
        if (s > 9.5 && s < 14.5) {
            let inBand = smoothstep(9.9, 10.1, s) * (1.0 - smoothstep(13.9, 14.1, s));
            let chkU = aaStripe(u * 16.0, 2.0);
            let chkS = aaStripe(s, 2.0);
            let chk = abs(chkU - chkS);
            let chkCol = mix(vec3<f32>(0.08, 0.09, 0.11), vec3<f32>(0.95, 0.96, 0.98), chk);
            albedo = mix(albedo, chkCol, inBand * 0.92);
        }

        baseRoughness = mix(mix(0.80, 0.56, rubberMask), 0.52, paintMask);
    } else if (surfaceId == 1) {
        // Desaturated weathered concrete curbs with tire scuffs & 1.8 m joints
        let stripe = aaStripe(s, 3.6);
        let redCol = vec3<f32>(0.54, 0.11, 0.10);
        let whiteCol = vec3<f32>(0.68, 0.67, 0.64);
        let curbWeather = 0.88 + 0.16 * valueNoise2D(vec2<f32>(u * 12.0, s * 0.8));
        let curbJoint = 1.0 - smoothstep(0.015, 0.035, fract(s / 1.8));
        let scuff = smoothstep(0.65, 0.90, valueNoise2D(vec2<f32>(u * 6.0, s * 0.35))) * 0.25;
        albedo = mix(redCol, whiteCol, stripe) * curbWeather * (1.0 - scuff);
        albedo = mix(albedo, vec3<f32>(0.10, 0.10, 0.11), curbJoint * 0.55);
        baseRoughness = 0.68;
    } else if (surfaceId == 2) {
        // Weathered cast-in-place NJ Concrete Barrier (no toy cyan!)
        let blockPhase = fract(s / 3.0);
        let macroTone = valueNoise2D(vec2<f32>(s * 0.28, u * 4.2));
        let microGrit = valueNoise2D(vec2<f32>(s * 2.4, u * 18.0));
        var concCol = mix(vec3<f32>(0.30, 0.31, 0.32), vec3<f32>(0.40, 0.41, 0.42), macroTone);
        concCol *= (0.94 + 0.10 * microGrit);
        // Dark splash/grime plinth at bottom (u < 0.25)
        let plinthDirt = 1.0 - smoothstep(0.04, 0.25, u);
        concCol = mix(concCol, vec3<f32>(0.13, 0.13, 0.12), plinthDirt * 0.65);
        // Black rubber tire-rubbing scuffs along mid band (u in [0.25, 0.55])
        let rubBand = smoothstep(0.24, 0.32, u) * (1.0 - smoothstep(0.48, 0.58, u));
        let rubMask = rubBand * smoothstep(0.62, 0.88, valueNoise2D(vec2<f32>(s * 0.55, u * 7.0)));
        concCol = mix(concCol, vec3<f32>(0.06, 0.06, 0.07), rubMask * 0.55);
        // 3 m expansion joints
        let seam = 1.0 - smoothstep(0.012, 0.036, blockPhase);
        albedo = mix(concCol, vec3<f32>(0.08, 0.09, 0.10), seam * 0.72);
        baseRoughness = mix(0.82, 0.68, rubMask);

        // Night-Neon subtle amber/white delineator reflectors along concrete barriers
        if (trackUbo.params.z > 0.5) {
            let catPhase = abs(fract(s / 6.0) - 0.5);
            let catMask = (1.0 - smoothstep(0.02, 0.055, catPhase)) * (1.0 - smoothstep(0.06, 0.13, abs(u - 0.38)));
            let catCol = select(vec3<f32>(1.65, 1.55, 1.35), vec3<f32>(2.10, 0.78, 0.12), abs(in.attrs.y) > 0.008);
            emissive += catCol * catMask;
        }
    } else if (surfaceId == 3) {
        // Galvanized W-beam Armco Guardrail with 4 m support post joints
        let steelNoise = valueNoise2D(vec2<f32>(s * 0.4, u * 6.0));
        let postJoint = 1.0 - smoothstep(0.015, 0.038, abs(fract(s / 4.0) - 0.5));
        albedo = vec3<f32>(0.56, 0.59, 0.62) * (0.90 + 0.14 * steelNoise) * mix(1.0, 0.58, postJoint);
        baseRoughness = 0.34;
        metallic = 0.86;
    } else if (surfaceId == 4) {
        // Clean verge/shoulder
        let grit = valueNoise2D(in.worldPos.xz * 0.45);
        albedo = vec3<f32>(0.74, 0.66, 0.52) * (0.93 + 0.10 * grit);
        baseRoughness = 0.86;
    } else {
        // Boost Pad (scrolling glowing cyan chevrons -> feeds HDR Bloom!)
        let scrollV = fract(in.uv.y * 3.0 - trackUbo.params.x * 2.8);
        let chevDist = abs((abs(u - 0.5) * 1.4) - scrollV);
        let chev = 1.0 - smoothstep(0.14, 0.24, chevDist);
        albedo = vec3<f32>(0.04, 0.22, 0.30);
        baseRoughness = 0.22;
        emissive = mix(vec3<f32>(0.08, 0.78, 0.98), vec3<f32>(0.35, 2.35, 2.95), chev);
    }

    var N = normalize(in.worldNormal);

    // Asphalt micro-normal grain perturbation (+-0.035 faded smoothly with distance)
    if (surfaceId == 0) {
        let microFade = 1.0 - smoothstep(14.0, 48.0, camDist);
        if (microFade > 0.01) {
            let eps = 0.08;
            let h0 = valueNoise2D(in.worldPos.xz * 7.5);
            let hx = valueNoise2D((in.worldPos.xz + vec2<f32>(eps, 0.0)) * 7.5);
            let hz = valueNoise2D((in.worldPos.xz + vec2<f32>(0.0, eps)) * 7.5);
            N = normalize(N + vec3<f32>((h0 - hx), 0.0, (h0 - hz)) * (0.28 * microFade));
        }
    }

    // Rain storm wet puddles & animated raindrop ripples (weatherMode == 1.0)
    let rainIntensity = select(0.0, clamp(sceneLighting.weatherParams.y, 0.0, 1.5), sceneLighting.weatherParams.x == 1.0);
    var puddleMask = 0.0;
    if (rainIntensity > 0.01) {
        puddleMask = calculateRainPuddleMask(in.worldPos, N.y, rainIntensity);
        if (surfaceId == 0) {
            // Swept tire dry-tracks along uv.x ~ 0.34 & 0.66 reduce puddle water film
            let trackDist = min(abs(u - 0.34), abs(u - 0.66));
            let trackClear = 1.0 - smoothstep(0.04, 0.11, trackDist);
            puddleMask *= mix(1.0, 0.45, trackClear);
        }
        let wetFactor = clamp(rainIntensity * 0.85, 0.0, 0.88);
        albedo *= mix(1.0, 0.64, wetFactor * 0.65 + puddleMask * 0.35);
        baseRoughness = mix(baseRoughness, 0.16, wetFactor);
        baseRoughness = mix(baseRoughness, 0.035, puddleMask);
        if (puddleMask > 0.05) {
            let rippleN = calculateRainRipples(in.worldPos.xz, sceneLighting.weatherParams.w);
            let worldRipple = normalize(vec3<f32>(rippleN.x * 0.22, 1.0, rippleN.y * 0.22));
            N = normalize(mix(N, worldRipple, puddleMask * 0.65 * clamp(rainIntensity, 0.0, 1.0)));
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
    let ao = in.attrs.w;

    // L2 Spherical Harmonics diffuse irradiance (synchronized with IBL!)
    let rotN = rotateY(N, sceneLighting.envParams.x);
    let shDiffuse = evaluateSHIrradiance(rotN) * ambientScale;

    // Environment cubemap Fresnel reflection (for puddles, wet asphalt, guardrails)
    let F0 = mix(vec3<f32>(0.04), albedo, metallic);
    let F_env = F0 + (max(vec3<f32>(1.0 - effRoughness), F0) - F0) * pow(clamp(1.0 - NdotV, 0.0, 1.0), 5.0);
    let R = rotateY(reflect(-V, N), sceneLighting.envParams.x);
    let maxMip = max(sceneLighting.renderParams.x - 1.0, 1.0);
    let envRefl = textureSampleLevel(envCubemap, envSampler, R, effRoughness * min(maxMip, 6.5)).rgb * ambientScale;
    let kD = (vec3<f32>(1.0) - F_env) * (1.0 - metallic);

    // Direct sun specular (GGX-like sharpness driven by effRoughness)
    let H = normalize(sunL + V);
    let shininess = mix(16.0, 260.0, pow(1.0 - effRoughness, 2.0));
    let sunSpec = pow(max(dot(N, H), 0.0), shininess) * mix(0.08, 1.25, 1.0 - effRoughness) * shadow * (F0 + vec3<f32>(0.06));

    // Clustered Forward+ punctual lights (car headlights, brake glow, lighthouse, streetlamps!)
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
            let Hl = normalize(L + V);
            let pSpec = pow(max(dot(N, Hl), 0.0), shininess) * mix(0.06, 0.85, 1.0 - effRoughness) * (F0 + vec3<f32>(0.04));
            punctualLo += (albedo * kD * (1.0 / 3.14159265) * ndl + pSpec) * lt.colorInt.xyz * atten;
        }
    }

    // Comic-PBR azure shadow fill + rim light
    let skyFill = vec3<f32>(0.52, 0.72, 0.98) * sceneLighting.styleParams.w * max(0.35 + 0.65 * N.y, 0.25);
    let rimTerm = pow(1.0 - NdotV, 3.4) * sceneLighting.styleParams.y * 0.28 * (0.35 + 0.65 * max(N.y, 0.0));

    var color = albedo * kD * ao * (shDiffuse * 0.55 + sunRadiance * NdotL * shadow + skyFill)
              + envRefl * F_env * ao * (0.45 + 0.55 * puddleMask + 0.45 * metallic)
              + sunRadiance * sunSpec
              + punctualLo
              + vec3<f32>(0.68, 0.84, 1.0) * rimTerm * ambientScale
              + emissive;

    // Configurable horizon haze matching pbr.wgsl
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
