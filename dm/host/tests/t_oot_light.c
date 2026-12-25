// Ocarina of Time's Picture detail (android/oot_light.h): what a lever reads without a choice, with Lighter, with Lightest, with both, and with its own switch set beside a choice.
// Every case runs in its own process (the choice is read once).
#include "../android/oot_light.h"
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

static void is(const char *name, const char *want) {
    const char *v = oot_lever(name);
    if (want ? !v || strcmp(v, want) : v != NULL) { fprintf(stderr, "%s: %s, not %s\n", name, v ? v : "(none)", want ? want : "(none)"); _exit(1); }
}
static void check(int which) {   // bit 0 Lighter, bit 1 Lightest
    if (which & 1) setenv("DM_OOT_LIGHT", "1", 1); else unsetenv("DM_OOT_LIGHT");
    if (which & 2) setenv("DM_OOT_LIGHTEST", "1", 1); else setenv("DM_OOT_LIGHTEST", "0", 1);   // the launcher's 0 is off
    const char *want[4][5] = {{NULL, NULL, NULL, NULL, NULL}, {"300", "1", "50", "200", "0.5"}, {"100", "1", "25", "100", "0.3"}, {"100", "1", "25", "100", "0.3"}};
    const char *name[5] = {"DM_OOT_DRAW_DISTANCE", "DM_OOT_FOG_AT_CUT", "DM_OOT_FOLIAGE_DISTANCE", "DM_OOT_SHADOW_RANGE", "DM_OOT_LOD_SCALE"};
    for (int i = 0; i < 5; i++) unsetenv(name[i]);
    for (int i = 0; i < 5; i++) is(name[i], want[which][i]);
    is("DM_OOT_WIDE_KEEP", NULL);   // no lever of the choice
    // a lever's own switch wins, its "0" too (the part is off again), an empty one is no value, and the others keep the choice's
    setenv(name[0], "0", 1); is(name[0], "0"); is(name[2], want[which][2]);
    setenv(name[0], "150", 1); is(name[0], "150");
    setenv(name[0], "", 1); is(name[0], want[which][0]);
    // the choice is read once: a later change waits for the next start
    setenv("DM_OOT_LIGHTEST", which & 2 ? "0" : "1", 1);
    is(name[0], want[which][0]);
}
int main(void) {
    for (int i = 0; i < 4; i++) {
        pid_t child = fork();
        assert(child >= 0);
        if (!child) { check(i); _exit(0); }
        int status;
        assert(waitpid(child, &status, 0) == child);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) { fprintf(stderr, "oot light case %d failed\n", i); return 1; }
    }
    puts("oot light: 4 Picture detail cases passed");
    return 0;
}
