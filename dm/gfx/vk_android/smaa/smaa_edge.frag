#version 450
#extension GL_GOOGLE_include_directive : require
// GANUPI: SMAA 1x, first pass (vka_smaa.inc, DM_VK_SMAA): the picture's edges by colour, into an RG8 image of the picture's size. The algorithm is smaa.glsl, unchanged
// (Jimenez et al., MIT); its vertex shader's offsets are worked out here, since the passes share fsr.vert's covering triangle. No discard: the target is not cleared
layout(push_constant) uniform P {
    vec4 rt;       // the read texture: 1 / width, 1 / height, width, height
    vec4 wt;       // the same of the weights (smaa_blend.frag)
    vec2 org;      // the picture's first pixel in the window texture
    float threshold;
} pc;
#define SMAA_GLSL_4 1
#define SMAA_RT_METRICS pc.rt
#define SMAA_THRESHOLD pc.threshold
#include "smaa.glsl"
layout(set = 0, binding = 0) uniform sampler2D color;
layout(location = 0) out vec2 o;
void main() {
    vec2 uv = (gl_FragCoord.xy + pc.org) * pc.rt.xy; vec4 off[3];
    SMAAEdgeDetectionVS(uv, off);
    o = max(SMAAColorEdgeDetectionPS(uv, off, color), vec2(0.0));
}
