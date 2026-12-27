// The frame rate the launcher's overlay shows (nxhost_fps, vk_android.h): the present thread counts each image it hands to the swapchain (vka_fps_note), the game's own
// frames apart from frames the frame generation made (vka_framegen.c), and publishes the counts once a second. Nothing is drawn here: the launcher reads the numbers through JNI,
// draws its text into a bitmap and hands it back (nxhost_overlay_set), and the present draws that into the game's images (vka_present.c ovl_draw). The log gets the same
// numbers every 15 s ("[vk] fps: ...")
#if defined(__ANDROID__)
#include "vka.h"
#include "vk_android.h"

static float gpu_ms(void);
static uint64_t g_win_t0, g_base_n, g_out_n, g_base_ns_sum, g_last_base, g_log_t;   // present thread only
static _Atomic uint32_t g_pub_base, g_pub_out, g_pub_ft;   // published: fps x 100, fps x 100, frame time in µs
static _Atomic uint64_t g_pub_t;                          // when they were published (now_ns)
static _Atomic int g_fg_state, g_fg_mult;                 // frame generation: 0 off, 1 generating, 2 on but not generating (warming up, paced out), -1 unavailable; frames per game frame

uint64_t vka_frame(void); double mtl_gpu_ms(uint64_t f);
void vka_fps_fg(int state, int mult) { atomic_store(&g_fg_state, state); atomic_store(&g_fg_mult, mult); }

// GANUPI: the GPU's time for what comes after the game's own frame: SMAA, the upscaler, the CRT filter, the launcher's overlay, the copy to the screen and the generated
// frames. The replay's timestamps (mtl_gpu_ms) end with the game's frame, so the overlay said 25 ms of GPU in a 33.4 ms frame while the kernel had the GPU busy 91 to
// 99 % of the time, and a game that could not go faster looked as if it could. Two timestamps around each of those command buffers, the first once all earlier work is
// done; read without waiting when their turn comes again, NDISP command buffers later. Present thread only
enum { NDISP = 64 };
static struct { PFN_vkCmdWriteTimestamp write; PFN_vkCmdResetQueryPool reset; PFN_vkGetQueryPoolResults get; VkQueryPool qp; int state; unsigned at; uint8_t used[NDISP]; uint64_t ticks; } D;
static _Atomic uint32_t g_pub_disp;   // published: µs a game frame
int vka_disp_gpu_begin(VkCommandBuffer cb) {   // what vka_disp_gpu_end takes, -1 without timestamps
    if (!D.state) {
        PFN_vkCreateQueryPool create = (PFN_vkCreateQueryPool)vk.vkGetDeviceProcAddr(V.dev, "vkCreateQueryPool");
        D.write = (PFN_vkCmdWriteTimestamp)vk.vkGetDeviceProcAddr(V.dev, "vkCmdWriteTimestamp"); D.reset = (PFN_vkCmdResetQueryPool)vk.vkGetDeviceProcAddr(V.dev, "vkCmdResetQueryPool");
        D.get = (PFN_vkGetQueryPoolResults)vk.vkGetDeviceProcAddr(V.dev, "vkGetQueryPoolResults");
        VkQueryPoolCreateInfo ci = {VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2 * NDISP};
        double g = mtl_gpu_ms(vka_frame() > 9 ? vka_frame() - 9 : 0);
        if (g < 0) return -1;   // (the replay has no time yet: asked again; a queue without timestamps never has one)
        D.state = create && D.write && D.reset && D.get && V.props.limits.timestampPeriod > 0 && !create(V.dev, &ci, NULL, &D.qp) ? 1 : -1;
    }
    if (D.state < 0) return -1;
    unsigned i = D.at++ % NDISP; uint64_t v[2];
    if (D.used[i] && D.get(V.dev, D.qp, 2 * i, 2, sizeof v, v, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && v[1] > v[0]) D.ticks += v[1] - v[0];
    D.used[i] = 1; D.reset(cb, D.qp, 2 * i, 2); D.write(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, D.qp, 2 * i);
    return (int)i;
}
void vka_disp_gpu_end(VkCommandBuffer cb, int i) { if (i >= 0) D.write(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, D.qp, 2 * (uint32_t)i + 1); }

void vka_fps_note(int shown, int generated) {
    if (!shown) return;
    uint64_t t = now_ns();
    if (!g_win_t0) g_win_t0 = t;
    g_out_n++;
    if (!generated) {
        if (g_last_base && t - g_last_base < 1000000000ull) g_base_ns_sum += t - g_last_base;
        g_last_base = t; g_base_n++;
    }
    uint64_t dt = t - g_win_t0;
    if (dt < 1000000000ull) return;
    double s = dt / 1e9;
    atomic_store(&g_pub_base, (uint32_t)(g_base_n / s * 100 + 0.5));
    atomic_store(&g_pub_out, (uint32_t)(g_out_n / s * 100 + 0.5));
    atomic_store(&g_pub_ft, g_base_n ? (uint32_t)(g_base_ns_sum / g_base_n / 1000) : 0);
    uint32_t disp = g_base_n ? (uint32_t)(D.ticks * (double)V.props.limits.timestampPeriod / 1e3 / g_base_n) : 0; D.ticks = 0; atomic_store(&g_pub_disp, disp);
    atomic_store(&g_pub_t, t);
    if (t - g_log_t >= 15000000000ull) {
        g_log_t = t;
        int st = atomic_load(&g_fg_state);
        VLOG("fps: %.1f game frames a second (%.1f ms), %.1f presented%s; GPU %.1f ms a game frame, %.1f of them for the display and generated frames", g_base_n / s, g_base_n ? g_base_ns_sum / g_base_n / 1e6 : 0.0, g_out_n / s,
             st == 1 ? " (frame generation on)" : st == 2 ? " (frame generation on, not generating)" : st < 0 ? " (frame generation unavailable)" : "", gpu_ms(), disp / 1e3);
    }
    g_win_t0 = t; g_base_n = g_out_n = g_base_ns_sum = 0;
}

// The GPU's busy time a frame, averaged over up to 32 recent frames whose time is in (vka_exec.c reads two timestamps per submission; a frame's time is in 8 frames
// later), and the display's part (vka_disp_gpu_begin): only when the overlay asks (twice a second), a few atomic loads a frame. -1 without GPU timestamps
static float gpu_ms(void) {
    uint64_t f = vka_frame(); double sum = 0; int n = 0;
    for (uint64_t i = f > 41 ? f - 41 : 0; i + 9 <= f; i++) { double g = mtl_gpu_ms(i); if (g >= 0) { sum += g; n++; } }
    return n ? (float)(sum / n) + atomic_load(&g_pub_disp) / 1000.0f : -1;
}

int nxhost_fps(float *out, int n) {
    float v[6];
    uint64_t t = atomic_load(&g_pub_t);
    int fresh = t && now_ns() - t < 2500000000ull;   // no present for 2.5 s (a load, the app in the background): nothing to show
    v[0] = fresh ? atomic_load(&g_pub_base) / 100.0f : 0;
    v[1] = fresh ? atomic_load(&g_pub_out) / 100.0f : 0;
    v[2] = fresh ? atomic_load(&g_pub_ft) / 1000.0f : 0;
    v[3] = (float)atomic_load(&g_fg_state);
    v[4] = (float)atomic_load(&g_fg_mult);
    v[5] = fresh && n > 5 ? gpu_ms() : -1;
    for (int i = 0; i < n && i < 6; i++) out[i] = v[i];
    return fresh;
}
#endif
