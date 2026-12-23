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
    camPos : vec4<f32>,     // xyz = camera world position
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
@group(1) @binding(7) var contactAoTex : texture_2d<f32>;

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
    // Second rotated scale breaks up any visible 4 m repetition across open meadows & cliffs
    let rotUv = vec2<f32>(
        tileUv.x * 0.819 - tileUv.y * 0.574,
        tileUv.x * 0.574 + tileUv.y * 0.819
    ) * 0.43 + vec2<f32>(0.37, 0.71);

    let splat = textureSample(splatmapTex, terrainSampler, in.splatUv);
    let wSum = max(splat.r + splat.g + splat.b + splat.a, 1e-4);
    var w = splat / wSum;

    // Auto-blend rock on steep slopes even where splatmap wasn't manually painted
    let slopeRock = smoothstep(0.84, 0.68, in.worldNormal.y);
    w.a = max(w.a, slopeRock);
    let normSum = max(w.r + w.g + w.b + w.a, 1e-4);
    w = w / normSum;

    let g0 = textureSample(grassTex, terrainSampler, tileUv).rgb;
    let g1 = textureSample(grassTex, terrainSampler, rotUv).rgb;
    var cGrass = mix(g0, g1, 0.45);
    // Rich macro meadow color variation (warm sunlit patches vs deep clover moss)
    let macroWave = sin(in.worldPos.x * 0.085 + cos(in.worldPos.z * 0.07)) * cos(in.worldPos.z * 0.075) * 0.5 + 0.5;
    cGrass = mix(cGrass * vec3<f32>(0.84, 0.94, 0.80), cGrass * vec3<f32>(1.12, 1.06, 0.86), macroWave);

    let d0 = textureSample(dirtTex, terrainSampler, tileUv).rgb;
    let d1 = textureSample(dirtTex, terrainSampler, rotUv).rgb;
    let cDirt = mix(d0, d1, 0.42);
    let cCobble = textureSample(cobbleTex, terrainSampler, tileUv * 1.15).rgb;
    let r0 = textureSample(rockTex, terrainSampler, tileUv * 0.75).rgb;
    let r1 = textureSample(rockTex, terrainSampler, rotUv * 0.85).rgb;
    let cRockFlat = mix(r0, r1, 0.45);
    // Triplanar cliff projection eliminates UV stretching on steep quarry & hillside walls
    let triW = pow(abs(in.worldNormal), vec3<f32>(4.0));
    let triNorm = triW / max(triW.x + triW.y + triW.z, 1e-4);
    let rX = textureSample(rockTex, terrainSampler, in.worldPos.zy * 0.22).rgb;
    let rZ = textureSample(rockTex, terrainSampler, in.worldPos.xy * 0.22).rgb;
    let cRockTri = rX * triNorm.x + cRockFlat * triNorm.y + rZ * triNorm.z;
    let cRock = mix(cRockFlat, cRockTri, smoothstep(0.90, 0.68, in.worldNormal.y));

    var albedo = cGrass * w.r + cDirt * w.g + cCobble * w.b + cRock * w.a;

    // Soft darkened grass/moss edge along dirt paths & damp sandy creek shore
    let pathEdgeAo = 1.0 - smoothstep(0.05, 0.45, w.g) * (1.0 - smoothstep(0.45, 0.90, w.g)) * 0.16;
    let shoreSand = 1.0 - smoothstep(-0.78, -0.25, in.worldPos.y);
    albedo = mix(albedo, vec3<f32>(0.38, 0.33, 0.22), shoreSand * 0.52);
    albedo *= pathEdgeAo;

    // Puddle shine on dirt paths (G channel) during rain (matching pics/concept_village_rain.png)
    let puddleHash = fract(sin(dot(floor(in.worldPos.xz * 2.0), vec2<f32>(12.9898, 78.233))) * 43758.5453);
    let puddleMask = smoothstep(0.35, 0.75, puddleHash) * w.g * terrainUbo.sunDirRain.w;
    albedo = mix(albedo, albedo * 0.55, puddleMask);

    // Subtle micro-relief contrast from surface luminance gradient (gives cobble & rock crispness)
    let lum = dot(albedo, vec3<f32>(0.299, 0.587, 0.114));
    let relief = clamp(1.0 + (dpdx(lum) - dpdy(lum)) * 1.4, 0.86, 1.14);

    // Valley/bank AO near water level + baked building/tree/rock contact AO
    let bankAo = mix(0.74, 1.0, smoothstep(-0.9, 0.20, in.worldPos.y));
    let contactAo = textureSample(contactAoTex, terrainSampler, in.splatUv).r;

    // Directional sun + 9-Tap Tent PCF shadow with slope-scaled normal offset
    let sunDir = normalize(terrainUbo.sunDirRain.xyz);
    let ndotl = max(dot(in.worldNormal, sunDir), 0.0);
    let normalOffset = in.worldNormal * (0.035 + 0.085 * (1.0 - ndotl));
    let sClip = terrainUbo.lightViewProj * vec4<f32>(in.worldPos + normalOffset, 1.0);
    var litShadow = 1.0;
    if (abs(sClip.w) > 1e-6) {
        let sNdc = sClip.xyz / sClip.w;
        let sUv = vec2<f32>(sNdc.x * 0.5 + 0.5, 0.5 - sNdc.y * 0.5);
        if (sUv.x >= 0.0 && sUv.x <= 1.0 && sUv.y >= 0.0 && sUv.y <= 1.0 && sNdc.z >= 0.0 && sNdc.z <= 1.0) {
            let texel = 1.0 / 2048.0;
            let slopeBias = 0.00045 + 0.0011 * (1.0 - ndotl);
            let cmpZ = sNdc.z - slopeBias;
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
            litShadow = mix(1.0, sum * (1.0 / 16.0), edgeFade);
        }
    }

    var color = albedo * relief * bankAo * contactAo *
                    (vec3<f32>(0.30, 0.34, 0.39) + vec3<f32>(1.22, 1.12, 0.94) * ndotl * litShadow)
              + vec3<f32>(0.20, 0.24, 0.30) * puddleMask;

    // Matching valley horizon haze (>54m) so distant cliffs & forest blend seamlessly
    let camDist = length(in.worldPos - terrainUbo.camPos.xyz);
    let horizonFog = clamp((1.0 - exp(-max(camDist - 54.0, 0.0) * 0.0085)) * smoothstep(28.0, -2.0, in.worldPos.y), 0.0, 0.56);
    let hazeCol = mix(vec3<f32>(0.76, 0.81, 0.74), vec3<f32>(0.48, 0.54, 0.62), terrainUbo.sunDirRain.w);
    color = mix(color, hazeCol, horizonFog);
    return vec4<f32>(color, 1.0);
}
