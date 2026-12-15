// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#version 450

layout(location = 0) in vec3 inPosition;  // scene AU
layout(location = 1) in vec4 inColor;     // rgba, alpha fades with age

layout(set = 0, binding = 0) uniform Camera {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 lightPos;
} cam;

layout(location = 0) out vec4 fragColor;

void main() {
    fragColor = inColor;
    gl_Position = cam.viewProj * vec4(inPosition, 1.0);
    gl_PointSize = 1.5;  // used by the starfield point pipeline
}
