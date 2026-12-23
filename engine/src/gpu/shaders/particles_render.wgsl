// Instanced HDR billboard render shader for 80-byte GPU particles 2.0 (lit FBM smoke, blackbody sparks, mist, flame, debris).
struct GpuParticle {
    posSize : vec4<f32>,
    velLife : vec4<f32>,
    color : vec4<f32>,
    params : vec4<f32>,
    misc : vec4<f32>,
};

struct ParticleRenderUniforms {
    viewProj : mat4x4<f32>,
    camRight : vec4<f32>,
    camUp : vec4<f32>,
    renderParams : vec4<f32>,    // x = isAdditive, y = softFadeDistM, z = elapsedSec
    sunDirIntensity : vec4<f32>, // xyz = sun dir, w = intensity
    sunColor : vec4<f32>,
    ambientSkyColor : vec4<f32>,
    headlightPosDir : vec4<f32>, // xyz = headlight pos, w = enabled (>0.5)
};

@group(0) @binding(0) var<uniform> ubo : ParticleRenderUniforms;
@group(0) @binding(1) var<storage, read> particles : array<GpuParticle>;
@group(0) @binding(2) var linearDepthTex : texture_2d<f32>;
@group(0) @binding(3) var<storage, read> aliveIndices : array<u32>;

struct VertexOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) uv : vec2<f32>,
    @location(1) color : vec4<f32>,
    @location(2) viewZ : f32,
    @location(3) seed : f32,
    @location(4) pMeta : vec4<f32>, // x = typeId, y = lifeRatio, z = rotRad, w = ageT
    @location(5) worldPos : vec3<f32>,
};

fn pHash21(p : vec2<f32>) -> f32 {
    return fract(sin(dot(p, vec2<f32>(127.1, 311.7))) * 43758.5453123);
}

fn pNoise2(p : vec2<f32>) -> f32 {
    let i = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    let a = pHash21(i);
    let b = pHash21(i + vec2<f32>(1.0, 0.0));
    let c = pHash21(i + vec2<f32>(0.0, 1.0));
    let d = pHash21(i + vec2<f32>(1.0, 1.0));
    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

fn fbmSmoke(p : vec2<f32>) -> f32 {
    var v = 0.0;
    var a = 0.52;
    var q = p;
    for (var i = 0; i < 3; i = i + 1) {
        v += a * pNoise2(q);
        q = q * 2.12 + vec2<f32>(7.3, 19.1);
        a *= 0.48;
    }
    return v;
}

@vertex
fn vs_particle(@builtin(vertex_index) vIdx : u32, @builtin(instance_index) instIdx : u32) -> VertexOut {
    let corners = array<vec2<f32>, 6>(
        vec2<f32>(-0.5, -0.5), vec2<f32>( 0.5, -0.5), vec2<f32>( 0.5,  0.5),
        vec2<f32>(-0.5, -0.5), vec2<f32>( 0.5,  0.5), vec2<f32>(-0.5,  0.5)
    );
    let realIdx = aliveIndices[instIdx];
    let p = particles[realIdx];
    var out : VertexOut;
    if (p.velLife.w <= 0.0 || p.posSize.w <= 0.0) {
        out.clipPos = vec4<f32>(0.0, 0.0, 2.0, 1.0);
        out.uv = vec2<f32>(0.0);
        out.color = vec4<f32>(0.0);
        out.viewZ = 0.0;
        out.seed = 0.0;
        out.pMeta = vec4<f32>(0.0);
        out.worldPos = vec3<f32>(0.0);
        return out;
    }

    let c = corners[vIdx];
    let lifeRatio = clamp(p.velLife.w / max(p.params.x, 0.001), 0.0, 1.0);
    let ageT = 1.0 - lifeRatio;
    let typeId = u32(p.misc.x + 0.5);

    var baseSize = p.posSize.w;
    if (typeId == 0u) {
        baseSize = p.posSize.w * mix(0.60, 1.0 + p.misc.w * 1.9, ageT);
    } else if (typeId == 2u) {
        baseSize = p.posSize.w * mix(0.70, 1.65, ageT);
    } else if (typeId == 3u) {
        baseSize = p.posSize.w * mix(1.05, 0.35, ageT);
    } else {
        baseSize = p.posSize.w * max(smoothstep(0.0, 0.12, ageT) * mix(1.25, 0.55, ageT), 0.25);
    }

    let vel = p.velLife.xyz;
    let speed = length(vel);
    let camR = ubo.camRight.xyz;
    let camU = ubo.camUp.xyz;
    var axisX = camR;
    var axisY = camU;
    var scaleX = baseSize;
    var scaleY = baseSize;

    if (typeId == 1u && speed > 1.0) {
        let vx = dot(vel, camR);
        let vy = dot(vel, camU);
        let projLen = sqrt(vx * vx + vy * vy);
        if (projLen > 0.2) {
            let dir2 = vec2<f32>(vx, vy) / projLen;
            let stretch = clamp(1.0 + speed * 0.30, 1.0, 6.5);
            axisX = camR * dir2.x + camU * dir2.y;
            axisY = camR * (-dir2.y) + camU * dir2.x;
            scaleX = baseSize * stretch;
            scaleY = baseSize * 0.09;
        }
    } else if ((typeId == 2u || typeId == 3u) && speed > 1.5) {
        let vx = dot(vel, camR);
        let vy = dot(vel, camU);
        let projLen = sqrt(vx * vx + vy * vy);
        if (projLen > 0.25) {
            let dir2 = vec2<f32>(vx, vy) / projLen;
            let stretch = clamp(1.0 + (speed - 1.5) * 0.16, 1.0, select(3.6, 2.8, typeId == 3u));
            let narrow = select(0.55, 0.42, typeId == 3u);
            axisX = camR * dir2.x + camU * dir2.y;
            axisY = camR * (-dir2.y) + camU * dir2.x;
            scaleX = baseSize * stretch;
            scaleY = baseSize * narrow;
        }
    }

    let worldPos = p.posSize.xyz + axisX * (c.x * scaleX) + axisY * (c.y * scaleY);
    let clip = ubo.viewProj * vec4<f32>(worldPos, 1.0);
    out.clipPos = clip;
    out.uv = c + vec2<f32>(0.5);
    out.color = vec4<f32>(p.color.rgb, p.color.a * smoothstep(0.0, 0.15, lifeRatio));
    out.viewZ = max(clip.w, 0.0);
    out.seed = f32(realIdx & 255u) * 0.37;
    out.pMeta = vec4<f32>(p.misc.x, lifeRatio, p.misc.y, ageT);
    out.worldPos = worldPos;
    return out;
}

@fragment
fn fs_particle(in : VertexOut) -> @location(0) vec4<f32> {
    let typeId = u32(in.pMeta.x + 0.5);
    let lifeRatio = in.pMeta.y;
    let rotRad = in.pMeta.z;
    let ageT = in.pMeta.w;

    let rel = in.uv - vec2<f32>(0.5);
    let cosR = cos(rotRad);
    let sinR = sin(rotRad);
    let relRot = vec2<f32>(cosR * rel.x - sinR * rel.y, sinR * rel.x + cosR * rel.y);
    let d = length(rel) * 2.0;
    if (d >= 1.0 || in.color.a <= 0.001) {
        discard;
    }

    var col = in.color.rgb;
    var alpha = in.color.a;

    if (typeId == 0u) {
        // Volumetric lit smoke / dust with 3-octave FBM erosion + spherical pseudo-normal sun shading
        let nVal = fbmSmoke(relRot * 2.4 + vec2<f32>(in.seed, in.seed * 0.57));
        let radial = clamp(1.0 - d, 0.0, 1.0);
        let density = radial * (0.45 + 0.95 * nVal);
        let erosion = mix(0.08, 0.52, ageT);
        let mask = smoothstep(erosion, erosion + 0.35, density);
        if (mask <= 0.005) {
            discard;
        }
        let nZ = sqrt(max(0.0, 1.0 - min(dot(relRot * 2.0, relRot * 2.0), 1.0)));
        let camFwd = normalize(cross(ubo.camUp.xyz, ubo.camRight.xyz));
        let nWorld = normalize(ubo.camRight.xyz * (relRot.x * 2.0) + ubo.camUp.xyz * (-relRot.y * 2.0) + camFwd * nZ);
        let sunDir = normalize(ubo.sunDirIntensity.xyz);
        let halfLambert = 0.35 + 0.65 * max(dot(nWorld, sunDir), 0.0);
        var lit = ubo.ambientSkyColor.rgb * 0.55 + ubo.sunColor.rgb * halfLambert * clamp(ubo.sunDirIntensity.w, 0.1, 2.0);
        if (ubo.headlightPosDir.w > 0.5) {
            let dHl = length(in.worldPos - ubo.headlightPosDir.xyz);
            lit += vec3<f32>(0.9, 0.95, 1.05) * (1.0 / (1.0 + dHl * dHl * 0.06)) * 0.85;
        }
        col = in.color.rgb * lit;
        alpha *= mask * pow(radial, 0.85);
    } else if (typeId == 1u) {
        // Blackbody cooling spark (6200K white-yellow -> 2600K orange -> 1200K deep red)
        let tHot = smoothstep(0.45, 1.0, lifeRatio);
        let tMid = smoothstep(0.15, 0.55, lifeRatio);
        let bbLow = vec3<f32>(1.5, 0.18, 0.04);
        let bbMid = vec3<f32>(4.2, 1.3, 0.18);
        let bbHi = vec3<f32>(5.5, 4.2, 2.4);
        col = mix(mix(bbLow, bbMid, tMid), bbHi, tHot);
        alpha *= pow(max(0.0, 1.0 - d), 1.6);
    } else if (typeId == 2u) {
        // Rain mist wake / water spray
        let nVal = pNoise2(relRot * 3.2 + vec2<f32>(in.seed, ubo.renderParams.z * 0.6));
        let fall = pow(max(0.0, 1.0 - d), 1.7) * (0.62 + 0.55 * nVal);
        let lit = ubo.ambientSkyColor.rgb * 0.72 + ubo.sunColor.rgb * 0.55 * clamp(ubo.sunDirIntensity.w, 0.15, 1.8);
        col = in.color.rgb * lit;
        alpha *= fall * 0.82;
    } else if (typeId == 3u) {
        // Exhaust backfire cone / Mach-disk afterburner
        let uX = clamp(in.uv.x, 0.0, 1.0);
        let taper = max(0.05, 1.0 - uX * 0.85);
        let core = 1.0 - smoothstep(0.0, taper * 0.5, abs(rel.y));
        let flicker = 0.82 + 0.18 * pHash21(vec2<f32>(floor(ubo.renderParams.z * 42.0), in.seed));
        let shock = 0.75 + 0.25 * sin(uX * 18.0);
        col = in.color.rgb * (1.2 + core * 1.4) * flicker * shock;
        alpha *= core * (1.0 - uX * 0.65);
    } else {
        // Gravel / leaf / snow debris with crisp silhouette
        let edge = 0.68 + 0.28 * sin(atan2(relRot.y, relRot.x) * 3.0 + in.seed);
        if (d > edge) {
            discard;
        }
        alpha *= 0.92;
    }

    // Soft depth fade against pre-linearized opaque scene depth
    let dims = vec2<i32>(textureDimensions(linearDepthTex));
    var depthFade = 1.0;
    if (dims.x > 1 && dims.y > 1) {
        let coord = clamp(vec2<i32>(in.clipPos.xy), vec2<i32>(0), dims - vec2<i32>(1));
        let sceneZ = textureLoad(linearDepthTex, coord, 0).r;
        depthFade = clamp((sceneZ - in.viewZ) / max(ubo.renderParams.y, 0.05), 0.0, 1.0);
    }

    return vec4<f32>(col, alpha * depthFade);
}
