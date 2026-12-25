// GANUPI: whether a submission goes to the queue whole or in parts (dm/gfx/vk_android/vka_parts.h, DM_VK_CHUNK_AUTO)
#include <stdio.h>
#include "../../gfx/vk_android/vka_parts.h"

static int fails;
#define CHECK(x, ...) do { if (!(x)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define MS(x) ((uint64_t)((x) * 1e6))

typedef struct { double rec, gpu, over; } scene;   // ms a frame of recording and GPU time; over: how much of the two overlaps in parts
static double hist_span[4096], hist_both[4096]; static int hist_whole[4096];
// Runs a scene from frame *f for n frames, late: every that many frames one is a 60 ms hitch (0: none). Returns the frames that went whole; *flips: the changes
static int play(vkp_state *s, uint64_t *f, int n, uint64_t per, scene c, int late, int *flips) {
    int whole = 0;
    for (int i = 0; i < n; i++, ++*f) {
        uint64_t span[VKP_N], both[VKP_N]; int ns = 0, nb = 0, was = s->whole;
        for (uint64_t g = *f > 3 ? *f - 3 : 0; g > 0 && g + VKP_N + 4 > *f && nb < VKP_N; g--) { if (g > s->since) span[ns++] = MS(hist_span[g % 4096]); both[nb++] = MS(hist_both[g % 4096]); }
        int w = vkp_step(s, *f, per, span, ns, both, nb); whole += w; *flips += w != was;
        double b = c.rec + c.gpu; if (late && i % late == late - 1) b = 60;
        hist_whole[*f % 4096] = w; hist_both[*f % 4096] = b; hist_span[*f % 4096] = w ? b : b - c.over;
    }
    return whole;
}
int main(void) {
    const uint64_t P30 = 33333333, P60 = 16666667; int fl = 0; uint64_t f = 1; vkp_state s = {0};
    // Breath of the Wild's plateau at 30 fps: room, so whole soon and for good
    int w = play(&s, &f, 1200, P30, (scene){10.0, 13.5, 6.5}, 0, &fl);
    CHECK(s.whole && w > 1000 && fl == 1, "30 fps with room: whole for %d of 1200 frames, %d changes", w, fl);
    // One hitch a second is not the parts' doing: still whole
    fl = 0; w = play(&s, &f, 900, P30, (scene){10.0, 13.5, 6.5}, 30, &fl); CHECK(s.whole && !fl, "a hitch a second: %d changes", fl);
    // The scene grows past the period: in parts within a few frames
    fl = 0; w = play(&s, &f, 300, P30, (scene){18.0, 20.0, 12.0}, 0, &fl); CHECK(!s.whole && fl == 1 && w <= 8, "a heavy scene: whole for %d more frames, %d changes", w, fl);
    // And light again
    fl = 0; play(&s, &f, 600, P30, (scene){6.0, 8.0, 3.0}, 0, &fl); CHECK(s.whole && fl == 1, "light again: %d changes", fl);
    // The same scene at 60 fps never has the room
    s = (vkp_state){0}; f = 1; fl = 0; w = play(&s, &f, 1200, P60, (scene){10.0, 13.5, 6.5}, 0, &fl); CHECK(!w && !fl, "60 fps without room: whole for %d frames", w);
    // A 2D game at 60 fps has it
    s = (vkp_state){0}; f = 1; fl = 0; w = play(&s, &f, 600, P60, (scene){2.5, 4.0, 1.0}, 0, &fl); CHECK(s.whole && fl == 1, "a light game at 60 fps: whole for %d frames", w);
    // On the edge: going whole itself makes the frame late (the GPU time grows with it): fewer and fewer tries, not one every two seconds
    s = (vkp_state){0}; f = 1; int tries = 0, whole = 0;
    for (int i = 0; i < 20000; i++, f++) {
        uint64_t span[VKP_N], both[VKP_N]; int was = s.whole; for (int k = 0; k < VKP_N; k++) { span[k] = MS(31); both[k] = MS(26); }
        int since = (int)(f - s.since) - 4; vkp_step(&s, f, P30, span, since < 0 ? 0 : since > VKP_N ? VKP_N : since, both, VKP_N); tries += s.whole && !was; whole += s.whole;
    }
    CHECK(tries >= 3 && tries <= 9 && whole < 100, "on the edge: %d tries in 20000 frames, whole for %d", tries, whole);
    // No GPU times (a driver without timestamps), or too few frames yet: in parts
    s = (vkp_state){0}; uint64_t b[VKP_N]; for (int i = 0; i < VKP_N; i++) b[i] = MS(5);
    for (uint64_t g = 1; g < 2000; g++) vkp_step(&s, g, P30, b, VKP_N, b, 0);
    CHECK(!s.whole, "whole with no GPU time known");
    for (uint64_t g = 2000; g < 4000; g++) vkp_step(&s, g, P30, b, VKP_N, b, 19);
    CHECK(!s.whole, "whole with 19 frames known");
    // Cuts in a pass: a GPU with nothing to run gets its part at the size, a busy one is asked about again every VKP_ASK draws, and a pass of 8 sizes is cut in any case
    { uint64_t next = 0; int cut = 0, asked = 0;
      for (uint64_t n = 1; n <= 150 && !cut; n++) cut = vkp_cut(n, 150, 0, &next) ? (int)n : 0;
      CHECK(cut == 150, "an idle GPU: cut at %d", cut);
      next = 0; cut = 0; for (uint64_t n = 1; n <= 2000 && !cut; n++) if (n >= next) { asked += n >= 150; cut = vkp_cut(n, 150, n < 700, &next) ? (int)n : 0; }
      CHECK(cut >= 700 && cut < 700 + VKP_ASK && asked < 24, "a GPU busy until draw 700: cut at %d, asked %d times", cut, asked);
      next = 0; cut = 0; for (uint64_t n = 1; n <= 2000 && !cut; n++) if (n >= next) cut = vkp_cut(n, 150, 1, &next) ? (int)n : 0;
      CHECK(cut >= 150 * VKP_CUT_MAX && cut < 150 * VKP_CUT_MAX + VKP_ASK, "a GPU always busy: cut at %d", cut); }
    printf(fails ? "t_android_parts: %d FAILED\n" : "t_android_parts: ok\n", fails);
    return fails != 0;
}
