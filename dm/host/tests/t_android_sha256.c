// GANUPI: plat_android.c's SHA-256 with the processor's instructions against the plain C it replaces where the processor has them, over lengths, offsets and pieces, and FIPS 180-4's
// examples. Linux arm64 or Android only (the source is cut out of plat_android.c by the Makefile). With an argument: the speed of both
#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <arm_neon.h>
#include <asm/hwcap.h>
#include <sys/auxv.h>
typedef struct { uint64_t ctx[16]; } plat_sha256_t;
#include "sha256_part.h"
static uint32_t g_s = 2463534242u; static uint32_t rnd(void) { g_s ^= g_s << 13; g_s ^= g_s >> 17; g_s ^= g_s << 5; return g_s; }
static void hexof(const char *m, char out[65]) { uint8_t d[32]; plat_sha256(m, strlen(m), d); for (int i = 0; i < 32; i++) snprintf(out + 2 * i, 3, "%02x", d[i]); }
static double secs(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
int main(int argc, char **argv) {
    (void)argv; char x[65];
    hexof("", x); assert(!strcmp(x, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    hexof("abc", x); assert(!strcmp(x, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    hexof("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", x); assert(!strcmp(x, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    int hw = !!(getauxval(AT_HWCAP) & HWCAP_SHA2); static uint8_t buf[1 << 20]; for (size_t i = 0; i < sizeof buf; i++) buf[i] = (uint8_t)rnd();
    for (int t = 0; t < 20000 && hw; t++) {
        size_t n = rnd() % 40, at = rnd() % 4096; sha_state a, b; for (int i = 0; i < 8; i++) a.h[i] = b.h[i] = rnd();
        sha_blocks_hw(a.h, buf + at, n); for (size_t i = 0; i < n; i++) sha_block(&b, buf + at + 64 * i);
        assert(!memcmp(a.h, b.h, sizeof a.h));
        size_t len = rnd() % 5000, done = 0; uint8_t one[32], many[32]; plat_sha256(buf + at, len, one);   // in pieces as in one
        plat_sha256_t c; plat_sha256_init(&c); while (done < len) { size_t k = 1 + rnd() % 200; if (k > len - done) k = len - done; plat_sha256_update(&c, buf + at + done, k); done += k; }
        plat_sha256_final(many, &c); assert(!memcmp(one, many, 32));
    }
    printf("sha256: ok (%s)\n", hw ? "the processor's instructions as the plain C" : "no SHA-256 instructions here: the plain C only");
    if (argc > 1) {
        sha_state a = {0}; double t0 = secs(); for (int i = 0; i < 40; i++) for (size_t k = 0; k < sizeof buf / 64; k++) sha_block(&a, buf + 64 * k);
        double t1 = secs(); if (hw) for (int i = 0; i < 400; i++) sha_blocks_hw(a.h, buf, sizeof buf / 64);
        double t2 = secs(); printf("plain %.0f MB/s, instructions %.0f MB/s (%u)\n", 40 / (t1 - t0) * 1.048576, hw ? 400 / (t2 - t1) * 1.048576 : 0, a.h[0] & 1);
    }
    return 0;
}
