// GANUPI: the guest block's page protections as the host's own memory calls set them (vka_protmap.h; vka_mem.c prot_runs).
// Scene: threads make memory calls over ranges that overlap (the game maps and unmaps guest memory, the dirty tracker protects and unprotects, also in its fault
// handler) while each call writes down what it left. Expected: whenever no call runs, a page the table knows has that protection, however the calls crossed; a page
// touched by one thread at a time is always known; a page no call touched stays VKPM_NEW.
// The memory is a model (one byte a page behind a lock, as the kernel's mmap_lock orders the calls), so the test runs on every host; on Linux and Android the same
// calls are also made for real and compared with /proc/self/maps. A table without the count of running calls must fail the same scene, so the test is shown to see the race.
#include "../../gfx/vk_android/vka_protmap.h"
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

enum { PG = 4096, BLK = 1 << VKPM_BLK, NBLK = 6, NPAGE = NBLK * (BLK / PG), NTH = 4, ROUNDS = 300, CALLS = 60 };
static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uintptr_t LO; static vkpm_tab *T; static int naive, real;
static uint8_t model[NPAGE]; static pthread_mutex_t mm = PTHREAD_MUTEX_INITIALIZER;   // the model: VKPM_HAVE | protection or VKPM_NONE
typedef struct { pthread_mutex_t mu; pthread_cond_t cv; int n; unsigned turn; } meet;   // all NTH + 1 threads meet (macOS has no pthread_barrier_t)
static meet go = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0, 0}, done = {PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, 0, 0};
static void meet_wait(meet *m) {
    pthread_mutex_lock(&m->mu);
    if (++m->n == NTH + 1) { m->n = 0; m->turn++; pthread_cond_broadcast(&m->cv); }
    else for (unsigned t = m->turn; t == m->turn;) pthread_cond_wait(&m->cv, &m->mu);
    pthread_mutex_unlock(&m->mu);
}

static unsigned rnd(unsigned *s) { *s = *s * 1103515245u + 12345u; return (*s >> 16) & 0x7fff; }
static void call(unsigned *s, uintptr_t a, size_t n, uint8_t v) {
    vkpm_call c = {0}; if (!naive) c = vkpm_begin(T, a, n);
    if (real) {
        long r = v == VKPM_NONE ? munmap((void *)a, n) : (long)(mmap((void *)a, n, v & 7, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == (void *)a ? 0 : -1);
        if (r) v = VKPM_UNK;
    } else {
        pthread_mutex_lock(&mm); memset(&model[(a - LO) / PG], v, n / PG); pthread_mutex_unlock(&mm);
    }
    if (!(rnd(s) & 3)) sched_yield();   // between the call and what is written down
    if (naive) vkpm_set(T, a, a + n, v); else vkpm_end(&c, v);
}
static void *worker(void *arg) {
    unsigned s = 77u + (unsigned)(uintptr_t)arg * 1000u;
    static const uint8_t st[4] = {VKPM_HAVE | PROT_READ, VKPM_HAVE | PROT_READ | PROT_WRITE, VKPM_HAVE, VKPM_NONE};
    for (int r = 0; r < ROUNDS; r++) {
        meet_wait(&go);
        for (int i = 0; i < CALLS; i++) {   // the last block is left alone; the one before it belongs to thread 0 alone
            int own = (uintptr_t)arg == 0 && !(rnd(&s) & 7), first = own ? (NBLK - 2) * (BLK / PG) : 0, room = own ? BLK / PG : (NBLK - 2) * (BLK / PG);
            int p = (int)(rnd(&s) % (unsigned)room), n = 1 + (int)(rnd(&s) % 90u); if (n > room - p) n = room - p;
            call(&s, LO + (uintptr_t)(first + p) * PG, (size_t)n * PG, st[rnd(&s) & 3]);
        }
        meet_wait(&done);
    }
    return NULL;
}
#ifdef __linux__
static void truth_real(uint8_t *t) {   // /proc/self/maps into the model's form
    memset(t, VKPM_NONE, NPAGE);
    FILE *f = fopen("/proc/self/maps", "re"); char ln[512]; if (!f) return;
    while (fgets(ln, sizeof ln, f)) {
        unsigned long a, b; char pm[8]; if (sscanf(ln, "%lx-%lx %7s", &a, &b, pm) != 3) continue;
        uint8_t v = VKPM_HAVE | (pm[0] == 'r' ? PROT_READ : 0) | (pm[1] == 'w' ? PROT_WRITE : 0) | (pm[2] == 'x' ? PROT_EXEC : 0);
        for (uintptr_t x = a > LO ? a : LO; x < b && x < LO + (uintptr_t)NPAGE * PG; x += PG) t[(x - LO) / PG] = v;
    }
    fclose(f);
}
#endif
static long scene(int is_naive, int is_real, int check) {   // the pages known wrongly over all rounds
    naive = is_naive; real = is_real; memset(model, VKPM_HAVE, sizeof model);
    T = vkpm_new(LO, LO + (uintptr_t)NPAGE * PG); if (!T) { printf("no memory\n"); return -1; }
    pthread_t th[NTH]; for (uintptr_t i = 0; i < NTH; i++) pthread_create(&th[i], NULL, worker, (void *)i);
    long wrong = 0, known = 0, seen = 0, lost = 0; static uint8_t t[NPAGE];
    for (int r = 0; r < ROUNDS; r++) {
        meet_wait(&go); meet_wait(&done);
        memcpy(t, model, sizeof t);
#ifdef __linux__
        if (real) truth_real(t);
#endif
        for (int i = 0; i < NPAGE; i++) {
            uint8_t s = vkpm_at(T, LO + (uintptr_t)i * PG); int blk = i / (BLK / PG);
            if (vkpm_busy(T, LO + (uintptr_t)i * PG)) wrong++;
            if (blk == NBLK - 1) { if (s != VKPM_NEW) wrong++; continue; }
            if (s == VKPM_NEW) continue;
            seen++;
            if (s == VKPM_UNK) { if (blk == NBLK - 2) lost++; continue; }
            known++;
            if (s != t[i]) wrong++;
        }
    }
    for (int i = 0; i < NTH; i++) pthread_join(th[i], NULL);
    if (check) { CHECK(!wrong, "%s: %ld pages known wrongly", real ? "real calls" : "model", wrong); CHECK(!lost, "%ld pages of one thread's block not known", lost); CHECK(known, "nothing known"); }
    printf("%s%s: %ld pages looked at, %.1f %% known, %ld wrong\n", real ? "real calls" : "model", naive ? " without the count" : "", seen, seen ? 100.0 * known / seen : 0.0, wrong);
    free((void *)T->pg); free((void *)T->run); free(T);
    return wrong;
}
int main(void) {
    // One thread: states, clipping at the table's ends, a call beside a running one
    LO = (uintptr_t)1 << 38;
    vkpm_tab *t = vkpm_new(LO, LO + 4 * BLK); if (!t) return 1;
    CHECK(vkpm_at(t, LO) == VKPM_NEW, "a new table");
    vkpm_call c = vkpm_begin(t, LO - BLK, BLK + 2 * PG); CHECK(vkpm_busy(t, LO), "running"); vkpm_end(&c, VKPM_HAVE | PROT_READ);
    CHECK(vkpm_prot(vkpm_at(t, LO + PG)) == PROT_READ && vkpm_at(t, LO + 2 * PG) == VKPM_NEW && !vkpm_busy(t, LO), "clipped at the start");
    c = vkpm_begin(t, LO + 4 * BLK - PG, 3 * PG); vkpm_end(&c, VKPM_NONE); CHECK(vkpm_prot(vkpm_at(t, LO + 4 * BLK - PG)) == -1, "clipped at the end");
    c = vkpm_begin(t, LO + 4 * BLK, PG); CHECK(!c.t, "outside"); vkpm_end(&c, VKPM_NONE);
    c = vkpm_begin(NULL, LO, PG); vkpm_end(&c, VKPM_NONE);
    vkpm_call a = vkpm_begin(t, LO, BLK + PG), b = vkpm_begin(t, LO + BLK, PG);   // they cross in block 1 only
    vkpm_end(&b, VKPM_HAVE); CHECK(vkpm_at(t, LO + BLK) == VKPM_UNK, "the second call beside the first");
    vkpm_end(&a, VKPM_HAVE | PROT_WRITE); CHECK(vkpm_at(t, LO + BLK) == VKPM_UNK && vkpm_at(t, LO) == VKPM_UNK, "the first call beside the second");
    a = vkpm_begin(t, LO, BLK + PG); vkpm_end(&a, VKPM_HAVE | PROT_READ | PROT_WRITE); CHECK(vkpm_prot(vkpm_at(t, LO + BLK)) == (PROT_READ | PROT_WRITE), "alone again: known again");
    free((void *)t->pg); free((void *)t->run); free(t);
    scene(0, 0, 1);
    CHECK(scene(1, 0, 0) > 0, "the scene does not show the race without the count of running calls");
#ifdef __linux__
    if (sysconf(_SC_PAGESIZE) == PG) {
        void *m = mmap(NULL, (size_t)(NPAGE * PG) + BLK, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        CHECK(m != MAP_FAILED, "mmap");
        LO = ((uintptr_t)m + BLK - 1) & ~(uintptr_t)(BLK - 1);
        // (munmap leaves holes another thread's stack or heap could take: the threads run already, and the test's own memory is allocated before the calls)
        scene(0, 1, 1);
    }
#endif
    printf(bad ? "t_android_protmap: %d FAILED\n" : "t_android_protmap: OK\n", bad);
    return bad != 0;
}
