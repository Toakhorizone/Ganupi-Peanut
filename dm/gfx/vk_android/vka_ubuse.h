// GANUPI: how much of each uniform buffer a module reads (vka_shader.c ub_scan, vka_draw.c ubo_desc). A draw whose uniform buffer has an inline update deferred over it
// binds a copy (vka_ub_defer.h), and the copy was the whole range the game bound: Ori and the Will of the Wisps made 1,400 a frame, 750 of them of 4-16 KiB, 5.5 MB, for
// shaders that read a few hundred bytes. Pure C, no Vulkan: checked by dm/host/tests/t_android_ubuse.c.
// The translated shaders read a buffer as a block of one array (vec4 data[N]) by access chains straight from the variable: member, element, component. The bytes used end
// with the highest constant element. Anything else that names the variable (an element that is no constant, the variable loaded, copied or passed on, a pointer made
// from a pointer) means the whole range.
#pragma once
#include <stdint.h>
#include <stdlib.h>

enum { VKUU_MAX = 20 };
typedef struct { uint16_t bind[VKUU_MAX]; uint32_t bytes[VKUU_MAX]; uint8_t n; } vkuu_tab;   // the bindings of set 0 whose used bytes are known; any other binding: all of it
static inline uint64_t vkuu_bytes(const vkuu_tab *t, uint32_t binding) {
    for (uint32_t i = 0; i < t->n; i++) if (t->bind[i] == binding) return t->bytes[i];
    return UINT64_MAX;
}
static inline int vkuu_scan(const uint32_t *w, size_t nw, vkuu_tab *t) {
    t->n = 0;
    if (nw < 5 || w[0] != 0x07230203u) return 0;
    uint32_t bound = w[3]; if (!bound || bound > (1u << 22)) return 0;
    typedef struct { uint32_t v, bind, end; uint8_t isc, isv, hasb, set, all; } ent;   // v: a constant's value, an array's stride, a struct's member 0 or a pointer's type; end: bytes used
    ent *id = (ent *)calloc(bound, sizeof *id); if (!id) return 0;
    int fn = 0, whole = 0;
    #define VKUU_OK(x) ((x) < bound)
    for (size_t p = 5; p < nw && !whole;) {
        uint32_t op = w[p] & 0xffff, n = w[p] >> 16; const uint32_t *a = w + p + 1;
        if (!n || p + n > nw) { whole = 1; break; }
        if (op == 54) fn = 1;                                                                                             // OpFunction
        if (!fn) switch (op) {
        case 71: if (n >= 4 && VKUU_OK(a[0])) { if (a[1] == 33) { id[a[0]].bind = a[2]; id[a[0]].hasb = 1; } else if (a[1] == 34) id[a[0]].set = a[2] != 0; else if (a[1] == 6) id[a[0]].v = a[2]; } break;   // OpDecorate Binding, DescriptorSet, ArrayStride
        case 72: if (n >= 5 && VKUU_OK(a[0]) && a[2] == 35 && (a[1] || a[3])) id[a[0]].all = 1; break;                       // OpMemberDecorate Offset: one member, at 0
        case 43: if (n == 4 && VKUU_OK(a[1])) { id[a[1]].v = a[2]; id[a[1]].isc = 1; } break;                              // OpConstant, 32 bits
        case 30: if (VKUU_OK(a[0])) { if (n == 3) id[a[0]].v = a[1]; else id[a[0]].all = 1; } break;                       // OpTypeStruct
        case 32: if (n >= 4 && VKUU_OK(a[0])) id[a[0]].v = a[2]; break;                                                   // OpTypePointer
        case 59:                                                                                                             // OpVariable, Uniform
            if (n >= 4 && VKUU_OK(a[1]) && a[2] == 2) { ent *e = &id[a[1]]; e->isv = 1; e->all = 1;
                uint32_t st = VKUU_OK(a[0]) ? id[a[0]].v : 0;
                if (n == 4 && VKUU_OK(st) && st && !id[st].all) { uint32_t ar = id[st].v; if (VKUU_OK(ar) && ar && id[ar].v >= 4 && id[ar].v <= 256) { e->v = id[ar].v; e->all = 0; } } }
            break;
        default: break;
        } else {
            if (op == 67 || op == 70) whole = 1;                                                                            // OpPtrAccessChain, OpInBoundsPtrAccessChain
            uint32_t k = 0;
            if ((op == 65 || op == 66) && n >= 4 && VKUU_OK(a[2]) && id[a[2]].isv) {                                       // OpAccessChain, OpInBoundsAccessChain of a variable
                ent *e = &id[a[2]]; k = 3;
                if (n < 6 || !VKUU_OK(a[3]) || !VKUU_OK(a[4]) || !id[a[3]].isc || id[a[3]].v || !id[a[4]].isc || id[a[4]].v >= 65536) e->all = 1;
                else { uint32_t end = (id[a[4]].v + 1) * e->v; if (end > e->end) e->end = end; }
            }
            for (; k + 1 < n; k++) if (VKUU_OK(a[k]) && id[a[k]].isv) id[a[k]].all = 1;                                  // named any other way (a literal that happens to be its number too: all of it, no harm)
        }
        p += n;
    }
    #undef VKUU_OK
    if (!whole) for (uint32_t i = 1; i < bound && t->n < VKUU_MAX; i++) if (id[i].isv && id[i].hasb && !id[i].set && !id[i].all) {
        int dup = 0; for (uint32_t j = 1; j < bound && !dup; j++) dup = j != i && id[j].isv && id[j].hasb && !id[j].set && id[j].bind == id[i].bind;   // two variables of one binding: all of it
        if (!dup) { t->bind[t->n] = (uint16_t)id[i].bind; t->bytes[t->n++] = id[i].end ? (id[i].end + 15) & ~15u : 16; }
    }
    free(id);
    return t->n;
}
