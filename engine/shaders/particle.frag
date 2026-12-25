#version 460

layout(r32f, binding = 1) readonly  uniform image2D gDepth;
layout(r8,   binding = 2) writeonly uniform image2D gReactiveMask;

layout(push_constant) uniform VfxPC {
    mat4 viewProj;
    vec4 camRight_aspect;
    vec4 camUp_time;
    vec4 screenSize_pad; // xy = targetW, targetH, z = depthW, w = depthH
} pc;

layout(location = 0) in vec2 vUv;
layout(location = 1) in vec4 vColor;
layout(location = 2) in float vNdcDepth;

layout(location = 0) out vec4 outHdrColor;

void main() {
    float r2 = dot(vUv, vUv);
    if (r2 > 1.0) discard;

    // Soft depth test against G-Buffer depth
    vec2 uv = gl_FragCoord.xy / max(pc.screenSize_pad.xy, vec2(1.0));
    ivec2 dDims = ivec2(pc.screenSize_pad.zw);
    ivec2 dPx = clamp(ivec2(uv * vec2(dDims)), ivec2(0), max(dDims - 1, ivec2(0)));
    float sceneDepth = imageLoad(gDepth, dPx).r;
    if (vNdcDepth > sceneDepth + 0.0005) discard;
    float softFade = clamp((sceneDepth - vNdcDepth) * 250.0, 0.0, 1.0);

    float radial = exp(-r2 * 3.8) * (1.0 - r2);
    float alpha = clamp(vColor.a * radial * softFade, 0.0, 1.0);
    if (alpha < 0.01) discard;

    // Write high reactive mask weight so DLSS RR keeps particles razor sharp without ghosting
    if (alpha > 0.06) {
        imageStore(gReactiveMask, dPx, vec4(0.85, 0.0, 0.0, 0.0));
    }

    outHdrColor = vec4(vColor.rgb, alpha);
}
