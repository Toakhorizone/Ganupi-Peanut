#version 450
#extension GL_GOOGLE_include_directive : require
// GANUPI: SMAA 1x, third pass: each pixel mixed with its neighbour across the edge by the weights: smaa.glsl's SMAANeighborhoodBlendingPS, with the weights' pixels fetched
// (a pixel past the last has none) and the picture read at its place in the window texture
layout(push_constant) uniform P {
    vec4 rt;       // the read texture: 1 / width, 1 / height, width, height
    vec4 wt;       // the same of the weights (smaa_blend.frag)
    vec2 org;      // the picture's first pixel in the window texture
    float threshold;
} pc;
layout(set = 0, binding = 0) uniform sampler2D color;
layout(set = 0, binding = 1) uniform sampler2D weights;
layout(location = 0) out vec4 o;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy), last = ivec2(pc.wt.zw) - 1;
    vec2 uv = (gl_FragCoord.xy + pc.org) * pc.rt.xy;
    vec4 a = vec4(p.x < last.x ? texelFetch(weights, p + ivec2(1, 0), 0).a : 0.0, p.y < last.y ? texelFetch(weights, p + ivec2(0, 1), 0).g : 0.0, 0.0, 0.0);   // right, bottom
    a.wz = texelFetch(weights, p, 0).xz;   // top, left
    if (dot(a, vec4(1.0)) < 1e-5) { o = textureLod(color, uv, 0.0); return; }
    bool h = max(a.x, a.z) > max(a.y, a.w);   // the horizontal ones are the larger
    vec4 off = h ? vec4(a.x, 0.0, a.z, 0.0) : vec4(0.0, a.y, 0.0, a.w);
    vec2 w = h ? a.xz : a.yw;
    w /= w.x + w.y;
    vec4 c = off * vec4(pc.rt.xy, -pc.rt.xy) + uv.xyxy;
    o = w.x * textureLod(color, c.xy, 0.0) + w.y * textureLod(color, c.zw, 0.0);
}
