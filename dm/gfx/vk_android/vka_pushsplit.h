// PEANUTS: DM_VK_PUSH_SPLIT, the empty push between an allocated set and the next pushed set on Qualcomm's driver (vka_dev.c push_split_install).
// Qualcomm's driver keeps the last pushed set of a bind point and, when an allocated set was bound at set 0 since, writes the next push of the same layout into the same
// memory without looking whether a recorded draw still reads it: push layout A, draw, bind a set, draw, push layout A, draw leaves the first draw with the third draw's
// descriptors. A push of another layout in between makes it take new memory. Shown with a test program on 512.842.31 (Adreno 840): the sequence above is wrong at the first
// draw every time; two pushes with no set bound between them, a push of another layout in between, or a set bound at another bind point or another set number are right.
// (peanuts-docs/reference/rendering.md "A draw takes the textures of a later draw on Qualcomm's driver".)
// Here: which push needs the empty one before it, from the calls recorded into one command buffer. The state is the command buffer's own, from its vkBeginCommandBuffer on:
// an empty push where none is needed is not harmless, since the replay may push only the descriptors that changed (vka_draw.c push_same) and the empty one takes the rest
// away (a mesh draw read a wrong count, asked for hundreds of MiB, and the ground drawn after it was missing). Header only, no Vulkan headers:
// dm/host/tests/t_android_pushsplit.c
#ifndef VKA_PUSHSPLIT_H
#define VKA_PUSHSPLIT_H
#include <stdint.h>
#include <string.h>

typedef struct { uint64_t last[2]; uint8_t bound[2]; } vka_psplit;   // by bind point (0 graphics, 1 compute): the layout pushed last (0: none yet), a set bound at set 0 since

static inline void vka_psplit_begin(vka_psplit *s) { memset(s, 0, sizeof *s); }   // vkBeginCommandBuffer
static inline void vka_psplit_set(vka_psplit *s, int compute, uint32_t first) { if (!first) s->bound[compute != 0] = 1; }   // vkCmdBindDescriptorSets from set number first
// vkCmdPushDescriptorSetKHR of layout at set 0: 1 = an empty push of another layout goes first
static inline int vka_psplit_push(vka_psplit *s, int compute, uint64_t layout) {
    int c = compute != 0, need = s->bound[c] && s->last[c] == layout;
    s->last[c] = layout; s->bound[c] = 0;
    return need;
}
#endif
