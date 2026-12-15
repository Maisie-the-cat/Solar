#pragma once
// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
//
// *** UNVERIFIED ***
// This Metal backend was written on a Linux machine with no Apple
// SDK, no Metal compiler and no macOS hardware. It has never been
// compiled, linked or run. Treat every line as a draft to be
// checked on a real Mac before trusting it. See README-metal.md.
//
// Metal Shading Language (MSL) source for the Metal renderer,
// compiled at runtime with -[MTLDevice newLibraryWithSource:...].
// It mirrors shaders/body.vert, shaders/body.frag,
// shaders/trail.vert and shaders/trail.frag so the Metal and
// Vulkan backends produce the same picture:
//
//   bodyVertex/bodyFragment   lit spheres (instanced) and rings
//   trailVertex/trailFragment orbit trails (line strips) and the
//                             starfield (points, same pipeline
//                             family, different primitive type)
//
// Buffer index contract with metal_renderer.mm:
//   vertex buffer(0)   geometry, via the MTLVertexDescriptor
//   vertex buffer(1)   Uniforms
//   vertex buffer(2)   Instance array (body pipeline only)
//   fragment buffer(1) Uniforms
//
// The C++ mirrors of Uniforms/Instance live in metal_renderer.mm
// and are size-checked with static_assert. Layout rules relied on:
// float4x4 is 64 bytes, 16-byte aligned, column-major (matching
// Matrix4x4::toFloatArray()); float4 is 16 bytes. No float3 appears
// in a uniform/instance struct, so no padding surprises.

inline constexpr const char* kSolarMetalShaderSource = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct Uniforms {
    float4x4 viewProj;
    float4 cameraPos;  // xyz scene AU
    float4 lightPos;   // xyz scene AU (the Sun)
};

struct Instance {
    float4x4 model;
    float4 color;   // rgb, a = opacity
    float4 params;  // x = emissive (0/1), y = ring shading (0/1)
};

// ---- Bodies and rings -------------------------------------------

struct BodyVertexIn {
    float3 position [[attribute(0)]];  // unit sphere / ring plane
    float3 normal [[attribute(1)]];
};

struct BodyVertexOut {
    float4 position [[position]];
    float3 worldPos;
    float3 normal;
    float4 color;
    float2 params;
    float radial;  // ring radius factor
};

vertex BodyVertexOut bodyVertex(
    BodyVertexIn in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]],
    constant Instance* instances [[buffer(2)]],
    uint instanceId [[instance_id]])
{
    const Instance instance = instances[instanceId];
    const float4 world = instance.model * float4(in.position, 1.0);

    BodyVertexOut out;
    out.position = uniforms.viewProj * world;
    out.worldPos = world.xyz;
    // Model matrices here are translation * rotation * uniform
    // scale, so the upper 3x3 (renormalised) is a correct normal
    // transform, exactly as in body.vert.
    const float3x3 model3x3 = float3x3(instance.model[0].xyz,
                                       instance.model[1].xyz,
                                       instance.model[2].xyz);
    out.normal = normalize(model3x3 * in.normal);
    out.color = instance.color;
    out.params = instance.params.xy;
    out.radial = length(in.position.xz);
    return out;
}

fragment float4 bodyFragment(
    BodyVertexOut in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    float3 base = in.color.rgb;
    const float alpha = in.color.a;

    if (in.params.y > 0.5) {
        // Ring: concentric banding from the radial coordinate,
        // with soft inner/outer edges. Same formula as body.frag.
        const float bands = 0.75 + 0.25 * sin(in.radial * 90.0);
        const float gap =
            smoothstep(0.02, 0.10, abs(fract(in.radial * 3.0) - 0.5));
        base *= bands * (0.55 + 0.45 * gap);
        return float4(base, alpha);
    }

    if (in.params.x > 0.5) {
        // Emissive body (the Sun): slight limb darkening only.
        const float3 viewDir =
            normalize(uniforms.cameraPos.xyz - in.worldPos);
        const float limb =
            clamp(dot(normalize(in.normal), viewDir), 0.0, 1.0);
        return float4(base * (0.75 + 0.45 * limb), alpha);
    }

    // Lambert diffuse from the Sun's position plus a small ambient
    // term so night sides are visible but clearly dark.
    const float3 n = normalize(in.normal);
    const float3 lightDir = normalize(uniforms.lightPos.xyz - in.worldPos);
    const float diffuse = max(dot(n, lightDir), 0.0);
    const float3 lit = base * (0.06 + 0.94 * diffuse);
    return float4(lit, alpha);
}

// ---- Trails and starfield ----------------------------------------

struct TrailVertexIn {
    float3 position [[attribute(0)]];  // scene AU
    float4 color [[attribute(1)]];     // rgba, alpha fades with age
};

struct TrailVertexOut {
    float4 position [[position]];
    float4 color;
    float pointSize [[point_size]];  // starfield only; ignored for lines
};

vertex TrailVertexOut trailVertex(
    TrailVertexIn in [[stage_in]],
    constant Uniforms& uniforms [[buffer(1)]])
{
    TrailVertexOut out;
    out.position = uniforms.viewProj * float4(in.position, 1.0);
    out.color = in.color;
    out.pointSize = 1.5;  // matches gl_PointSize in trail.vert
    return out;
}

fragment float4 trailFragment(TrailVertexOut in [[stage_in]])
{
    return in.color;
}
)MSL";
