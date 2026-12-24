// GANUPI: DM_VK_ANISO=<n>, sharper textures at a slant (roads, floors, grass, walls seen along their length) without a larger picture: a sampler the game made for the
// surfaces of its world takes n texels along the slant where the game asked for fewer. The game's own number stays when it is higher.
// Which samplers: smooth in every direction (linear within a level, a mip chain read by level) and repeating in one direction at least, or already anisotropic. A sampler
// that clamps both ways and has no anisotropy of its own is left alone: that is how full-screen passes and texture atlases are read, where wider reads cost time or bring
// in a neighbor's texels. Also left alone: comparisons (shadow maps), min / max reductions (depth pyramids) and samplers pinned to one level (blur and bloom chains).
#pragma once
#include "../nvn/nvn_obj.h"

static inline int vkan_repeats(int w) { return w == NVN_WRAP_MODE_REPEAT || w == NVN_WRAP_MODE_MIRRORED_REPEAT; }
static inline int vkan_surface(const samp_par *p) {
    if (p->cmp_mode == NVN_COMPARE_MODE_COMPARE_R_TO_TEXTURE || p->reduction) return 0;
    if (p->magf != NVN_MAG_FILTER_LINEAR || (p->minf != NVN_MIN_FILTER_LINEAR_MIPMAP_NEAREST && p->minf != NVN_MIN_FILTER_LINEAR_MIPMAP_LINEAR)) return 0;
    if (!(p->lod_max > p->lod_min) || p->lod_max < 1) return 0;
    return p->aniso > 1 || vkan_repeats(p->ws) || vkan_repeats(p->wt);
}
// The anisotropy a sampler is made with: the game's, or want for a surface's sampler that has less (want 0 or 1: always the game's)
static inline float vkan_of(const samp_par *p, int want) { return want > 1 && p->aniso < (float)want && vkan_surface(p) ? (float)want : p->aniso; }
