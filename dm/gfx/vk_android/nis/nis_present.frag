#version 450
// GANUPI: NVIDIA Image Scaling (NVScaler, NIS SDK v1.0.3) as the present's one-pass scaling step (vka_present.c nis_copy, DM_VK_PRESENT_NIS), ported from
// NIS/NIS_Scaler.h and NIS/NIS_Config.h (https://github.com/NVIDIAGameWorks/NVIDIAImageScaling) to a fragment shader for mobile GPUs, under its licence:
//
// The MIT License(MIT)
//
// Copyright(c) 2022 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of
// this software and associated documentation files(the "Software"), to deal in
// the Software without restriction, including without limitation the rights to
// use, copy, modify, merge, publish, distribute, sublicense, and / or sell copies of
// the Software, and to permit persons to whom the Software is furnished to do so,
// subject to the following conditions :
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
// FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE AUTHORS OR
// COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
// IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
// CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// What changed for Adreno (the arithmetic is NVScaler's, SDR, sharpness 0.5): NVIDIA's compute shader loads a tile of luma and an edge map into shared memory
// per 32x24 block; here each output pixel is one fragment of the swapchain pass (as sgsr_present.frag: fsr.vert's covering triangle, the same push constants), so
// there is no intermediate image and no second pass. Its 6x6 luma support comes from 27 gathers (red, green and blue of 9 2x2 quads) turned to luma four at a time,
// the four edge-map vectors around it are made from that support in registers, and the 64-phase scaler and USM filter banks (NIS_Config.h coef_scale, coef_usm:
// their 6 used taps) are a small uniform buffer, read as two vec4 per phase, so each 6-tap filter is two dot products. Nothing loops, so the support stays in registers. The math runs in mediump (half
// precision on Adreno), the coordinates in highp. The directional filters run only where the edge map asks for them, as NVIDIA's.
// The swapchain pixel q is turned back to the letterbox pixel by q.x * m.xy + q.y * m.zw + t, and the letterbox's own l in 0..1 to the texture coordinate
// uv.xy + l * uv.zw (uv.w < 0: the texture is stored bottom-up): the filter works in the texture's own texel space either way.
precision mediump float;
precision highp int;
layout(set = 0, binding = 0) uniform mediump sampler2D ps0;
layout(push_constant) uniform P {
    ivec4 m; ivec2 t;
    highp vec2 size;          // the letterbox in pixels (dw, dh)
    highp vec4 uv;            // texture coordinates = uv.xy + l * uv.zw
    highp vec4 ViewportInfo;  // 1 / texture width, 1 / texture height, texture width, texture height
} pc;
layout(location = 0) out vec4 o;

// NVScalerUpdateConfig (NIS_Config.h) for SDR at sharpness 0.5 (sharpen_slider 0)
const float kDetectRatio = 2.0 * 1127.0 / 1024.0;
const float kDetectThres = 64.0 / 1024.0;
const float kMinContrastRatio = 2.0;
const float kRatioNorm = 1.0 / (10.0 - 2.0);
const float kContrastBoost = 1.0;
const float kEps = 1.0 / 255.0;
const float kSharpStartY = 0.45;
const float kSharpScaleY = 1.0 / (0.9 - 0.45);
const float kSharpStrengthMin = 0.4;
const float kSharpStrengthScale = 1.6 - 0.4;
const float kSharpLimitMin = 0.14;
const float kSharpLimitScale = 0.5 - 0.14;
const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);

// NIS_Config.h coef_scale and coef_usm in a uniform buffer (vka_present_nis.h vka_nis_coef, made once by nis_ready): taps 0..3 of each of the 64 phases in *a,
// taps 4..5 in *b.xy. Uniform reads with a dynamic phase index stay in the GPU's constant memory, where a constant array would be copied per invocation
layout(std140, set = 0, binding = 1) uniform C { vec4 CSa[64]; vec4 CSb[64]; vec4 CUa[64]; vec4 CUb[64]; };

float Y[6][6];   // the luma support: rows (y) then columns (x); [2][2] is the texel at or left of / above the sample

vec4 edgeMap(int i, int j) {   // NIS_Scaler.h GetEdgeMap over Y[i..i+2][j..j+2]
    float g_0 = abs(Y[i][j] + Y[i][j + 1] + Y[i][j + 2] - Y[i + 2][j] - Y[i + 2][j + 1] - Y[i + 2][j + 2]);
    float g_45 = abs(Y[i + 1][j] + Y[i][j] + Y[i][j + 1] - Y[i + 2][j + 1] - Y[i + 2][j + 2] - Y[i + 1][j + 2]);
    float g_90 = abs(Y[i][j] + Y[i + 1][j] + Y[i + 2][j] - Y[i][j + 2] - Y[i + 1][j + 2] - Y[i + 2][j + 2]);
    float g_135 = abs(Y[i + 1][j] + Y[i + 2][j] + Y[i + 2][j + 1] - Y[i][j + 1] - Y[i][j + 2] - Y[i + 1][j + 2]);
    float g_0_90_max = max(g_0, g_90), g_0_90_min = min(g_0, g_90);
    float g_45_135_max = max(g_45, g_135), g_45_135_min = min(g_45, g_135);
    if (g_0_90_max + g_45_135_max == 0.0) return vec4(0.0);
    float e_0_90 = min(g_0_90_max / (g_0_90_max + g_45_135_max), 1.0);
    float e_45_135 = 1.0 - e_0_90;
    bool c_0_90 = (g_0_90_max > g_0_90_min * kDetectRatio) && (g_0_90_max > kDetectThres) && (g_0_90_max > g_45_135_min);
    bool c_45_135 = (g_45_135_max > g_45_135_min * kDetectRatio) && (g_45_135_max > kDetectThres) && (g_45_135_max > g_0_90_min);
    bool c_g_0_90 = g_0_90_max == g_0;
    bool c_g_45_135 = g_45_135_max == g_45;
    float f_e_0_90 = (c_0_90 && c_45_135) ? e_0_90 : 1.0;
    float f_e_45_135 = (c_0_90 && c_45_135) ? e_45_135 : 1.0;
    return vec4((c_0_90 && c_g_0_90) ? f_e_0_90 : 0.0, (c_0_90 && !c_g_0_90) ? f_e_0_90 : 0.0,
                (c_45_135 && c_g_45_135) ? f_e_45_135 : 0.0, (c_45_135 && !c_g_45_135) ? f_e_45_135 : 0.0);
}

float calcLTI(float p0, float p1, float p2, float p3, float p4, float p5, int phase) {   // NIS_Scaler.h CalcLTI
    bool selector = phase <= 32;
    float sel = selector ? p0 : p3;
    float a_min = min(min(p1, p2), sel), a_max = max(max(p1, p2), sel);
    sel = selector ? p2 : p5;
    float b_min = min(min(p3, p4), sel), b_max = max(max(p3, p4), sel);
    float a_cont = a_max - a_min, b_cont = b_max - b_min;
    float cont_ratio = max(a_cont, b_cont) / (min(a_cont, b_cont) + kEps);
    return (1.0 - clamp((cont_ratio - kMinContrastRatio) * kRatioNorm, 0.0, 1.0)) * kContrastBoost;
}

float evalPoly6(vec4 a, vec2 b, int phase) {   // NIS_Scaler.h EvalPoly6 over the six taps (a.xyzw, b.xy)
    float sy = dot(CSa[phase], a) + dot(CSb[phase].xy, b);
    float y_usm = dot(CUa[phase], a) + dot(CUb[phase].xy, b);
    float y_scale = 1.0 - clamp((sy - kSharpStartY) * kSharpScaleY, 0.0, 1.0);
    y_usm *= y_scale * kSharpStrengthScale + kSharpStrengthMin;
    float lim = (y_scale * kSharpLimitScale + kSharpLimitMin) * sy;
    y_usm = clamp(y_usm, -lim, lim);
    y_usm *= calcLTI(a.x, a.y, a.z, a.w, b.x, b.y, phase);
    return sy + y_usm;
}

float filterNormal(int px, int py) {   // NIS_Scaler.h FilterNormal: the 6x6 separable scaler (written out: no loop, so Y stays in registers)
    vec4 cya = CSa[py]; vec2 cyb = CSb[py].xy;
#define NIS_COL(j) (dot(cya, vec4(Y[0][j], Y[1][j], Y[2][j], Y[3][j])) + dot(cyb, vec2(Y[4][j], Y[5][j])))
    return dot(CSa[px], vec4(NIS_COL(0), NIS_COL(1), NIS_COL(2), NIS_COL(3))) + dot(CSb[px].xy, vec2(NIS_COL(4), NIS_COL(5)));
#undef NIS_COL
}

int phaseOf(float f) { return min(int(f * 64.0), 63); }

float addDirFilters(float fx, float fy, int fxi, int fyi, vec4 w) {   // NIS_Scaler.h AddDirFilters
    float f = 0.0;
    if (w.x > 0.0) {   // 0 deg
        f += evalPoly6(mix(vec4(Y[0][2], Y[1][2], Y[2][2], Y[3][2]), vec4(Y[0][3], Y[1][3], Y[2][3], Y[3][3]), fx),
                       mix(vec2(Y[4][2], Y[5][2]), vec2(Y[4][3], Y[5][3]), fx), fyi) * w.x;
    }
    if (w.y > 0.0) {   // 90 deg
        f += evalPoly6(mix(vec4(Y[2][0], Y[2][1], Y[2][2], Y[2][3]), vec4(Y[3][0], Y[3][1], Y[3][2], Y[3][3]), fy),
                       mix(vec2(Y[2][4], Y[2][5]), vec2(Y[3][4], Y[3][5]), fy), fxi) * w.y;
    }
    if (w.z > 0.0) {   // 45 deg
        float pb = 0.5 + 0.5 * (fx - fy);
        float t[7];
        t[1] = mix(Y[2][1], Y[1][2], pb);
        t[3] = mix(Y[3][2], Y[2][3], pb);
        t[5] = mix(Y[4][3], Y[3][4], pb);
        pb -= 0.5;
        bool s = pb >= 0.0; float ab = abs(pb);
        t[0] = mix(Y[1][1], s ? Y[0][2] : Y[2][0], ab);
        t[2] = mix(Y[2][2], s ? Y[1][3] : Y[3][1], ab);
        t[4] = mix(Y[3][3], s ? Y[2][4] : Y[4][2], ab);
        t[6] = mix(Y[4][4], s ? Y[3][5] : Y[5][3], ab);
        float pp = fx + fy;
        if (pp >= 1.0) { f += evalPoly6(vec4(t[1], t[2], t[3], t[4]), vec2(t[5], t[6]), phaseOf(pp - 1.0)) * w.z; }
        else           { f += evalPoly6(vec4(t[0], t[1], t[2], t[3]), vec2(t[4], t[5]), phaseOf(pp)) * w.z; }
    }
    if (w.w > 0.0) {   // 135 deg
        float pb = 0.5 * (fx + fy);
        float t[7];
        t[1] = mix(Y[3][1], Y[4][2], pb);
        t[3] = mix(Y[2][2], Y[3][3], pb);
        t[5] = mix(Y[1][3], Y[2][4], pb);
        pb -= 0.5;
        bool s = pb >= 0.0; float ab = abs(pb);
        t[0] = mix(Y[4][1], s ? Y[5][2] : Y[3][0], ab);
        t[2] = mix(Y[3][2], s ? Y[4][3] : Y[2][1], ab);
        t[4] = mix(Y[2][3], s ? Y[3][4] : Y[1][2], ab);
        t[6] = mix(Y[1][4], s ? Y[2][5] : Y[0][3], ab);
        float pp = 1.0 + (fx - fy);
        if (pp >= 1.0) { f += evalPoly6(vec4(t[1], t[2], t[3], t[4]), vec2(t[5], t[6]), phaseOf(pp - 1.0)) * w.w; }
        else           { f += evalPoly6(vec4(t[0], t[1], t[2], t[3]), vec2(t[4], t[5]), phaseOf(pp)) * w.w; }
    }
    return f;
}

void main() {
    ivec2 q = ivec2(gl_FragCoord.xy);
    highp vec2 lp = vec2(q.x * pc.m.xy + q.y * pc.m.zw + pc.t) + 0.5;
    highp vec2 tc = pc.uv.xy + (lp / pc.size) * pc.uv.zw;
    highp vec2 src = tc * pc.ViewportInfo.zw - 0.5;   // NVScaler's srcX, srcY: texel centres at integers
    highp vec2 fl = floor(src);
    vec2 fr = vec2(src - fl);
    // Y from 9 quads: the quad whose top-left texel is fl - 2 + (bx, by) is gathered at that texel's far corner, (fl - 1 + (bx, by)) in texels
    highp vec2 g0 = (fl - 1.0) * pc.ViewportInfo.xy, gs = 2.0 * pc.ViewportInfo.xy;
#define NIS_QUAD(bx, by) { highp vec2 g = g0 + vec2(bx / 2, by / 2) * gs; \
        vec4 l = kLuma.x * textureGather(ps0, g, 0) + kLuma.y * textureGather(ps0, g, 1) + kLuma.z * textureGather(ps0, g, 2); \
        Y[by][bx] = l.w; Y[by][bx + 1] = l.z; Y[by + 1][bx] = l.x; Y[by + 1][bx + 1] = l.y; }
    NIS_QUAD(0, 0) NIS_QUAD(2, 0) NIS_QUAD(4, 0)
    NIS_QUAD(0, 2) NIS_QUAD(2, 2) NIS_QUAD(4, 2)
    NIS_QUAD(0, 4) NIS_QUAD(2, 4) NIS_QUAD(4, 4)
#undef NIS_QUAD
    // the edge map's four vectors around the sample (NVScaler's edge[2][2], centred on Y[2..3][2..3]), bilinear in the phase
    vec4 w = mix(mix(edgeMap(1, 1), edgeMap(1, 2), fr.x), mix(edgeMap(2, 1), edgeMap(2, 2), fr.x), fr.y);
    int fxi = phaseOf(fr.x), fyi = phaseOf(fr.y);
    float opY = filterNormal(fxi, fyi) * (1.0 - w.x - w.y - w.z - w.w) + addDirFilters(fr.x, fr.y, fxi, fyi, w);
    vec3 op = textureLod(ps0, tc, 0.0).rgb;   // the bilinear tap for chroma, moved to the new luma
    op += opY - dot(kLuma, op);
    o = vec4(clamp(op, 0.0, 1.0), 1.0);
}
