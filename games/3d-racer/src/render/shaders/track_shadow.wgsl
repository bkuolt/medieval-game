// Self-contained directional shadow depth shader for TrackPass barriers & elevated bridges.

struct TrackShadowUniforms {
    lightViewProj : mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> shadowUbo : TrackShadowUniforms;

struct ShadowVertexInput {
    @location(0) position : vec3<f32>,
};

@vertex
fn vs_track_shadow(in : ShadowVertexInput) -> @builtin(position) vec4<f32> {
    return shadowUbo.lightViewProj * vec4<f32>(in.position, 1.0);
}
