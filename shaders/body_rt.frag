// Solar System Simulator -- GPL-3.0-or-later. See LICENSE.
// Body fragment shader with optional ray-traced shadows:
// a shadow ray is traced from each lit surface point toward the
// Sun through the top-level acceleration structure containing
// every body; if another body blocks it, the point is in shadow
// (eclipses and moon shadows). Requires VK_KHR_ray_query.
#version 460
#extension GL_EXT_ray_query : require

layout(set = 0, binding = 0) uniform Camera {
    mat4 viewProj;
    vec4 cameraPos;
    vec4 lightPos;   // xyz Sun position (scene AU), w Sun visual radius
} cam;
layout(set = 0, binding = 1) uniform accelerationStructureEXT tlas;

layout(location = 0) in vec3 fragWorldPos;
layout(location = 1) in vec3 fragNormal;
layout(location = 2) in vec4 fragColor;
layout(location = 3) in vec4 fragParams;  // x emissive, y ring, z body index, w visual radius
layout(location = 4) in float fragRadial;

layout(location = 0) out vec4 outColor;

void main() {
    vec3 base = fragColor.rgb;
    float alpha = fragColor.a;
    if (fragParams.y > 0.5) {  // ring (not ray-traced)
        float bands = 0.75 + 0.25 * sin(fragRadial * 90.0);
        float gap = smoothstep(0.02, 0.10, abs(fract(fragRadial * 3.0) - 0.5));
        outColor = vec4(base * bands * (0.55 + 0.45 * gap), alpha);
        return;
    }
    if (fragParams.x > 0.5) {  // emissive Sun
        vec3 viewDir = normalize(cam.cameraPos.xyz - fragWorldPos);
        float limb = clamp(dot(normalize(fragNormal), viewDir), 0.0, 1.0);
        outColor = vec4(base * (0.75 + 0.45 * limb), alpha);
        return;
    }
    vec3 n = normalize(fragNormal);
    vec3 toLight = cam.lightPos.xyz - fragWorldPos;
    float lightDist = length(toLight);
    vec3 lightDir = toLight / lightDist;
    float diffuse = max(dot(n, lightDir), 0.0);

    float shadow = 1.0;
    if (diffuse > 0.0) {
        // Offset along the normal to avoid self-intersection acne;
        // stop just short of the Sun's visual surface so the Sun
        // itself does not shadow everything.
        vec3 origin = fragWorldPos + n * fragParams.w * 0.02;
        float tMax = max(lightDist - cam.lightPos.w * 1.05, 0.0);
        rayQueryEXT rq;
        rayQueryInitializeEXT(rq, tlas,
                              gl_RayFlagsTerminateOnFirstHitEXT |
                                  gl_RayFlagsOpaqueEXT,
                              0xFF, origin, fragParams.w * 0.01,
                              lightDir, tMax);
        while (rayQueryProceedEXT(rq)) {}
        if (rayQueryGetIntersectionTypeEXT(rq, true) !=
            gl_RayQueryCommittedIntersectionNoneEXT) {
            int hitBody = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true);
            if (hitBody != int(fragParams.z + 0.5)) shadow = 0.0;
        }
    }
    vec3 lit = base * (0.06 + 0.94 * diffuse * shadow);
    outColor = vec4(lit, alpha);
}
