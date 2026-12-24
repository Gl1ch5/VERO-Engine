#version 460

struct GpuParticle {
    vec4 pos_size;    // xyz = world pos, w = radius
    vec4 color_alpha; // rgb = HDR color, w = alpha
};

layout(std430, binding = 0) readonly buffer ParticleBuf {
    GpuParticle particles[];
};

layout(push_constant) uniform VfxPC {
    mat4 viewProj;
    vec4 camRight_aspect;
    vec4 camUp_time;
    vec4 screenSize_pad; // xy = targetW, targetH, z = depthW, w = depthH
} pc;

layout(location = 0) out vec2 vUv;
layout(location = 1) out vec4 vColor;
layout(location = 2) out float vNdcDepth;

void main() {
    const vec2 corners[6] = vec2[6](
        vec2(-1.0, -1.0), vec2( 1.0, -1.0), vec2( 1.0,  1.0),
        vec2(-1.0, -1.0), vec2( 1.0,  1.0), vec2(-1.0,  1.0)
    );
    GpuParticle pt = particles[gl_InstanceIndex];
    vec2 c = corners[gl_VertexIndex];
    vec3 worldPos = pt.pos_size.xyz
                  + pc.camRight_aspect.xyz * (c.x * pt.pos_size.w)
                  + pc.camUp_time.xyz      * (c.y * pt.pos_size.w);

    vec4 clip = pc.viewProj * vec4(worldPos, 1.0);
    // Flip Y for Vulkan clip space (since viewProj follows OpenGL +Y up NDC)
    clip.y = -clip.y;
    gl_Position = clip;
    vUv = c;
    vColor = pt.color_alpha;
    // Match gbuffer.comp non-linear depth encoding
    float zNear = 0.1, zFar = 200.0;
    float zView = max(clip.w, zNear);
    vNdcDepth = clamp((zFar * (zView - zNear)) / (zView * (zFar - zNear)), 0.0, 1.0);
}
