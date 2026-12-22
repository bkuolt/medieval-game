// Circular rotating 2D arcade minimap + rival/ghost markers (mode=4) + 2D radial speed-lines (mode=5).

struct MinimapUniforms {
    centerRadiusPx : vec4<f32>, // x = cx, y = cy, z = radiusPx, w = 0
    carPose : vec4<f32>,        // x = carX, y = carZ, z = sinYaw, w = cosYaw
    mapScale : vec4<f32>,       // x = worldRangeM, y = vpW, z = vpH, w = 0
    borderColor : vec4<f32>,    // rgba
};

@group(0) @binding(0) var<uniform> ubo : MinimapUniforms;

struct MinimapVertexInput {
    @location(0) pos : vec2<f32>,
    @location(1) color : vec4<f32>,
    @location(2) mode : f32, // 0=bg, 1=context road, 2=track, 3=player arrow, 4=world marker, 5=NDC speed-line
};

struct MinimapVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) localUv : vec2<f32>,
    @location(1) color : vec4<f32>,
    @location(2) mode : f32,
};

@vertex
fn vs_minimap(in : MinimapVertexInput) -> MinimapVsOut {
    var out : MinimapVsOut;
    if (in.mode > 4.5) {
        // 2D radial speed-lines directly in clip NDC space
        out.clipPos = vec4<f32>(in.pos, 0.0, 1.0);
        out.localUv = vec2<f32>(0.0);
        out.color = in.color;
        out.mode = in.mode;
        return out;
    }

    var localUv = in.pos;
    if ((in.mode > 0.5 && in.mode < 2.5) || (in.mode > 3.5 && in.mode < 4.5)) {
        let dx = in.pos.x - ubo.carPose.x;
        let dz = in.pos.y - ubo.carPose.y;
        let sinY = ubo.carPose.z;
        let cosY = ubo.carPose.w;
        let localRight = dx * cosY + dz * sinY;
        let localFwd = dx * sinY - dz * cosY;
        localUv = vec2<f32>(localRight, -localFwd) / max(ubo.mapScale.x, 1.0);
    }

    let px = ubo.centerRadiusPx.xy + localUv * ubo.centerRadiusPx.z;
    let ndcX = (px.x / max(ubo.mapScale.y, 1.0)) * 2.0 - 1.0;
    let ndcY = 1.0 - (px.y / max(ubo.mapScale.z, 1.0)) * 2.0;

    out.clipPos = vec4<f32>(ndcX, ndcY, 0.0, 1.0);
    out.localUv = localUv;
    out.color = in.color;
    out.mode = in.mode;
    return out;
}

@fragment
fn fs_minimap(in : MinimapVsOut) -> @location(0) vec4<f32> {
    if (in.mode > 4.5) {
        return in.color;
    }

    let r = length(in.localUv);
    let aa = max(fwidth(r), 0.015);

    if (in.mode < 0.5) {
        if (r > 1.0 + aa) {
            discard;
        }
        let outerAlpha = 1.0 - smoothstep(1.0 - aa, 1.0 + aa, r);
        let ringMask = smoothstep(0.955 - aa, 0.965 + aa, r);
        let col = mix(in.color.rgb, ubo.borderColor.rgb, ringMask);
        let a = mix(in.color.a, ubo.borderColor.a, ringMask) * outerAlpha;
        return vec4<f32>(col, a);
    }

    if (in.mode < 2.5 || (in.mode > 3.5 && in.mode < 4.5)) {
        if (r > 0.96) {
            discard;
        }
        let edgeFade = 1.0 - smoothstep(0.92, 0.96, r);
        return vec4<f32>(in.color.rgb, in.color.a * edgeFade);
    }

    return in.color;
}
