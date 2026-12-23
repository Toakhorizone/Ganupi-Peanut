// When the first render pass after a batch of mesh compute ends early (dm/gfx/vk_android/vka_memu_first.h)
#include <stdio.h>
#include "../../gfx/vk_android/vka_memu_first.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// One draw as the replay does it: ask, begin a pass when none is open, count. Returns whether the open pass was ended first
static uint64_t rp; static int on;
static int draw(vka_memu_first *f, int mesh) {
    int e = on && vka_memu_first_ends(f, rp, mesh); if (e) on = 0;
    if (!on) { on = 1; rp++; }
    vka_memu_first_draw(f, rp, mesh); return e;
}
static void batch(vka_memu_first *f) { on = 0; vka_memu_first_batch(f, rp); }

int main(void) {
    vka_memu_first f = {0};
    CHECK(!draw(&f, 0) && !draw(&f, 0) && !draw(&f, 1), "no batch yet: no pass is ended");
    batch(&f);
    CHECK(!draw(&f, 1), "the first draw after a batch");
    CHECK(draw(&f, 1), "the second one gets a pass of its own");
    CHECK(!draw(&f, 1) && !draw(&f, 0) && !draw(&f, 1), "once per batch");
    batch(&f);
    CHECK(!draw(&f, 1) && draw(&f, 0), "a mesh draw, then another kind of draw: the mesh draw stays alone");
    batch(&f);
    CHECK(!draw(&f, 0) && !draw(&f, 0) && !draw(&f, 0), "no mesh draw in the pass yet: it goes on");
    CHECK(draw(&f, 1), "a mesh draw after them: not in the first pass");
    CHECK(!draw(&f, 1), "and the rest of the mesh draws with it");
    batch(&f);
    CHECK(!draw(&f, 1), "one draw"); on = 0;
    CHECK(!draw(&f, 1) && !draw(&f, 1), "the first pass ended by itself after it: nothing more to end");
    batch(&f); batch(&f);
    CHECK(!draw(&f, 1) && draw(&f, 1) && !draw(&f, 1), "two batches with no pass between count once");
    batch(&f); rp += 3;   // passes that held no draw (clears) came first
    CHECK(!draw(&f, 1) && draw(&f, 1), "they do not count as the first pass");
    printf("t_android_memufirst: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
