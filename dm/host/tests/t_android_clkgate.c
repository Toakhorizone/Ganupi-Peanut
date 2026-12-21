// GANUPI: the clock gates' quick way (dm/host/clkgate.h) through the real gate, entry.S dm_gate (turned into ELF assembly by android/host/macho_asm_to_elf.py; built with the
// NDK and run on a device: the Makefile's android-clkgate). A gate block as the rewriter emits it is written at run time for every register, and each call checks that the register
// holds the count, that every other register, the vector registers and the flags are as they were; with the quick way off, for x18 and
// for a gate without a place in the table the long way answers. Then the order of time: on one thread between the two ways, and between two threads that hand each other a value
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include "../clkgate.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)
uint64_t dm_clk_gates[CLK_GATE_N + 1]; _Atomic uint64_t dm_clk_word;
extern uint64_t dm_gate_top[1024]; extern const uint8_t dm_gate_stubs[];
void unimpl_c(uint64_t i, uint64_t *r) { (void)i; (void)r; abort(); }
void dm_gate_nested(uint64_t sp) { (void)sp; abort(); }
void dm_thread_returned(void) { abort(); }

static uint64_t counter(void) { uint64_t v; __asm__ volatile("isb\n mrs %0, cntvct_el0" : "=r"(v)); return v; }
static int g_long, g_reg; static uint64_t g_off, g_fpcr_in;
uint64_t gate_dispatch(uint64_t ret, uint64_t *regs) {   // the long way: what hle.c does for a clock gate; clobbers what a C function may
    (void)ret; g_long++;
    __asm__ volatile("mrs %0, fpcr" : "=r"(g_fpcr_in));
    uint64_t other = 0x400000; __asm__ volatile("msr fpcr, %0\n movi v3.16b, #7\n movi v17.16b, #9" :: "r"(other) : "v3", "v17");   // a handler that leaves another rounding mode
    return regs[g_reg] = counter() - g_off;
}

// The state around a call: x0-x28, q0-q31, nzcv, fpcr
typedef struct { uint64_t x[29]; uint64_t nzcv, fpcr; __uint128_t q[32]; } state_t;
void call_gate(state_t *s, void *block, void *gate);   // loads the state, calls the block, stores the state
__asm__(".text\n.p2align 4\n.globl call_gate\ncall_gate:\n"
    "stp x29, x30, [sp, #-192]!\n stp x19, x20, [sp, #16]\n stp x21, x22, [sp, #32]\n stp x23, x24, [sp, #48]\n stp x25, x26, [sp, #64]\n stp x27, x28, [sp, #80]\n"
    "stp d8, d9, [sp, #96]\n stp d10, d11, [sp, #112]\n stp d12, d13, [sp, #128]\n stp d14, d15, [sp, #144]\n mrs x9, fpcr\n stp x0, x9, [sp, #160]\n str x1, [sp, #176]\n"
    "mov x30, x0\n ldr x9, [x30, #232]\n msr nzcv, x9\n ldr x9, [x30, #240]\n msr fpcr, x9\n add x29, x30, #256\n"
    "ldp q0, q1, [x29, #0]\n ldp q2, q3, [x29, #32]\n ldp q4, q5, [x29, #64]\n ldp q6, q7, [x29, #96]\n ldp q8, q9, [x29, #128]\n ldp q10, q11, [x29, #160]\n ldp q12, q13, [x29, #192]\n ldp q14, q15, [x29, #224]\n"
    "ldp q16, q17, [x29, #256]\n ldp q18, q19, [x29, #288]\n ldp q20, q21, [x29, #320]\n ldp q22, q23, [x29, #352]\n ldp q24, q25, [x29, #384]\n ldp q26, q27, [x29, #416]\n ldp q28, q29, [x29, #448]\n ldp q30, q31, [x29, #480]\n"
    "ldp x0, x1, [x30, #0]\n ldp x2, x3, [x30, #16]\n ldp x4, x5, [x30, #32]\n ldp x6, x7, [x30, #48]\n ldp x8, x9, [x30, #64]\n ldp x10, x11, [x30, #80]\n ldp x12, x13, [x30, #96]\n ldp x14, x15, [x30, #112]\n"
    "ldp x16, x17, [x30, #128]\n ldr x19, [x30, #152]\n ldp x20, x21, [x30, #160]\n ldp x22, x23, [x30, #176]\n ldp x24, x25, [x30, #192]\n ldp x26, x27, [x30, #208]\n ldr x28, [x30, #224]\n"
    "ldr x30, [sp, #176]\n mov x29, sp\n blr x30\n"
    "ldr x30, [sp, #160]\n stp x0, x1, [x30, #0]\n stp x2, x3, [x30, #16]\n stp x4, x5, [x30, #32]\n stp x6, x7, [x30, #48]\n stp x8, x9, [x30, #64]\n stp x10, x11, [x30, #80]\n stp x12, x13, [x30, #96]\n stp x14, x15, [x30, #112]\n"
    "stp x16, x17, [x30, #128]\n str x19, [x30, #152]\n stp x20, x21, [x30, #160]\n stp x22, x23, [x30, #176]\n stp x24, x25, [x30, #192]\n stp x26, x27, [x30, #208]\n str x28, [x30, #224]\n"
    "mrs x9, nzcv\n str x9, [x30, #232]\n mrs x9, fpcr\n str x9, [x30, #240]\n add x9, x30, #256\n"
    "stp q0, q1, [x9, #0]\n stp q2, q3, [x9, #32]\n stp q4, q5, [x9, #64]\n stp q6, q7, [x9, #96]\n stp q8, q9, [x9, #128]\n stp q10, q11, [x9, #160]\n stp q12, q13, [x9, #192]\n stp q14, q15, [x9, #224]\n"
    "stp q16, q17, [x9, #256]\n stp q18, q19, [x9, #288]\n stp q20, q21, [x9, #320]\n stp q22, q23, [x9, #352]\n stp q24, q25, [x9, #384]\n stp q26, q27, [x9, #416]\n stp q28, q29, [x9, #448]\n stp q30, q31, [x9, #480]\n"
    "sub x9, sp, x29\n ldr x10, [sp, #168]\n msr fpcr, x10\n str x9, [x30, #144]\n"   // x[18] = how far the block moved x29 or sp: 0
    "ldp x19, x20, [sp, #16]\n ldp x21, x22, [sp, #32]\n ldp x23, x24, [sp, #48]\n ldp x25, x26, [sp, #64]\n ldp x27, x28, [sp, #80]\n"
    "ldp d8, d9, [sp, #96]\n ldp d10, d11, [sp, #112]\n ldp d12, d13, [sp, #128]\n ldp d14, d15, [sp, #144]\n ldp x29, x30, [sp], #192\n ret\n");

static uint32_t *g_code; static unsigned g_n;
// A gate block (patch_nso.py emit_registered_gate), with the gate's address loaded from a literal where the game's block loads the thread's slot; returns the block, *ret its return point
static void *block(int slot, uint64_t *ret) {
    uint32_t *p = g_code + 16 * g_n++; uint64_t g = (uint64_t)(uintptr_t)dm_gate_stubs + 16u * (unsigned)slot;
    p[0] = 0xA9BF7BFD;   // stp x29, x30, [sp, #-16]!
    p[1] = 0x5800009E + (2 << 5);   // ldr x30, +24
    p[2] = 0xF94003FD;   // ldr x29, [sp]
    p[3] = 0xD63F03C0;   // blr x30
    p[4] = 0xA8C17BFD;   // ldp x29, x30, [sp], #16
    p[5] = 0xD65F03C0;   // ret
    memcpy(p + 7, &g, 8); *ret = (uint64_t)(uintptr_t)(p + 4); return p;
}
static void *g_blk[32]; static uint64_t g_ret[32];
static void one(int reg, uint64_t nzcv, int want_long) {
    state_t a, b; uint64_t r = 0x123456789ull * (unsigned)(reg + 3) + nzcv;
    for (int i = 0; i < 29; i++) a.x[i] = (r = r * 6364136223846793005ull + 1442695040888963407ull);
    for (int i = 0; i < 32; i++) { uint64_t u = (r = r * 6364136223846793005ull + 99); a.q[i] = (__uint128_t)u << 64 | ~u; }
    a.x[18] = 0; a.nzcv = nzcv; a.fpcr = 0x1000000; b = a; g_reg = reg; g_long = 0;
    uint64_t t0 = counter() - g_off; call_gate(&b, g_blk[reg], NULL); uint64_t t1 = counter() - g_off;
    CHECK(g_long == want_long, "x%d: the %s way answered", reg, g_long ? "long" : "quick");
    if (reg != 18) CHECK(b.x[reg] >= t0 && b.x[reg] <= t1, "x%d: %llu is not between %llu and %llu", reg, (unsigned long long)b.x[reg], (unsigned long long)t0, (unsigned long long)t1);
    for (int i = 0; i < 29; i++) if (i != reg || i == 18) CHECK(b.x[i] == a.x[i], "x%d changed by a read into x%d (%s way)", i, reg, g_long ? "long" : "quick");
    CHECK(!memcmp(a.q, b.q, sizeof a.q), "a vector register changed by a read into x%d (%s way)", reg, g_long ? "long" : "quick");
    CHECK(b.nzcv == a.nzcv, "the flags changed by a read into x%d: %#llx for %#llx", reg, (unsigned long long)b.nzcv, (unsigned long long)a.nzcv);
    CHECK(b.fpcr == a.fpcr, "FPCR changed by a read into x%d (%s way): %#llx", reg, g_long ? "long" : "quick", (unsigned long long)b.fpcr);
    if (g_long) CHECK(g_fpcr_in == a.fpcr, "the handler did not see the guest's FPCR");
}
static inline uint64_t quick_read(void *blk) {   // the block for x0, called as the game's code does
    register uint64_t x0 __asm__("x0"); register void *f __asm__("x9") = blk;
    __asm__ volatile("blr x9" : "=r"(x0) : "r"(f) : "x30", "memory");   // (the gate keeps every other register)
    return x0;
}
static uint64_t now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }

// Two threads hand each other their reads: what one read before it published is never later than what the other reads after it saw it
static _Atomic uint64_t g_pass[2] __attribute__((aligned(128))); static _Atomic uint64_t g_back, g_most; static void *g_blk_t[2]; enum { ROUNDS = 2000000 };
static uint8_t g_stk[2][8192] __attribute__((aligned(16)));
static void *pair(void *arg) {
    int me = (int)(intptr_t)arg; uint64_t seen = 0, back = 0, most = 0;
    for (int i = 0; i < ROUNDS; i++) {
        uint64_t v; while ((v = atomic_load_explicit(&g_pass[!me], memory_order_acquire)) == seen && !(me == 0 && i == 0)) ;
        seen = v; uint64_t t = quick_read(g_blk_t[me]); if (t < v) { back++; if (v - t > most) most = v - t; }
        atomic_store_explicit(&g_pass[me], t == atomic_load_explicit(&g_pass[me], memory_order_relaxed) ? t + 1 : t, memory_order_release);
    }
    atomic_fetch_add(&g_back, back); if (most > atomic_load(&g_most)) atomic_store(&g_most, most);
    return NULL;
}

int main(void) {
    g_code = mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); if (g_code == MAP_FAILED) return 2;
    uint8_t *stk = aligned_alloc(4096, 1 << 20); dm_gate_top[5] = (uint64_t)(uintptr_t)(stk + (1 << 20)); dm_gate_top[6] = (uint64_t)(uintptr_t)(g_stk[0] + 8192); dm_gate_top[7] = (uint64_t)(uintptr_t)(g_stk[1] + 8192);
    for (int i = 0; i < 29; i++) g_blk[i] = block(5, &g_ret[i]);
    uint64_t rt[2]; g_blk_t[0] = block(6, &rt[0]); g_blk_t[1] = block(7, &rt[1]);
    if (mprotect(g_code, 65536, PROT_READ | PROT_EXEC)) return 2;
    __builtin___clear_cache((char *)g_code, (char *)g_code + 65536);

    int in = 0; for (int i = 0; i < 29; i++) in += clk_gate_add(dm_clk_gates, g_ret[i], i);
    CHECK(in == 28, "%d of 28 gates have the quick way", in);
    { static uint64_t t[CLK_GATE_N + 1]; uint64_t a = 0x7000001000; unsigned h = clk_gate_h(a); uint64_t same[3] = {a}; int n = 1;   // three gates at one place: two have it
      for (uint64_t x = a + 4; n < 3; x += 4) if (clk_gate_h(x) == h) same[n++] = x;
      CHECK(clk_gate_add(t, same[0], 1) && clk_gate_add(t, same[1], 2) && !clk_gate_add(t, same[2], 3), "the places of gates with one hash"); }
    CHECK(!clk_gate_add(dm_clk_gates, 0x7000001000, 18) && !clk_gate_add(dm_clk_gates, 0x7000001000, 29) && !clk_gate_add(dm_clk_gates, 0x7000001000, 31), "x18, x29 or xzr got the quick way");
    clk_gate_add(dm_clk_gates, rt[0], 0); clk_gate_add(dm_clk_gates, rt[1], 0);
    const uint64_t offs[] = {0, 1, 123456789012ull, (uint64_t)-5, counter() - 77};   // the clock may start behind or ahead of the counter
    for (unsigned k = 0; k < sizeof offs / sizeof *offs; k++) for (int quick = 0; quick < 2; quick++) {
        g_off = offs[k]; atomic_store(&dm_clk_word, quick ? clk_gate_word(g_off) : 0);
        for (int r = 0; r < 29; r++) if (r != 18) for (uint64_t f = 0; f < 16; f++) one(r, f << 28, !quick);
    }
    one(18, 0, 1);   // no quick way for x18: the long way, which leaves x18 as it is
    {   // a gate one place on from its hash, and a gate with no place in the table
        uint64_t save[CLK_GATE_N + 1]; memcpy(save, dm_clk_gates, sizeof save); memset(dm_clk_gates, 0, sizeof dm_clk_gates); one(3, 0, 1);
        dm_clk_gates[clk_gate_h(g_ret[3])] = 0x7000001000 | 5ull << 56; one(3, 0, 1); clk_gate_add(dm_clk_gates, g_ret[3], 3); one(3, 0, 0);
        memcpy(dm_clk_gates, save, sizeof save); one(3, 0, 0); }

    g_off = 0; g_reg = 0; uint64_t last = 0, back = 0;   // one thread, the two ways in turn: time never goes back
    for (int i = 0; i < 3000000; i++) { if (!(i % 7)) atomic_store_explicit(&dm_clk_word, i % 14 ? 0 : clk_gate_word(0), memory_order_relaxed); uint64_t t = quick_read(g_blk[0]); back += t < last; last = t; }
    CHECK(!back, "%llu of 3,000,000 reads on one thread went back in time", (unsigned long long)back);
    atomic_store(&dm_clk_word, clk_gate_word(0));
    pthread_t th[2]; for (int i = 0; i < 2; i++) pthread_create(&th[i], NULL, pair, (void *)(intptr_t)i);
    for (int i = 0; i < 2; i++) pthread_join(th[i], NULL);
    printf("two threads: %llu of %d reads behind the other's, by %llu ticks at most\n", (unsigned long long)g_back, 2 * ROUNDS, (unsigned long long)g_most);
    CHECK(g_most <= 1, "a read after another thread's was %llu ticks behind it", (unsigned long long)g_most);   // 1: pair() publishes t + 1 when the count has not moved
    for (int quick = 0; quick < 2; quick++) {
        atomic_store(&dm_clk_word, quick ? clk_gate_word(0) : 0); uint64_t best = ~0ull;
        for (int k = 0; k < 5; k++) { uint64_t t0 = now(); for (int i = 0; i < 400000; i++) quick_read(g_blk[0]); uint64_t d = now() - t0; if (d < best) best = d; }
        printf("%s way: %.1f ns a read\n", quick ? "quick" : "long", (double)best / 400000);
    }
    if (fails) { printf("t_android_clkgate: %d failure(s)\n", fails); return 1; }
    printf("t_android_clkgate: ok\n"); return 0;
}
