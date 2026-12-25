// SPDX-License-Identifier: GPL-3.0-or-later
// GANUPI: Fast Fusion (Switch 2), main v262144 (build ID e76e60ef4fe21decb40223b5de5e6396): 3D cameras that follow the picture's shape (Game settings > Display > Fill).
//
// The game draws a 1920x1080 frame in handheld play, whose size its scripts and data hold; the present shows it at the picture's shape (DM_VK_PICTURE_ASPECT=<w>:<h>,
// vka_present.c), so what is drawn has to be authored for that shape. See wide_shape.h. No size changes: the GPU draws the pixels it drew before.
// Gate frame (entry.S dm_gate): x0..x30 at r[0..30], q0..q31 at r[32 + 2 * n]; a write to a register takes effect when the gate returns.
//
// One function makes every perspective the scene's cameras draw with (Shin'en's w3d): the camera component's update, main+0x6d6c0 (x0 the ComCamera). It divides its viewport's
// width by its height (main+0x6d728, into s14 and the component's +0x3ac), reads the near and far planes and the vertical field of view in degrees (+0xf4, +0xf8, +0xfc) and
// builds the projection from cot(s0 x pi / 360) and s14. The gate stands on `fcvt d0,s0` (main+0x6d8f4), after the three are loaded and before any is used. The frustum's
// corners and planes are made from that matrix (main+0x13f8c reads the aspect back from it), so culling follows. An aspect within 0.008 of 16:9 becomes the picture's; in a
// narrower picture the field of view grows so that the horizontal reach stays (Vert+). Another aspect is kept: the square views of probes and shadows. Both values are made
// again from the component's own fields at each update, so nothing is converted twice.
// (The engine's other two setters, CCamera::SetPerspective main+0x1396c and CFrustum::UpdatePerspective main+0x13bcc, are the scripts' and were not called in the title, the
// menus or a race.)
//
// Not done: the 2D layer (menus, race display) is drawn with the frame, so it fills the picture with it and stretches by the ratio of the shapes (a ninth higher at 16:10).
//
// Also here, on the same observation ID: Game settings > Game options > Picture detail (ffn_light below).
#include "wide_shape.h"

#define FFN_MAIN_BUILD "e76e60ef4fe21decb40223b5de5e6396"

static ws_cfg_t g_cfg = WS_CFG_INIT;
static _Atomic int g_logged;

// Picture detail: DM_FFN_LIGHT (Lighter) and DM_FFN_LIGHTEST (Lightest; wins), read once. The places and what they mean are Ounce2NX's finds for this build (games/fast-fusion/game.ini's
// "ao", "refl", "mblur", "lod", "vfog" and "gi" options, https://github.com/traumzip/Ounce2NX, MIT, "Copyright (c) 2026 Ounce2NX contributors": android/NOTICE.md); its code cave's
// words are these handlers here. The sun shadows left out (Lightest) are plain option_patch rows (dm/games/040041E0212AE000/game.tsv).
enum { FL_AO = 1, FL_REFL = 2, FL_BLUR = 4, FL_FOG = 8, FL_REFL_HALF = 16, FL_GI_HALF = 32, FL_LOD2 = 64, FL_LOD4 = 128 };
static int ffn_light_set(void) {
    static _Atomic int set = -1; int s = atomic_load_explicit(&set, memory_order_relaxed);
    if (s >= 0) return s;
    const char *l = getenv("DM_FFN_LIGHT"), *q = getenv("DM_FFN_LIGHTEST");
    s = q && *q == '1' ? FL_AO | FL_REFL | FL_BLUR | FL_FOG | FL_GI_HALF | FL_LOD4 : l && *l == '1' ? FL_FOG | FL_REFL_HALF | FL_GI_HALF | FL_LOD2 : 0;
    if (atomic_exchange(&set, s) < 0 && s) LOG("ffn light: %s", s & FL_LOD4 ? "Lightest" : "Lighter");
    return s;
}
static void at_most_u(uint64_t p, uint32_t v) { uint32_t *q = (uint32_t *)(uintptr_t)p; if (*q > v) *q = v; }
static void at_most_f(uint64_t p, float v) { float *q = (float *)(uintptr_t)p; if (*q > v) *q = v; }
static void ffn_light(uint64_t *r, int where) {
    int on = ffn_light_set();
    if (!on) return;
    switch (where) {
    case 1: {   // the loop over a camera's effects: x1 the effect, +0x34 "off", +0x38 its kind
        uint32_t kind = *(uint32_t *)(uintptr_t)(r[1] + 0x38);
        if ((kind == 0x31 && on & FL_AO) || (kind == 0x1f && on & FL_REFL) || (kind == 0x0e && on & FL_BLUR)) *(uint8_t *)(uintptr_t)(r[1] + 0x34) = 1;
        break; }
    case 2: if (on & FL_FOG) { at_most_u(r[1] + 0x3c, 64); at_most_u(r[1] + 0x40, 32); } break;       // the volumetric fog's renderer: x1 its settings, the grid's width and depth
    case 3: if (on & FL_REFL_HALF) at_most_f(r[1] + 0x3c, 0.5f); break;                                // the screen reflections' renderer: x1 its settings, its size as a part of the picture's
    case 4: if (on & FL_GI_HALF) at_most_f(r[1] + 0x90, 0.5f); break;                                  // the light probes' renderer: the same
    case 5: if (on & (FL_LOD2 | FL_LOD4)) *(float *)(uintptr_t)(r[19] + 0x31c) *= on & FL_LOD4 ? 4 : 2; break;   // a render pass was copied to x19: the error in pixels a coarser mesh may have
    }
}

static void ffn_wide_gate(uint64_t *r, int param) {
    if (param) { ffn_light(r, param); return; }
    double A = ws_aspect(&g_cfg, FFN_MAIN_BUILD, "ffn");
    if (!A) return;
    float *fov = (float *)(void *)&r[32], *asp = (float *)(void *)&r[32 + 2 * 14], f0 = *fov;
    if (!(f0 > 1.0f && f0 < 175.0f) || !ws_close_to(*asp, WS_K169, 0.008)) return;
    *asp = (float)A;
    if (A < WS_K169) *fov = (float)(ws_vertplus_half((float)tan(f0 * M_PI / 360), A) * 360 / M_PI);
    if (!atomic_exchange_explicit(&g_logged, 1, memory_order_relaxed)) LOG("ffn wide: camera view aspect %.4f -> %.4f, field of view %.2f -> %.2f degrees", WS_K169, A, f0, *fov);
}

__attribute__((constructor)) static void ffn_wide_attach(void) { gate_obs_set(OBS_FFN_WIDE, ffn_wide_gate); }
