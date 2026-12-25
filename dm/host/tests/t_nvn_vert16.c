// GANUPI: nvn_vert16.h: how many vertex attribute / stream states of a bind the replay takes, and which one past its 16 a game set
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../gfx/nvn/nvn_vert16.h"

static int g_fail;
static void expect(const char *what, int want, int got) { if (want != got) { printf("FAIL %s: %d, not %d\n", what, got, want); g_fail = 1; } }

int main(void) {
    for (size_t size = 4; size <= 8; size += 4) for (int n = -1; n <= 33; n++) {
        size_t bytes = n > 0 ? (size_t)n * size : 1; uint8_t *st = calloc(1, bytes); int past = 99;   // the exact size: the sanitizer sees a read past the game's array
        memset(st, n > 16 ? 0 : 0xff, bytes); if (n > 16) memset(st, 0xff, 16 * size);
        expect("count", n < 0 || n > 32 ? -1 : n < 16 ? n : 16, nvn_vert16(n, st, size, &past)); expect("none past the 16", -1, past);
        for (int i = 16; i < n && n <= 32; i++) { st[(size_t)i * size + size - 1] = 1; expect("still 16", 16, nvn_vert16(n, st, size, &past)); expect("the one set", i, past); st[(size_t)i * size + size - 1] = 0; }
        free(st);
    }
    puts(g_fail ? "t_nvn_vert16: FAILED" : "t_nvn_vert16: ok"); return g_fail;
}
