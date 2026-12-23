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

fn valueNoise2(p : vec2<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    let a = hash21(i);
    let b = hash21(i + vec2<f32>(1.0, 0.0));
    let c = hash21(i + vec2<f32>(0.0, 1.0));
    let d = hash21(i + vec2<f32>(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

fn fbmOcean(p : vec2<f32>) -> f32 {
    var val = 0.0;
    var amp = 0.5;
    var pos = p;
    for (var i = 0; i < 4; i = i + 1) {
        val += amp * valueNoise2(pos);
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

fn swellGrad(xz : vec2<f32>, dir : vec2<f32>, freq : f32, speed : f32, amp : f32, t : f32) -> vec2<f32> {
    let phase = dot(xz, dir) * freq + t * speed;
    return dir * (cos(phase) * freq * amp);
}

@fragment
fn fs_ocean(in : OceanVsOut) -> @location(0) vec4<f32> {
    let t = ubo.oceanParams.x;
    let rain = clamp(ubo.oceanParams.w, 0.0, 1.5);
    let depth = max(in.shoreDepth, 0.0);
    let horizonDist = length(in.worldPos - ubo.cameraPos.xyz);

    // Analytic gradients of 3 swells + 3 capillary wave layers (no grid-like sinus hatching!)
    let hiFreqFade = 1.0 - smoothstep(45.0, 220.0, horizonDist);
    let stormBoost = 1.0 + rain * 0.85;
    let xz = in.worldPos.xz;
    var grad = vec2<f32>(0.0);
    grad += swellGrad(xz, normalize(vec2<f32>(-0.85, 0.52)), 0.075, 1.35, 0.42 * stormBoost, t);
    grad += swellGrad(xz, normalize(vec2<f32>(-0.35, -0.94)), 0.125, 1.85, 0.24 * stormBoost, t);
    grad += swellGrad(xz, normalize(vec2<f32>(0.72, 0.69)), 0.210, 2.35, 0.14 * stormBoost, t);
    if (hiFreqFade > 0.02) {
        grad += swellGrad(xz, normalize(vec2<f32>(0.91, -0.41)), 0.58, 3.1, 0.065 * hiFreqFade * stormBoost, t);
        grad += swellGrad(xz, normalize(vec2<f32>(-0.56, -0.83)), 0.96, 3.8, 0.042 * hiFreqFade * stormBoost, t);
        grad += swellGrad(xz, normalize(vec2<f32>(0.24, 0.97)), 1.52, 4.4, 0.025 * hiFreqFade * stormBoost, t);
    }
    var nx = -grad.x;
    var nz = -grad.y;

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
    let effRoughness = applySpecularAA(N, mix(0.05, 0.14, rain * 0.5));

    let V = normalize(ubo.cameraPos.xyz - in.worldPos);
    let sunL = normalize(ubo.sunDir.xyz);
    let solarElev = ubo.sunDir.w;
    let NdotV = max(dot(N, V), 0.001);

    // Deep realistic marine colors (linear)
    let shallowCol = vec3<f32>(0.045, 0.22, 0.24);
    let midCol = vec3<f32>(0.015, 0.10, 0.17);
    let deepCol = vec3<f32>(0.005, 0.028, 0.078);
    let absorb1 = 1.0 - exp(-depth * 0.38);
    let absorb2 = 1.0 - exp(-max(depth - 2.0, 0.0) * 0.16);
    var waterCol = mix(shallowCol, midCol, absorb1);
    waterCol = mix(waterCol, deepCol, absorb2);

    // Diurnal tint + damped subsurface wave translucency
    let dayFactor = smoothstep(-0.08, 0.25, solarElev);
    let diurnalScale = mix(vec3<f32>(0.18, 0.25, 0.44), vec3<f32>(1.0, 1.0, 1.0), dayFactor);
    let waveH = in.worldPos.y - ubo.oceanParams.y;
    let backLit = pow(clamp(dot(-V, sunL), 0.0, 1.0), 3.0);
    let sssMask = smoothstep(0.08, 0.24, waveH) * (0.28 + 0.72 * backLit) * dayFactor;
    waterCol += vec3<f32>(0.04, 0.34, 0.32) * sssMask * 0.26;
    waterCol *= diurnalScale;

    // Physical Schlick Fresnel environment reflection
    let R = reflect(-V, N);
    let envRefl = textureSampleLevel(envCubemap, envSampler, R, effRoughness * 6.0).rgb * diurnalScale;
    let fresnel = 0.02 + 0.98 * pow(1.0 - NdotV, 5.0);
    waterCol = mix(waterCol, envRefl, clamp(fresnel * 0.85, 0.0, 0.90));

    // Physical sun specular (without *4.2 bloom blowout)
    let H = normalize(sunL + V);
    let specPower = mix(28.0, 320.0, pow(1.0 - effRoughness, 2.0));
    let sparkle = pow(max(dot(N, H), 0.0), specPower) * 1.65 * (1.0 - effRoughness * 2.0) * dayFactor;
    let broadSpec = pow(max(dot(N, H), 0.0), 28.0) * 0.14 * dayFactor;
    let sunCol = mix(vec3<f32>(1.35, 0.68, 0.32), vec3<f32>(1.18, 1.12, 1.02), smoothstep(0.05, 0.35, solarElev));
    waterCol += sunCol * (max(sparkle, 0.0) + broadSpec);

    // Organic FBM-broken surf foam (no artificial parallel stripes)
    let foamNoise = fbmOcean(xz * 0.16 + vec2<f32>(t * 0.08, -t * 0.05));
    let shoreMask = 1.0 - smoothstep(0.05, 1.45, depth);
    let surfFoam = smoothstep(0.42, 0.72, foamNoise + shoreMask * 0.55) * smoothstep(2.8, 0.1, depth);
    let crestFoam = smoothstep(0.14, 0.30, waveH) * smoothstep(0.48, 0.76, foamNoise) * 0.42;
    let foamMask = clamp(surfFoam * 0.82 + crestFoam, 0.0, 1.0);
    let foamCol = vec3<f32>(0.82, 0.86, 0.90) * max(diurnalScale, vec3<f32>(0.32));
    waterCol = mix(waterCol, foamCol, foamMask);

    // Horizon fog matching terrain/track/pbr
    let fogStart = ubo.horizonFogColor.w;
    let fogDensity = ubo.horizonFogParams.x;
    let fogMax = ubo.horizonFogParams.y;
    let horizonFog = clamp(1.0 - exp(-max(horizonDist - fogStart, 0.0) * fogDensity), 0.0, fogMax);
    let hazeBase = select(ubo.horizonFogColor.rgb, vec3<f32>(0.42, 0.48, 0.58), rain > 0.05);
    waterCol = mix(waterCol, hazeBase * max(diurnalScale, vec3<f32>(0.24)), horizonFog);

    let alpha = clamp(max(smoothstep(0.0, 0.22, depth) * 0.94 + 0.05 * absorb2, foamMask), 0.0, 0.98);
    return vec4<f32>(waterCol, alpha);
}
