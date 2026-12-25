// SPDX-License-Identifier: MIT
// Ocarina of Time (Switch 2): the value of a picture lever (draw distance, fog at the cut, foliage distance, shadow range, model detail distance) for oot_wide.c, oot_foliage.c,
// oot_shadow.c and oot_fog.c. A lever's own switch wins (the game's Advanced page, ctl.txt); without one, Game options > Picture detail gives it: DM_OOT_LIGHT (Lighter) or
// DM_OOT_LIGHTEST (Lightest; wins), read once at the start; without that, NULL: the game's own. A lever set to its "Full" value (0, or 100 for foliage, 1 for model detail) turns that
// part of the choice off again. The numbers are this game's (the levers' files say what each does); the measurements are in the game's README.md, "Picture detail".
#ifndef OOT_LIGHT_H
#define OOT_LIGHT_H
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *name, *lighter, *lightest; } oot_light_t;
static const oot_light_t k_oot_light[] = {
    {"DM_OOT_DRAW_DISTANCE", "300", "100"},
    {"DM_OOT_FOG_AT_CUT", "1", "1"},   // the cut fades into the game's own haze instead of a hard horizon
    {"DM_OOT_FOLIAGE_DISTANCE", "50", "25"},
    {"DM_OOT_SHADOW_RANGE", "200", "100"},   // the gameplay scenes fade the moving shadow out by 200 m: at 200 only unseen work goes
    {"DM_OOT_LOD_SCALE", "0.5", "0.3"},
};
static inline int oot_light_level(void) {   // 0 the game's own, 1 Lighter, 2 Lightest
    static _Atomic int level = -1;
    int v = atomic_load_explicit(&level, memory_order_relaxed);
    if (v >= 0) return v;
    const char *l = getenv("DM_OOT_LIGHT"), *q = getenv("DM_OOT_LIGHTEST");
    v = q && !strcmp(q, "1") ? 2 : l && !strcmp(l, "1") ? 1 : 0;
    atomic_store_explicit(&level, v, memory_order_relaxed);
    return v;
}
static inline const char *oot_lever(const char *name) {
    const char *e = getenv(name);
    if (e && *e) return e;
    int v = oot_light_level();
    if (v)
        for (size_t i = 0; i < sizeof k_oot_light / sizeof *k_oot_light; i++)
            if (!strcmp(k_oot_light[i].name, name)) return v == 2 ? k_oot_light[i].lightest : k_oot_light[i].lighter;
    return NULL;
}
#endif
