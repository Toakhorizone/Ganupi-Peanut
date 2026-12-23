// PEANUTS: the empty push between an allocated set and the next pushed set (dm/gfx/vk_android/vka_pushsplit.h, DM_VK_PUSH_SPLIT): the sequences a test program ran on
// Qualcomm's 512.842.31, each with the pushes that came out wrong there
#include <stdio.h>
#include <stdlib.h>
#include "../../gfx/vk_android/vka_pushsplit.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// seq: P / Q push layout A / C, S binds a set at set 0, + binds one at set 1, k pushes A at the compute point, c binds a set there. out: one digit per push (1 = the empty push first)
static void run(vka_psplit *s, const char *seq, char *out) {
    for (; *seq; seq++) switch (*seq) {
        case 'P': *out++ = (char)('0' + vka_psplit_push(s, 0, 0xa)); break;
        case 'Q': *out++ = (char)('0' + vka_psplit_push(s, 0, 0xc)); break;
        case 'k': *out++ = (char)('0' + vka_psplit_push(s, 1, 0xa)); break;
        case 'S': vka_psplit_set(s, 0, 0); break;
        case '+': vka_psplit_set(s, 0, 1); break;
        case 'c': vka_psplit_set(s, 1, 0); break;
    }
    *out = 0;
}
static void seq(const char *what, const char *q, const char *want) {
    vka_psplit s; char got[64]; memset(&s, 0xa5, sizeof s); vka_psplit_begin(&s);
    run(&s, q, got);
    CHECK(!strcmp(got, want), "%s: %s gives %s, not %s", what, q, got, want);
}

int main(void) {
    seq("pushes alone", "PPP", "000");
    seq("a set between two pushes of a layout", "PSP", "01");
    seq("two sets between them", "PSSP", "01");
    seq("sets around each push", "SPSPPSP", "0101");
    seq("another layout between the pushes", "PQP", "000");
    seq("a set, then another layout first", "PSQP", "000");
    seq("the layout pushed last comes back after a set", "PQSQP", "0010");
    seq("an earlier layout comes back after a set", "PQSPQ", "0000");
    seq("the texture pool's set (set 1) is not set 0", "P+P+P", "000");
    seq("set 0 and the pool's set", "PS+P", "01");
    seq("the compute point's sets leave the graphics point alone", "PcP", "00");
    seq("the compute point's pushes do not stand in", "PSkP", "001");
    seq("a set before a compute push", "PkSP", "001");
    seq("the compute point by itself", "kck", "01");
    seq("each binding point on its own", "PkScPk", "0011");
    // An empty push that is not needed takes the descriptors a partial push (vka_draw.c push_same) counts on, so a command buffer's own calls alone decide
    seq("a command buffer's first push", "P", "0");
    seq("its first push after a set: nothing pushed before it", "SP", "0");
    vka_psplit a, b; vka_psplit_begin(&a); vka_psplit_begin(&b);
    CHECK(!vka_psplit_push(&a, 0, 0xa), "first push");
    vka_psplit_set(&b, 0, 0); (void)vka_psplit_push(&b, 0, 0xa); vka_psplit_set(&b, 0, 0);   // another command buffer recorded meanwhile, by another thread
    CHECK(!vka_psplit_push(&a, 0, 0xa), "another command buffer's sets leave this one alone");
    vka_psplit_set(&a, 0, 0); vka_psplit_begin(&a);
    CHECK(!vka_psplit_push(&a, 0, 0xa), "begun again: nothing pushed yet");
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("OK\n");
    return 0;
}
