// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#version 450

layout(location = 0) in vec3 inPosition;  // unit sphere / ring plane
layout(location = 1) in vec3 inNormal;

layout(set = 0, binding = 0) uniform Camera {
    mat4 viewProj;
    vec4 cameraPos;   // xyz scene AU
    vec4 lightPos;    // xyz scene AU (the Sun)
} cam;

layout(push_constant) uniform Push {
    mat4 model;
    vec4 color;       // rgb, a = opacity
    vec4 params;      // x = emissive (0/1), y = ring shading (0/1)
} push;

layout(location = 0) out vec3 fragWorldPos;
layout(location = 1) out vec3 fragNormal;
layout(location = 2) out vec4 fragColor;
layout(location = 3) out vec2 fragParams;
layout(location = 4) out float fragRadial;  // ring radius factor

void main() {
    vec4 world = push.model * vec4(inPosition, 1.0);
    fragWorldPos = world.xyz;
    fragNormal = normalize(mat3(push.model) * inNormal);
    fragColor = push.color;
    fragParams = push.params.xy;
    fragRadial = length(inPosition.xz);
    gl_Position = cam.viewProj * world;
}
