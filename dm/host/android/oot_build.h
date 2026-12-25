// SPDX-License-Identifier: MIT
// Ocarina of Time (Switch 2): the builds of main the game's own gates (patches.tsv) know, for oot_wide.c, oot_foliage.c, oot_shadow.c and oot_fog.c. The offsets inside the game's
// objects are the same in both; the few main-relative addresses the callbacks compare with are tables indexed by oot_build().
#ifndef OOT_BUILD_H
#define OOT_BUILD_H
#include <string.h>
#include "../dm.h"
#define OOT_BUILD_111 "e0f3ccfaf50065ae4ea01eb5aeb13b1a"   // v131072
#define OOT_BUILD_113 "b28817987aebb30dd74f48b5868d0847"   // v262144
enum { OOT_111, OOT_113, OOT_BUILDS };
static const char *const k_oot_build[OOT_BUILDS] = {OOT_BUILD_111, OOT_BUILD_113};
static inline int oot_build(void) {   // which of them runs, -1 for any other main
    const char *b = dm_main_build();
    for (int i = 0; i < OOT_BUILDS; i++) if (!strcmp(b, k_oot_build[i])) return i;
    return -1;
}
#endif
