// PEANUTS: filter compatibility for direct combined samplers, using the final view's optimal-tiling format features.
#pragma once
#include "../nvn/nvn_obj.h"

// VkFormatFeatureFlagBits, asserted by vka_tex.c so the host test doesn't need Vulkan headers.
enum { VKSF_LINEAR = 0x1000, VKSF_MINMAX = 0x10000 };

static inline unsigned vksf_required(const samp_par *p, int device_minmax) {
    if ((p->minf == NVN_MIN_FILTER_NEAREST || p->minf == NVN_MIN_FILTER_NEAREST_MIPMAP_NEAREST) &&
        p->magf != NVN_MAG_FILTER_LINEAR && !(p->aniso > 1)) return 0;
    if (device_minmax && (p->reduction == NVN_SAMPLER_REDUCTION_MIN || p->reduction == NVN_SAMPLER_REDUCTION_MAX)) return VKSF_MINMAX;
    return p->cmp_mode == NVN_COMPARE_MODE_COMPARE_R_TO_TEXTURE ? 0 : VKSF_LINEAR;
}

// Keep mip access (and the caller's LOD range and bias), but do not interpolate within or across mip levels.
static inline void vksf_nearest(samp_par *p) {
    p->minf = p->minf >= NVN_MIN_FILTER_NEAREST_MIPMAP_NEAREST ? NVN_MIN_FILTER_NEAREST_MIPMAP_NEAREST : NVN_MIN_FILTER_NEAREST;
    p->magf = NVN_MAG_FILTER_NEAREST;
    p->aniso = 1;
}

// GANUPI: a texture or a view of the RECTANGLE target is sampled at texel coordinates, not at 0 to 1 (GLSL's sampler2DRect). The shader's instruction is the same: the Switch keeps the
// choice in the texture's header, Vulkan in the sampler (unnormalizedCoordinates), so such a texture gets the guest sampler with VKSF_RECT set in its reduction byte, in the
// terms Vulkan allows with it: one filter, level 0, clamped at the edge or to the border, no comparison, no anisotropy
enum { VKSF_RECT = 0x80 };
static inline void vksf_rect(samp_par *p) {
    p->minf = p->magf == NVN_MAG_FILTER_LINEAR ? NVN_MIN_FILTER_LINEAR : NVN_MIN_FILTER_NEAREST;
    if (p->ws != NVN_WRAP_MODE_CLAMP_TO_BORDER) p->ws = NVN_WRAP_MODE_CLAMP_TO_EDGE;
    if (p->wt != NVN_WRAP_MODE_CLAMP_TO_BORDER) p->wt = NVN_WRAP_MODE_CLAMP_TO_EDGE;
    p->wr = NVN_WRAP_MODE_CLAMP_TO_EDGE;
    p->cmp_mode = NVN_COMPARE_MODE_NONE; p->lod_min = p->lod_max = p->lod_bias = 0; p->aniso = 1;
    p->reduction |= VKSF_RECT;
}
