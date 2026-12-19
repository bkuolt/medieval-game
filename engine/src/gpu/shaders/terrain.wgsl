struct TerrainVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) tangent : vec4<f32>,
    @location(3) uv : vec2<f32>,
};

struct TerrainUniforms {
    viewProj : mat4x4<f32>,
    lightViewProj : mat4x4<f32>,
    sunDirRain : vec4<f32>, // xyz = normalized sunDir, w = rainWetness [0..1]
    params : vec4<f32>,     // x = worldSize(256), y = uvTile(0.25), z = timeSec, w = 0
};

@group(0) @binding(2) var shadowMap : texture_depth_2d;
@group(0) @binding(3) var shadowSampler : sampler_comparison;
@group(1) @binding(0) var<uniform> terrainUbo : TerrainUniforms;
@group(1) @binding(1) var splatmapTex : texture_2d<f32>;
@group(1) @binding(2) var grassTex : texture_2d<f32>;
@group(1) @binding(3) var dirtTex : texture_2d<f32>;
@group(1) @binding(4) var cobbleTex : texture_2d<f32>;
@group(1) @binding(5) var rockTex : texture_2d<f32>;
@group(1) @binding(6) var terrainSampler : sampler;

struct TerrainVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) worldPos : vec3<f32>,
    @location(1) worldNormal : vec3<f32>,
    @location(2) splatUv : vec2<f32>,
};

@vertex
fn vs_terrain(in : TerrainVertexInput) -> TerrainVsOut {
    var out : TerrainVsOut;
    out.clipPos = terrainUbo.viewProj * vec4<f32>(in.position, 1.0);
    out.worldPos = in.position;
    out.worldNormal = normalize(in.normal);
    out.splatUv = in.uv;
    return out;
}

@fragment
fn fs_terrain(in : TerrainVsOut) -> @location(0) vec4<f32> {
    let tileUv = in.worldPos.xz * terrainUbo.params.y;
    let splat = textureSample(splatmapTex, terrainSampler, in.splatUv);
    let wSum = max(splat.r + splat.g + splat.b + splat.a, 1e-4);
    var w = splat / wSum;

    // Auto-blend rock on steep slopes even where splatmap wasn't manually painted
    let slopeRock = smoothstep(0.84, 0.70, in.worldNormal.y);
    w.a = max(w.a, slopeRock);
    let normSum = max(w.r + w.g + w.b + w.a, 1e-4);
    w = w / normSum;

    var cGrass = textureSample(grassTex, terrainSampler, tileUv).rgb;
    // Macro meadow color variation (warm sunlit patches vs lush moss)
    let macroWave = sin(in.worldPos.x * 0.09) * cos(in.worldPos.z * 0.08) * 0.5 + 0.5;
    cGrass = mix(cGrass * vec3<f32>(0.90, 0.96, 0.85), cGrass * vec3<f32>(1.08, 1.04, 0.86), macroWave);

    let cDirt   = textureSample(dirtTex,   terrainSampler, tileUv).rgb;
    let cCobble = textureSample(cobbleTex, terrainSampler, tileUv).rgb;
    let cRock   = textureSample(rockTex,   terrainSampler, tileUv * 0.75).rgb;
    var albedo = cGrass * w.r + cDirt * w.g + cCobble * w.b + cRock * w.a;

    // Puddle shine on dirt paths (G channel) during rain (matching pics/image.png)
    let puddleHash = fract(sin(dot(floor(in.worldPos.xz * 2.0), vec2<f32>(12.9898, 78.233))) * 43758.5453);
    let puddleMask = smoothstep(0.35, 0.75, puddleHash) * w.g * terrainUbo.sunDirRain.w;
    albedo = mix(albedo, albedo * 0.55, puddleMask);

    // Subtle valley/bank AO near water level
    let bankAo = mix(0.76, 1.0, smoothstep(-0.9, 0.15, in.worldPos.y));

    // Directional sun + PCF shadow
    let sunDir = normalize(terrainUbo.sunDirRain.xyz);
    let ndotl = max(dot(in.worldNormal, sunDir), 0.0);
    let sClip = terrainUbo.lightViewProj * vec4<f32>(in.worldPos + in.worldNormal * 0.05, 1.0);
    let sNdc = sClip.xyz / sClip.w;
    let sUv = vec2<f32>(sNdc.x * 0.5 + 0.5, 0.5 - sNdc.y * 0.5);
    let shadow = textureSampleCompareLevel(shadowMap, shadowSampler, sUv, sNdc.z - 0.001);
    let inShadowBounds = step(0.0, sUv.x) * step(sUv.x, 1.0) * step(0.0, sUv.y) * step(sUv.y, 1.0) * step(sNdc.z, 1.0);
    let litShadow = mix(1.0, shadow, inShadowBounds);

    let color = albedo * bankAo * (vec3<f32>(0.36, 0.39, 0.44) + vec3<f32>(1.18, 1.08, 0.92) * ndotl * litShadow)
              + vec3<f32>(0.20, 0.24, 0.30) * puddleMask;
    return vec4<f32>(color, 1.0);
}
