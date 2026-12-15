// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
#version 450

layout(set = 0, binding = 0) uniform Camera {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 lightPos;
} cam;

layout(location = 0) in vec3 fragWorldPos;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in vec4 fragColor;
layout(location = 3) in vec4 fragParams;  // x emissive, y ring, z body, w radius
layout(location = 4) in float fragRadial;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 base = fragColor.rgb;
    float alpha = fragColor.a;

    if (fragParams.y > 0.5) {
        // Ring: concentric banding from the radial coordinate, with
        // soft inner/outer edges. fragRadial runs over the annulus
        // geometry's normalised radius (inner..outer in model space
        // is encoded by the geometry itself; see renderer).
        float bands = 0.75 + 0.25 * sin(fragRadial * 90.0);
        float gap = smoothstep(0.02, 0.10, abs(fract(fragRadial * 3.0) - 0.5));
        base *= bands * (0.55 + 0.45 * gap);
        outColor = vec4(base, alpha);
        return;
    }

    if (fragParams.x > 0.5) {
        // Emissive body (the Sun): slight limb darkening only.
        vec3 viewDir = normalize(cam.cameraPos.xyz - fragWorldPos);
        float limb = clamp(dot(normalize(fragNormal), viewDir), 0.0, 1.0);
        outColor = vec4(base * (0.75 + 0.45 * limb), alpha);
        return;
    }

    // Lambert diffuse from the Sun's position plus a small ambient
    // term so night sides are visible but clearly dark.
    vec3 n = normalize(fragNormal);
    vec3 lightDir = normalize(cam.lightPos.xyz - fragWorldPos);
    float diffuse = max(dot(n, lightDir), 0.0);
    vec3 lit = base * (0.06 + 0.94 * diffuse);
    outColor = vec4(lit, alpha);
}
