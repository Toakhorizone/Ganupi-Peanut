// GANUPI: does a submission go to the queue whole or in parts (DM_VK_CHUNK_AUTO)? Pure C, no Vulkan: vka_dev.c vka_parts_whole feeds it, dm/host/tests/t_android_parts.c tests it.
//
// In parts of 150 draws the GPU starts while the rest is recorded, which a frame that barely fits its period needs (vka_exec.c, DM_VK_CHUNK). But every part is a submission,
// and a pass it cuts is ended, stored, and opened again. Breath of the Wild's plateau at 30 fps (Lenovo TB323FU, Adreno 840, Turnip, 2026-12-22), 25 parts a frame against one:
// GPU busy 13.5 -> 11.1 ms, the process's CPU time 1,258 -> 1,183 ms a second, and the frame's GPU work done 21.4 ms after its recording began instead of 17.1. With 33 ms to
// go, the later end costs nothing. So a frame with room goes whole, and one without goes in parts:
//   - whole once recording and GPU time one after the other, their 90th percentile over the last 30 frames, end VKP_ROOM before the period does
//   - in parts again when three of the last 30 whole frames ended less than VKP_TIGHT before it; then for 120 frames at least, twice as long each time it comes back within
//     1,800 frames, so a scene on the edge does not go back and forth
#pragma once
#include <stdint.h>
enum { VKP_N = 30, VKP_ROOM = 6000000, VKP_TIGHT = 4000000, VKP_WAIT = 120, VKP_WAIT_MAX = 7680, VKP_HELD = 1800 };   // frames and ns
typedef struct { int whole; uint64_t since, wait; } vkp_state;   // since: the frame of the last change

// Frame f, per: the period in ns. span[ns]: the newest frames' time from the start of recording to the GPU's end, those since the last change; both[nb]: recording and GPU time
// added up, of the frames that have both. Returns 1 = whole
static inline int vkp_step(vkp_state *s, uint64_t f, uint64_t per, const uint64_t *span, int ns, const uint64_t *both, int nb) {
    if (!s->wait) s->wait = VKP_WAIT;
    if (s->whole) {
        int late = 0; for (int i = 0; i < ns; i++) late += span[i] + VKP_TIGHT > per;
        if (late >= 3) { s->wait = f - s->since < VKP_HELD ? (s->wait < VKP_WAIT_MAX ? s->wait * 2 : s->wait) : VKP_WAIT; s->whole = 0; s->since = f; }
    } else if (nb >= 20 && f - s->since >= s->wait) {
        int over = 0; for (int i = 0; i < nb; i++) over += both[i] + VKP_ROOM > per;
        if (over <= nb / 10) { s->whole = 1; s->since = f; }
    }
    return s->whole;
}
