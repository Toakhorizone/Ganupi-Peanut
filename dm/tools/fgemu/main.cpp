// GANUPI: the frame generation's shaders run on the Mac over frames recorded with DM_FG_CHECK (fgukur.sh, then siap.sh makes the .rgb files).
// fgemu <folder> [stray=2 bad=12 unsure=0 cut=64 out=<count> dev=1] : for every pair in the folder the middle frame is generated from the frame before, the frame after and
// the engine's recorded vectors, and compared with the game's own frame that was left out. Prints, over the pixels that move (the two frames differ by 16 of 255 in luma):
// the mean difference and the share that differs by 32 or more, for the generated frame, the frame before as it is, and the mean of both; dev=1 adds how far the picture
// is from the tablet's own (gen0), which says whether this runner does what the tablet does
#include "glsl.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <algorithm>
#include <dirent.h>
namespace glsl {
thread_local uvec3 gl_GlobalInvocationID, gl_LocalInvocationID, gl_WorkGroupID; thread_local uint gl_LocalInvocationIndex; std::atomic<long> g_stat[64];
#define SH(n) namespace sh_##n { void bind(int i, Tex *t); void run(const void *push, size_t bytes, int ew, int eh, int y0, int y1); }
SH(down) SH(search) SH(smooth) SH(still) SH(warp)
}
using namespace glsl;
typedef void (*runfn)(const void *, size_t, int, int, int, int);
static void dispatch(runfn f, const void *push, size_t bytes, int ew, int eh) {
    f(push, bytes, ew, eh, 0, 0);   // (the push constants, once)
    int rows = (eh + 7) / 8, nt = (int)std::max(1u, std::thread::hardware_concurrency()); std::vector<std::thread> th;
    for (int t = 0; t < nt; t++) th.emplace_back([=] { f(nullptr, 0, ew, eh, rows * t / nt, rows * (t + 1) / nt); });
    for (auto &t : th) t.join();
}
static bool load_rgb(const std::string &path, Tex &t, int w, int h) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return false; std::vector<uint8_t> b((size_t)w * h * 3); bool ok = fread(b.data(), 1, b.size(), f) == b.size(); fclose(f);
    t.make(w, h, true); for (size_t i = 0; i < (size_t)w * h; i++) { t.d[4 * i] = b[3 * i] / 255.0f; t.d[4 * i + 1] = b[3 * i + 1] / 255.0f; t.d[4 * i + 2] = b[3 * i + 2] / 255.0f; t.d[4 * i + 3] = 1; }
    return ok;
}
static float half(uint16_t h) { uint32_t s = h >> 15, e = h >> 10 & 31, m = h & 1023; float v = e == 0 ? m / 16777216.0f : e == 31 ? 65504.0f : (1.0f + m / 1024.0f) * (float)(1u << e) / 32768.0f; return s ? -v : v; }
static bool load_mv(const std::string &path, Tex &t) {
    FILE *f = fopen(path.c_str(), "rb"); if (!f) return false; int32_t wh[2]; if (fread(wh, 4, 2, f) != 2) { fclose(f); return false; }
    std::vector<uint16_t> b((size_t)wh[0] * wh[1] * 4); bool ok = fread(b.data(), 2, b.size(), f) == b.size(); fclose(f);
    t.make(wh[0], wh[1], false); for (size_t i = 0; i < b.size(); i++) t.d[i] = half(b[i]);
    return ok;
}
static inline float luma(const Tex &t, size_t i) { return 255.0f * (0.299f * t.d[4 * i] + 0.587f * t.d[4 * i + 1] + 0.114f * t.d[4 * i + 2]); }
static void save_ppm(const std::string &path, const Tex &t) { FILE *f = fopen(path.c_str(), "wb"); if (!f) return; fprintf(f, "P6\n%d %d\n255\n", t.w, t.h);
    std::vector<uint8_t> b((size_t)t.w * t.h * 3); for (size_t i = 0; i < (size_t)t.w * t.h; i++) for (int k = 0; k < 3; k++) b[3 * i + k] = (uint8_t)std::lround(t.d[4 * i + k] * 255.0f); fwrite(b.data(), 1, b.size(), f); fclose(f); }
int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "fgemu <folder> [name=value ...]\n"); return 2; }
    std::string dir = argv[1]; float stray = 2, bad = 12, unsure = 0, cut = 64; int out = -1, dev = 0, quiet = 0, diag = 0; double dg[4] = {0, 0, 0, 0}; int W = 1916, H = 1200;
    if (FILE *f = fopen((dir + "/size.txt").c_str(), "r")) { if (fscanf(f, "%d %d", &W, &H) != 2) { W = 1916; H = 1200; } fclose(f); }   // (prep.sh writes it)
    for (int i = 2; i < argc; i++) { std::string a = argv[i]; size_t e = a.find('='); if (e == std::string::npos) continue; std::string k = a.substr(0, e); float v = (float)atof(a.c_str() + e + 1);
        if (k == "stray") stray = v; else if (k == "bad") bad = v; else if (k == "unsure") unsure = v; else if (k == "cut") cut = v; else if (k == "out") out = (int)v; else if (k == "dev") dev = (int)v; else if (k == "quiet") quiet = (int)v; else if (k == "diag") diag = (int)v; }
    std::vector<int> counts; if (DIR *d = opendir(dir.c_str())) { while (dirent *e = readdir(d)) { int c; char tail[32]; if (sscanf(e->d_name, "lsfg-%d-%31s", &c, tail) == 2 && !strcmp(tail, "mv.bin")) counts.push_back(c); } closedir(d); }
    std::sort(counts.begin(), counts.end());
    double tn = 0, ts[3] = {0, 0, 0}, tk[3] = {0, 0, 0}, tdev = 0; int nf = 0;
    if (!quiet) printf("frame   moving    error gen/before/mix     broken %% gen/before/mix%s\n", dev ? "   from the tablet's" : "");
    double sharp[2] = {0, 0};   // brightness steps to the next pixels: generated, the game's own
    for (int c : counts) {
        auto P = [&](int n, const char *what) { return dir + "/lsfg-" + std::to_string(n) + "-" + what; };
        Tex A, B, T, mv, D; if (!load_rgb(P(c - 1, "in.rgb"), A, W, H) || !load_rgb(P(c, "in.rgb"), B, W, H) || !load_rgb(P(c, "truth.rgb"), T, W, H) || !load_mv(P(c, "mv.bin"), mv)) continue;
        int i = c & 1, sw = (W + 3) / 4, sh = (H + 3) / 4, lw = mv.w * 8, lh = mv.h * 8; Tex *fr[2]; fr[i] = &B; fr[1 - i] = &A;
        Tex small[2], vec0, vec1, still, mark, ink, gen; for (auto &s : small) s.make(sw, sh, true); vec0.make(sw, sh, false); vec1.make(sw, sh, false); still.make(W, H, true); mark.make(sw, sh, true);
        ink.make((sw + 7) / 8, (sh + 7) / 8, true); gen.make(W, H, true);
        struct { float inv[2]; int mode; } pd = {{1.0f / sw, 1.0f / sh}, 1};
        for (int k = 0; k < 2; k++) { sh_down::bind(0, fr[k]); sh_down::bind(1, &small[k]); dispatch(sh_down::run, &pd, sizeof pd, sw, sh); }
        struct { float inv[2], scale[2], t; } ps = {{1.0f / sw, 1.0f / sh}, {(float)sw / lw, (float)sh / lh}, 0.5f};
        sh_search::bind(0, &small[1 - i]); sh_search::bind(1, &small[i]); sh_search::bind(2, &mv); sh_search::bind(3, &vec0); dispatch(sh_search::run, &ps, sizeof ps, sw, sh);
        sh_still::bind(0, fr[0]); sh_still::bind(1, fr[1]); sh_still::bind(2, &still); dispatch(sh_still::run, nullptr, 0, W, H);
        struct { float cut, mode, stray, bad; } pm = {cut, unsure, stray, bad};
        sh_smooth::bind(0, &vec0); sh_smooth::bind(1, &still); sh_smooth::bind(2, fr[0]); sh_smooth::bind(3, &vec1); sh_smooth::bind(4, &mark); sh_smooth::bind(5, &ink); dispatch(sh_smooth::run, &pm, sizeof pm, sw, sh);
        struct { float inv[2], scale[2], t, cut, mode; } pw = {{1.0f / W, 1.0f / H}, {1.0f / sw, 1.0f / sh}, 0.5f, cut, unsure};
        sh_warp::bind(0, fr[1 - i]); sh_warp::bind(1, fr[i]); sh_warp::bind(2, &vec1); sh_warp::bind(3, &still); sh_warp::bind(4, &mark); sh_warp::bind(5, &ink); sh_warp::bind(6, &gen); sh_warp::bind(7, &T); dispatch(sh_warp::run, &pw, sizeof pw, W, H);
        double n = 0, s[3] = {0, 0, 0}, k[3] = {0, 0, 0}, dd = 0; bool hasd = dev && load_rgb(P(c, "gen0.rgb"), D, W, H);
        for (size_t q = 0; q < (size_t)W * H; q++) {
            float la = luma(A, q), lb = luma(B, q), lt = luma(T, q), lg = luma(gen, q);
            if (hasd) dd += std::fabs(lg - luma(D, q));
            if (std::fabs(la - lb) < 16) continue;
            float e[3] = {std::fabs(lg - lt), std::fabs(la - lt), std::fabs(0.5f * (la + lb) - lt)}; n++;
            for (int j = 0; j < 3; j++) { s[j] += e[j]; k[j] += e[j] >= 32; }
            if (q % W + 1 < (size_t)W && q + W < (size_t)W * H) { sharp[0] += std::fabs(lg - luma(gen, q + 1)) + std::fabs(lg - luma(gen, q + W)); sharp[1] += std::fabs(lt - luma(T, q + 1)) + std::fabs(lt - luma(T, q + W)); }
        }
        if (diag) {   // of the broken pixels: could any vector at hand have given the right pixel (either end, or their mean)? any vector around? any vector at all within 24 pixels?
            auto lum = [&](const Tex &t, float x, float y) { Sampler sm{&t}; vec4 v = textureLod(sm, vec2(x / W, y / H), 0); return 255.0f * (0.299f * v.x + 0.587f * v.y + 0.114f * v.z); };
            auto fits = [&](float cx, float cy, float vx, float vy, float lt) { float x = lum(A, cx - 0.5f * vx, cy - 0.5f * vy), y = lum(B, cx + 0.5f * vx, cy + 0.5f * vy); return std::fabs(x - lt) < 16 || std::fabs(y - lt) < 16 || std::fabs(0.5f * (x + y) - lt) < 16; };
            float kx = (float)W / sw, ky = (float)H / sh;
            for (int y = 0; y < H; y += 3) for (int x = 0; x < W; x += 3) { size_t q = (size_t)y * W + x; float la = luma(A, q), lb = luma(B, q), lt = luma(T, q), lg = luma(gen, q);
                if (std::fabs(la - lb) < 16 || std::fabs(lg - lt) < 32) continue;
                float cx = x + 0.5f, cy = y + 0.5f; int px = std::min(sw - 1, (int)(cx / kx)), py = std::min(sh - 1, (int)(cy / ky)); vec4 v = vec1.at(px, py);
                bool s1 = fits(cx, cy, v.x * kx, v.y * ky, lt) || fits(cx, cy, v.z * kx, v.w * ky, lt) || fits(cx, cy, 0, 0, lt), s2 = s1, s3 = false;
                for (int j = -2; j <= 2 && !s2; j++) for (int ii = -2; ii <= 2 && !s2; ii++) { vec4 u = vec1.at(std::clamp(px + 2 * ii, 0, sw - 1), std::clamp(py + 2 * j, 0, sh - 1)); s2 = fits(cx, cy, u.x * kx, u.y * ky, lt); }
                s3 = s2; for (int j = -12; j <= 12 && !s3; j++) for (int ii = -12; ii <= 12 && !s3; ii++) s3 = fits(cx, cy, 4.0f * ii, 4.0f * j, lt);
                dg[0]++; dg[1] += s1; dg[2] += s2; dg[3] += s3; }
        }
        if (!n) continue;
        if (!quiet) { printf("%6d %6.1f %%   %5.1f %5.1f %5.1f          %5.1f %5.1f %5.1f", c, 100 * n / ((double)W * H), s[0] / n, s[1] / n, s[2] / n, 100 * k[0] / n, 100 * k[1] / n, 100 * k[2] / n); if (hasd) printf("      %5.2f", dd / ((double)W * H)); printf("\n"); fflush(stdout); }
        tn += n; nf++; tdev += dd / ((double)W * H); for (int j = 0; j < 3; j++) { ts[j] += s[j]; tk[j] += k[j]; }
        if (out == c) { save_ppm(dir + "/emu-" + std::to_string(c) + ".ppm", gen);
            Tex v; v.make(sw, sh, true); for (size_t q = 0; q < (size_t)sw * sh; q++) { v.d[4 * q] = clamp(0.5 + vec1.d[4 * q] / 24.0, 0, 1); v.d[4 * q + 1] = clamp(0.5 + vec1.d[4 * q + 1] / 24.0, 0, 1); v.d[4 * q + 2] = clamp(0.5 + vec1.d[4 * q + 2] / 24.0, 0, 1); }
            save_ppm(dir + "/emu-" + std::to_string(c) + "-vec.ppm", v);
            Tex e; e.make(W, H, true); for (size_t q = 0; q < (size_t)W * H; q++) { float d = std::fabs(luma(gen, q) - luma(T, q)); e.d[4 * q] = d >= 32 ? 1 : 0; e.d[4 * q + 1] = luma(T, q) / 255 * 0.6f; e.d[4 * q + 2] = e.d[4 * q + 1]; }
            save_ppm(dir + "/emu-" + std::to_string(c) + "-err.ppm", e); }
    }
    if (!tn) { fprintf(stderr, "no pair with all its files in %s\n", dir.c_str()); return 1; }
    printf("   all            %5.1f %5.1f %5.1f          %5.2f %5.1f %5.1f", ts[0] / tn, ts[1] / tn, ts[2] / tn, 100 * tk[0] / tn, 100 * tk[1] / tn, 100 * tk[2] / tn); if (dev) printf("      %5.2f", tdev / nf); printf("\n");
    if (sharp[1] > 0) printf("detail: the generated frames have %.0f %% of the texture of the game's own (moving pixels; a blur or a mist takes it down)\n", 100 * sharp[0] / sharp[1]);
    { long tot = 0; for (auto &x : g_stat) tot += x; if (tot) { printf("stat:"); for (int i = 0; i < 64; i++) if (g_stat[i]) printf(" [%d] %.1f%%", i, 100.0 * g_stat[i] / tot); printf("\n"); } }
    if (diag && dg[0]) printf("broken pixels sampled: %.0f; right with a vector the pixel had (first, other, still): %.0f %%; with a vector of the points around: %.0f %%; with any vector within 48 pixels: %.0f %%\n", dg[0], 100 * dg[1] / dg[0], 100 * dg[2] / dg[0], 100 * dg[3] / dg[0]);
    return 0;
}
