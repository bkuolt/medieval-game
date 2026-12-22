// Next-Gen Stylized Coastal Ocean Shader: 5 Gerstner Waves, Beer-Lambert Absorption, Shallow Caustics,
// Organic Surf Foam, Specular AA, HDR Sun Glitter (*4.2), and Rain Storm Waves/Ripples.

struct OceanUniforms {
    viewProj : mat4x4<f32>,
    oceanParams : vec4<f32>,      // x = timeSec, y = oceanLevelY, z = waveScale, w = rainIntensity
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

fn gerstnerOffset(xz : vec2<f32>, dir : vec2<f32>, freq : f32, speed : f32, amp : f32, t : f32) -> vec3<f32> {
    let phase = dot(xz, dir) * freq + t * speed;
    let c = cos(phase);
    let s = sin(phase);
    return vec3<f32>(dir.x * c * amp * 0.45, s * amp, dir.y * c * amp * 0.45);
}

@vertex
fn vs_ocean(in : OceanVertexInput) -> OceanVsOut {
    var out : OceanVsOut;
    let t = ubo.oceanParams.x;
    let rain = clamp(ubo.oceanParams.w, 0.0, 1.5);
    let stormScale = 1.0 + rain * 1.15;
    let depthScale = clamp(in.shoreDepth * 0.16, 0.0, 1.0);

    // 5 directional Gerstner swells
    let g1 = gerstnerOffset(in.position.xz, normalize(vec2<f32>(-0.85, 0.52)), 0.055, 1.45, 0.15 * depthScale * stormScale, t);
    let g2 = gerstnerOffset(in.position.xz, normalize(vec2<f32>(-0.35, -0.94)), 0.085, 1.95, 0.085 * depthScale * stormScale, t);
    let g3 = gerstnerOffset(in.position.xz, normalize(vec2<f32>(0.72, 0.69)), 0.140, 2.55, 0.048 * depthScale * stormScale, t);
    let g4 = gerstnerOffset(in.position.xz, normalize(vec2<f32>(-0.18, 0.98)), 0.210, 3.05, 0.026 * depthScale * stormScale, t);
    let g5 = gerstnerOffset(in.position.xz, normalize(vec2<f32>(0.94, -0.34)), 0.295, 3.60, 0.015 * depthScale * stormScale, t);

    let wp = vec3<f32>(in.position.x + g1.x + g2.x + g3.x + g4.x + g5.x,
                       ubo.oceanParams.y + g1.y + g2.y + g3.y + g4.y + g5.y,
                       in.position.z + g1.z + g2.z + g3.z + g4.z + g5.z);
    out.clipPos = ubo.viewProj * vec4<f32>(wp, 1.0);
    out.worldPos = wp;
    out.shoreDepth = in.shoreDepth;
    return out;
}

fn hash21(p : vec2<f32>) -> f32 {
    return fract(sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453123);
}

fn applySpecularAA(N : vec3<f32>, baseRoughness : f32) -> f32 {
    let dNdx = dpdx(N);
    let dNdy = dpdy(N);
    let variance = min(0.5 * (dot(dNdx, dNdx) + dot(dNdy, dNdy)), 0.18);
    return sqrt(clamp(baseRoughness * baseRoughness + variance, 0.0016, 1.0));
}

@fragment
fn fs_ocean(in : OceanVsOut) -> @location(0) vec4<f32> {
    let t = ubo.oceanParams.x;
    let rain = clamp(ubo.oceanParams.w, 0.0, 1.5);
    let depth = max(in.shoreDepth, 0.0);
    let horizonDist = length(in.worldPos - ubo.cameraPos.xyz);

    // Distance-faded dual-layer wave normals (fades high-freq p2 over horizonDist -> zero sparkle aliasing!)
    let hiFreqFade = 1.0 - smoothstep(45.0, 220.0, horizonDist);
    let stormBoost = 1.0 + rain * 0.85;
    let p1 = in.worldPos.xz * 0.19 + vec2<f32>(t * 0.58, -t * 0.36);
    let p2 = in.worldPos.xz * 0.46 + vec2<f32>(-t * 0.44, t * 0.64);
    var nx = (sin(p1.x) * cos(p1.y) * 0.062) * stormBoost + (cos(p2.x + p2.y) * 0.038) * hiFreqFade * stormBoost;
    var nz = (cos(p1.x) * sin(p1.y) * 0.062) * stormBoost + (sin(p2.x - p2.y) * 0.038) * hiFreqFade * stormBoost;

    // Raindrop rings on ocean surface when raining
    if (rain > 0.05 && hiFreqFade > 0.05) {
        let rCell = floor(in.worldPos.xz * 1.4);
        let rFrac = fract(in.worldPos.xz * 1.4) - vec2<f32>(0.5);
        let rh = hash21(rCell);
        let rt = fract(t * 2.4 + rh);
        let rd = length(rFrac);
        let ring = sin(rd * 26.0 - rt * 15.0) * exp(-rd * 5.0) * (1.0 - rt) * rain * hiFreqFade;
        nx += rFrac.x * ring * 0.35;
        nz += rFrac.y * ring * 0.35;
    }

    let N = normalize(vec3<f32>(nx, 1.0, nz));
    let effRoughness = applySpecularAA(N, mix(0.055, 0.14, rain * 0.5));

    let V = normalize(ubo.cameraPos.xyz - in.worldPos);
    let sunL = normalize(ubo.sunDir.xyz);
    let solarElev = ubo.sunDir.w;
    let NdotV = max(dot(N, V), 0.001);

    // Beer-Lambert tropical depth absorption: turquoise shallows -> rich azure -> deep cobalt
    let shallowCol = vec3<f32>(0.08, 0.82, 0.80);
    let midCol = vec3<f32>(0.04, 0.48, 0.74);
    let deepCol = vec3<f32>(0.03, 0.22, 0.52);
    let absorb1 = 1.0 - exp(-depth * 0.38);
    let absorb2 = 1.0 - exp(-max(depth - 2.0, 0.0) * 0.16);
    var waterCol = mix(shallowCol, midCol, absorb1);
    waterCol = mix(waterCol, deepCol, absorb2);

    // Subtle shallow caustic shimmer (depth < 3.5 m)
    if (depth < 3.5) {
        let c1 = sin(in.worldPos.x * 1.4 + t * 1.6) * cos(in.worldPos.z * 1.3 - t * 1.2);
        let c2 = sin(in.worldPos.x * 2.1 - in.worldPos.z * 1.8 + t * 2.1);
        let caustic = pow(clamp(0.5 + 0.5 * (c1 * 0.6 + c2 * 0.4), 0.0, 1.0), 4.0);
        let causticMask = (1.0 - smoothstep(0.15, 3.5, depth)) * smoothstep(0.02, 0.25, depth) * hiFreqFade;
        waterCol += vec3<f32>(0.24, 0.62, 0.60) * caustic * causticMask * 0.55;
    }

    // Diurnal tint for sunset/night + Subsurface-Scattering (SSS) emerald-turquoise wave crest translucency
    let dayFactor = smoothstep(-0.08, 0.25, solarElev);
    let diurnalScale = mix(vec3<f32>(0.18, 0.25, 0.44), vec3<f32>(1.0, 1.0, 1.0), dayFactor);
    let waveH = in.worldPos.y - ubo.oceanParams.y;
    let backLit = pow(clamp(dot(-V, sunL), 0.0, 1.0), 3.0);
    let sssMask = smoothstep(0.08, 0.24, waveH) * (0.28 + 0.72 * backLit) * dayFactor;
    waterCol += vec3<f32>(0.10, 0.92, 0.84) * sssMask * 0.52;
    waterCol *= diurnalScale;

    // Fresnel environment reflection (cubemap mip driven by Specular AA roughness)
    let R = reflect(-V, N);
    let envRefl = textureSampleLevel(envCubemap, envSampler, R, effRoughness * 6.0).rgb * diurnalScale;
    let fresnel = 0.03 + 0.97 * pow(1.0 - NdotV, 4.2);
    waterCol = mix(waterCol, envRefl * 0.96, clamp(fresnel * 0.72, 0.0, 0.78));

    // HDR Sun Glitter (* 4.2, Specular-AA damped so distant sun path never shimmers!)
    let H = normalize(sunL + V);
    let specPower = mix(22.0, 260.0, pow(1.0 - effRoughness, 2.0));
    let sparkle = pow(max(dot(N, H), 0.0), specPower) * 4.2 * (1.0 - effRoughness * 2.2) * dayFactor;
    let broadSpec = pow(max(dot(N, H), 0.0), 26.0) * 0.26 * dayFactor;
    let sunCol = mix(vec3<f32>(1.35, 0.68, 0.32), vec3<f32>(1.28, 1.20, 1.06), smoothstep(0.05, 0.35, solarElev));
    waterCol += sunCol * (max(sparkle, 0.0) + broadSpec);

    // 3-4 organic surf foam wave crests approaching shore + fwidth-softened shoreline foam
    let shorePerturb = sin(in.worldPos.x * 0.036 + in.worldPos.z * 0.029) * 0.52 +
                       cos(in.worldPos.x * 0.088 - in.worldPos.z * 0.072) * 0.22;
    let surfPhase = (depth + shorePerturb) * 2.35 - t * 2.05;
    let fwSurf = max(fwidth(surfPhase), 0.02);
    let rawCrest = pow(max(0.0, sin(surfPhase)), 6.0);
    let waveCrest = rawCrest * smoothstep(5.4, 0.30, depth) * smoothstep(0.02, 0.20, depth) *
                    (1.0 - smoothstep(0.4, 1.4, fwSurf));
    let shoreFoam = (1.0 - smoothstep(0.05, 0.38, depth)) *
                    (0.75 + 0.25 * sin(in.worldPos.x * 0.24 - t * 2.4));
    let foamMask = clamp(waveCrest * 0.94 + shoreFoam * 0.88, 0.0, 1.0);
    let foamCol = vec3<f32>(0.96, 0.98, 1.00) * max(diurnalScale, vec3<f32>(0.32));
    waterCol = mix(waterCol, foamCol, foamMask);

    // Horizon fog matching terrain/track/pbr
    let fogStart = ubo.horizonFogColor.w;
    let fogDensity = ubo.horizonFogParams.x;
    let fogMax = ubo.horizonFogParams.y;
    let horizonFog = clamp(1.0 - exp(-max(horizonDist - fogStart, 0.0) * fogDensity), 0.0, fogMax);
    let hazeBase = select(ubo.horizonFogColor.rgb, vec3<f32>(0.42, 0.48, 0.58), rain > 0.05);
    waterCol = mix(waterCol, hazeBase * max(diurnalScale, vec3<f32>(0.24)), horizonFog);

    let alpha = clamp(max(smoothstep(0.0, 0.22, depth) * 0.92 + 0.06 * absorb2, foamMask), 0.0, 0.98);
    return vec4<f32>(waterCol, alpha);
}
