sttruct RingVertexInput {
    @location(0) position : vec3<f32>,
    @location(1) normal : vec3<f32>,
    @location(2) tangent : vec4<f32>,
    @location(3) uv : vec2<f32>,
};

struct RingUniforms {
    viewProj : mat4x4<f32>,
    centerRadiusTime : vec4<f32>, // xyz = center, w = radius
    color : vec4<f32>,            // rgb = ring color, a = timeSec
};

@group(0) @binding(0) var<uniform> ringUbo : RingUniforms;

struct RingVsOut {
    @builtin(position) clipPos : vec4<f32>,
    @location(0) localXz : vec2<f32>,
};

@vertex
fn vs_ring(in : RingVertexInput) -> RingVsOut {
    var out : RingVsOut;
    let radius = ringUbo.centerRadiusTime.w;
    let worldPos = ringUbo.centerRadiusTime.xyz + vec3<f32>(in.position.x * radius, 0.0, in.position.z * radius);
    out.clipPos = ringUbo.viewProj * vec4<f32>(worldPos, 1.0);
    out.localXz = in.position.xz;
    return out;
}

@fragment
fn fs_ring(in : RingVsOut) -> @location(0) vec4<f32> {
    let r = length(in.localXz);
    let aa = max(fwidth(r), 0.008);
    let band = smoothstep(0.825 - aa, 0.825 + aa, r) * (1.0 - smoothstep(0.965 - aa, 0.965 + aa, r));
    if (band <= 0.01) {
        discard;
    }

    let angle = atan2(in.localXz.y, in.localXz.x) + ringUbo.color.a * 0.75;
    let arc = smoothstep(0.15, 0.35, abs(sin(angle * 2.0)));
    let pulse = 0.85 + 0.15 * sin(ringUbo.color.a * 3.5);
    return vec4<f32>(ringUbo.color.rgb * (1.4 * pulse), band * arc * 0.90);
}
