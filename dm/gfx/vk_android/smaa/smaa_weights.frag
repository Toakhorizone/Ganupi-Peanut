#version 450
#extension GL_GOOGLE_include_directive : require
// GANUPI: SMAA 1x, second pass: each edge pixel's blending weights, from the edges, the areas' and the search texture. One module per quality (-DSMAA_PRESET_MEDIUM, _HIGH, _ULTRA)
layout(push_constant) uniform P {
    vec4 rt;       // the read texture: 1 / width, 1 / height, width, height
    vec4 wt;       // the same of the weights (smaa_blend.frag)
    vec2 org;      // the picture's first pixel in the window texture
    float threshold;
} pc;
#define SMAA_GLSL_4 1
#define SMAA_RT_METRICS pc.rt
#include "smaa.glsl"
layout(set = 0, binding = 0) uniform sampler2D edges;
layout(set = 0, binding = 1) uniform sampler2D area;
layout(set = 0, binding = 2) uniform sampler2D search;
layout(location = 0) out vec4 o;
void main() {
    if (texelFetch(edges, ivec2(gl_FragCoord.xy), 0).rg == vec2(0.0)) { o = vec4(0.0); return; }   // most of the picture
    vec2 uv = gl_FragCoord.xy * pc.rt.xy, pix; vec4 off[3];
    SMAABlendingWeightCalculationVS(uv, pix, off);
    o = SMAABlendingWeightCalculationPS(uv, pix, off, edges, area, search, vec4(0.0));
}
