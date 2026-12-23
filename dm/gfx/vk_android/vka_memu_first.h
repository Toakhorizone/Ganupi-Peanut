// Mesh draws through compute on Qualcomm's own driver: the first render pass after a batch of mesh compute holds one draw (vka_exec.c memu_before_draw).
// Seen on driver 512.842.31 (Adreno 840), Ocarina of Time at Mido's cave: the binning of the first pass begun after the batch reads the batch's output before the compute has
// written it, whatever barrier stands between them (stages and accesses named, one more right before vkCmdBeginRendering, an empty pass or a dummy draw between: no change).
// The mesh draws of that pass then draw nothing for a frame; the walls blinked, as the game also stops drawing what its occlusion query counted as 0. Ending the pass after N
// draws lost the walls in 0 / 18 / 35 / 50 % of the frames for N = 1 / 2 / 3 / 4: a pass of one draw is not drawn in tiles, and the pass after it reads the batch's output right.
// So a pass is ended once per batch, before its second draw, and only when one of the two is such a mesh draw. Plain C: dm/host/tests/t_android_memufirst.c
#ifndef VKA_MEMU_FIRST_H
#define VKA_MEMU_FIRST_H
#include <stdint.h>
typedef struct { uint64_t batch_rp, rp; uint32_t draws; uint8_t fresh, mesh; } vka_memu_first;   // render passes begun when the batch ended; the pass counted below; its draws; one of them is a mesh draw

// A batch's compute is recorded (no pass is open): the next pass with a draw is the first one after it. n_rp = render passes begun so far
static inline void vka_memu_first_batch(vka_memu_first *f, uint64_t n_rp) { f->fresh = 1; f->batch_rp = n_rp; }
// A draw was recorded in pass number n_rp
static inline void vka_memu_first_draw(vka_memu_first *f, uint64_t n_rp, int mesh) {
    if (f->rp != n_rp) {
        if (f->draws && f->rp > f->batch_rp) f->fresh = 0;   // (the first pass ended by itself; one that held only clears does not count)
        f->rp = n_rp; f->draws = 0; f->mesh = 0;
    }
    f->draws++; if (mesh) f->mesh = 1;
}
// Whether the open pass (number n_rp) ends before the coming draw: yes at most once per batch
static inline int vka_memu_first_ends(vka_memu_first *f, uint64_t n_rp, int mesh) {
    if (!f->fresh || n_rp <= f->batch_rp || f->rp != n_rp || !(mesh || f->mesh)) return 0;
    f->fresh = 0; return 1;
}
#endif
