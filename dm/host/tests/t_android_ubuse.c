// GANUPI: the bytes a module reads of its uniform buffers (dm/gfx/vk_android/vka_ubuse.h). DM_VK_SPV_DIR is not needed: the modules are made here
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../gfx/vk_android/vka_ubuse.h"
static uint32_t W[512]; static size_t N;
static void op(uint32_t o, int n, const uint32_t *a) { W[N++] = o | (uint32_t)(n + 1) << 16; for (int i = 0; i < n; i++) W[N++] = a[i]; }
#define OP(o, ...) do { uint32_t a_[] = {__VA_ARGS__}; op(o, (int)(sizeof a_ / 4), a_); } while (0)
// ids: 100 u32, 101 vec4, 102 array, 103 struct, 104 pointer to it, 105 pointer to vec4, 106 u32 0, 107 u32 9, 108 u32 3, 110 the buffer, 111 a second one
static void head(int stride, int set) {
    N = 0; W[0] = 0x07230203u; W[1] = 0x10300; W[2] = 0; W[3] = 200; W[4] = 0; N = 5;
    if (stride) OP(71, 102, 6, (uint32_t)stride);
    OP(72, 103, 0, 35, 0); OP(71, 110, 33, 5); OP(71, 110, 34, (uint32_t)set); OP(71, 111, 33, 6); OP(71, 111, 34, 0);
    OP(43, 100, 106, 0); OP(43, 100, 107, 9); OP(43, 100, 108, 3); OP(43, 100, 109, 4096);
    OP(28, 102, 101, 109); OP(30, 103, 102); OP(32, 104, 2, 103); OP(32, 105, 2, 101); OP(59, 104, 110, 2); OP(59, 104, 111, 2);
    OP(54, 98, 120, 0, 99);
}
static uint64_t used(uint32_t b) { vkuu_tab t; vkuu_scan(W, N, &t); return vkuu_bytes(&t, b); }
int main(void) {
    head(16, 0); OP(65, 105, 130, 110, 106, 108); assert(used(5) == 64 && used(6) == 16 && used(7) == UINT64_MAX);
    OP(65, 105, 131, 110, 106, 107); OP(66, 105, 132, 110, 106, 106, 108); assert(used(5) == 160);
    OP(65, 105, 133, 110, 106, 131); assert(used(5) == UINT64_MAX && used(6) == 16);   // an element that is no constant
    head(16, 0); OP(61, 103, 130, 110); assert(used(5) == UINT64_MAX);                   // loaded whole
    head(16, 0); OP(57, 98, 130, 121, 110); assert(used(5) == UINT64_MAX);              // passed to a function
    head(16, 0); OP(65, 105, 130, 110, 106); assert(used(5) == UINT64_MAX);             // a pointer to the array
    head(16, 0); OP(65, 105, 130, 110, 108, 106); assert(used(5) == UINT64_MAX);        // another member
    head(16, 0); OP(65, 105, 130, 110, 106, 108); OP(67, 105, 131, 130, 107); assert(used(5) == UINT64_MAX && used(6) == UINT64_MAX);   // a pointer from a pointer
    head(0, 0); assert(used(5) == UINT64_MAX);                                             // no stride
    head(16, 1); assert(used(5) == UINT64_MAX);                                            // another set
    head(16, 0); W[N++] = 65 | 40u << 16; assert(used(5) == UINT64_MAX);                   // cut short
    vkuu_tab t; assert(!vkuu_scan(W, 3, &t) && !t.n); W[0] = 1; assert(!vkuu_scan(W, N, &t));
    printf("t_android_ubuse: ok\n");
    return 0;
}
