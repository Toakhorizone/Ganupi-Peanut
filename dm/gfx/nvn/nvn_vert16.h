// GANUPI: NVN2 takes 32 vertex attributes and 32 vertex streams a bind; the replay has 16. Fast Fusion binds its whole arrays of 32 before every model, the unused ones at their
// defaults (all zero bits: nvn_obj.h va_st, vs_st). Refused, every model was drawn with the attributes of the draw before (2026-12-25). The first 16 are bound, and one that is set
// past them is told to the caller (a red line). Checked by dm/host/tests/t_nvn_vert16.c
#ifndef NVN_VERT16_H
#define NVN_VERT16_H
#include <stddef.h>
#include <stdint.h>
enum { NVN_VERT_MAX = 16, NVN2_VERT_MAX = 32 };
// → how many of the n states to bind (n itself up to 16, 16 for an array of up to 32, -1 for a count neither takes); *past: the first state past the replay's 16 that is not at its default, or -1
static inline int nvn_vert16(int n, const void *states, size_t size, int *past) {
    *past = -1;
    if (n < 0 || n > NVN2_VERT_MAX) return -1;
    for (int i = NVN_VERT_MAX; i < n && *past < 0; i++)
        for (size_t k = 0; k < size; k++) if (((const uint8_t *)states)[(size_t)i * size + k]) { *past = i; break; }
    return n < NVN_VERT_MAX ? n : NVN_VERT_MAX;
}
#endif
