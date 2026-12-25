// GANUPI: Fast Fusion's camera callback (android/ffn_wide.c): opt-in and build gates, a 16:9 view converted (Hor+ in a wider picture, Vert+ in a narrower one), other views and
// the other registers kept, nonsense left alone. Every shape runs in its own process (the shape is read once).
#include "../android/ffn_wide.c"
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>

static module_t test_modules[1];
module_t *g_mod = test_modules;
int g_nmod;
static void (*callback)(uint64_t *, int);
void gate_obs_set(int id, void (*fn)(uint64_t *, int)) { assert(id == OBS_FFN_WIDE); callback = fn; }

static void view(float fov, float asp, float *of, float *oa) {
    uint64_t r[100] = {0};
    *(float *)&r[32] = fov; *(float *)&r[60] = asp; *(float *)&r[34] = 0.1f; r[19] = 0x1234;
    callback(r, 0);
    *of = *(float *)&r[32]; *oa = *(float *)&r[60];
    assert(*(float *)&r[34] == 0.1f && r[19] == 0x1234);
}

static void check(int which) {   // 0 unset, 1 16:9, 2 another build, 3 21:9, 4 1:1, 5 4:3, 6 the tablet's 479:300
    static const char *shape[] = {NULL, "16:9", "21:9", "21:9", "1:1", "4:3", "479:300"};
    static const double want[] = {0, 0, 0, 21.0 / 9, 1.0, 4.0 / 3, 479.0 / 300};
    g_nmod = 1;
    strcpy(g_mod[0].name, "main");
    strcpy(g_mod[0].build_id, which == 2 ? "0000" : FFN_MAIN_BUILD);
    if (shape[which]) setenv("DM_VK_PICTURE_ASPECT", shape[which], 1); else unsetenv("DM_VK_PICTURE_ASPECT");
    double A = want[which];
    float f, a, f2, a2;
    for (float fov = 30; fov <= 120; fov += 15) {
        view(fov, 16.0f / 9, &f, &a);
        if (!A) { assert(f == fov && a == 16.0f / 9); continue; }
        assert(fabs(a - A) < 1e-6);
        double t0 = tan(fov * M_PI / 360), t = tan(f * M_PI / 360);
        if (A > WS_K169) assert(f == fov);                                     // Hor+: the vertical field stays
        else assert(f > fov && fabs(t * a - t0 * WS_K169) < 2e-3 * t0);        // Vert+: the horizontal reach stays
        view(f, a, &f2, &a2);                                                  // a view of the picture's shape already: kept
        assert(f2 == f && a2 == a);
    }
    view(90, 1.0f, &f, &a); assert(f == 90 && a == 1.0f);                      // a probe's or a shadow's square view
    view(NAN, 16.0f / 9, &f, &a); assert(isnan(f) && a == 16.0f / 9);
    view(0, 16.0f / 9, &f, &a); assert(f == 0 && a == 16.0f / 9);
    view(60, NAN, &f, &a); assert(f == 60 && isnan(a));
}

// Picture detail: 0 the game's own, 1 Lighter, 2 Lightest, 3 both set (Lightest wins)
static void light(int which) {
    if (which & 1) setenv("DM_FFN_LIGHT", "1", 1); else unsetenv("DM_FFN_LIGHT");
    if (which & 2) setenv("DM_FFN_LIGHTEST", "1", 1); else unsetenv("DM_FFN_LIGHTEST");
    int least = which >= 2;
    _Alignas(16) uint8_t o[0x400]; uint64_t r[100];
#define AT(t, off) (*(t *)(void *)(o + (off)))
#define RUN(where) (memset(r, 0, sizeof r), r[1] = (uint64_t)(uintptr_t)o, r[19] = (uint64_t)(uintptr_t)o, callback(r, where))
    static const uint32_t kind[] = {0x31, 0x1f, 0x0e, 0x05};
    for (int i = 0; i < 4; i++) { memset(o, 0, sizeof o); AT(uint32_t, 0x38) = kind[i]; RUN(1); assert(o[0x34] == (least && i < 3)); }
    memset(o, 0, sizeof o); AT(uint32_t, 0x3c) = 160; AT(uint32_t, 0x40) = 24; RUN(2);
    assert(AT(uint32_t, 0x3c) == (which ? 64u : 160u) && AT(uint32_t, 0x40) == 24);   // at most: a smaller grid stays
    AT(float, 0x3c) = 1; RUN(3); assert(AT(float, 0x3c) == (which == 1 ? 0.5f : 1.0f));
    AT(float, 0x90) = 1; RUN(4); assert(AT(float, 0x90) == (which ? 0.5f : 1.0f));
    AT(float, 0x90) = 0.25f; RUN(4); assert(AT(float, 0x90) == 0.25f);
    AT(float, 0x31c) = 1.5f; RUN(5); assert(AT(float, 0x31c) == (least ? 6.0f : which ? 3.0f : 1.5f));
}

int main(void) {
    for (int i = 0; i < 4; i++) {
        pid_t child = fork();
        assert(child >= 0);
        if (!child) { light(i); _exit(0); }
        int status;
        assert(waitpid(child, &status, 0) == child);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) { fprintf(stderr, "ffn light case %d failed\n", i); return 1; }
    }
    for (int i = 0; i < 7; i++) {
        pid_t child = fork();
        assert(child >= 0);
        if (!child) { check(i); _exit(0); }
        int status;
        assert(waitpid(child, &status, 0) == child);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) { fprintf(stderr, "ffn wide case %d failed\n", i); return 1; }
    }
    puts("ffn wide: 7 shape cases (opt-in, build, 21:9, 1:1, 4:3, 479:300) of the camera and 4 of the picture detail passed");
    return 0;
}
