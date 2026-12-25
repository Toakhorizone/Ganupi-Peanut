"""The dynamic resolution steps by the frame rate measured at the size in use, and comes back up by itself (dm/host/drs_pace.h)."""  # GANUPI
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]

HARNESS = r'''
#include <stdio.h>
#include "drs_pace.h"
enum { NR = 6 };
static const float R[NR] = {1.0f, 1.375f, 1.5f, 1.667f, 1.833f, 2.0f};
static float snap(float r) { float o = R[0]; for (int i = 0; i < NR; i++) if (R[i] <= r + 1e-4f) o = R[i]; return o; }   // the game takes the next larger size
static int at(float r) { for (int i = 0; i < NR; i++) if (R[i] > r - 1e-3f) return i; return NR - 1; }
typedef struct { drs_pace_t p; float cur; double t; int down, up; double full; } sim;   // full: seconds at the full size
// n frames: fps[i] is what size i gives; want: the controller asks for the next smaller (+1) or larger (-1) size, or for the one in use (0)
static void run(sim *s, const float *fps, int want, int cap, int n) {
    if (s->cur == 0) { s->cur = 1.0f; s->t = 100; }
    for (int f = 0; f < n; f++) {
        int i = at(s->cur), w = i + want; w = w < 0 ? 0 : w >= NR ? NR - 1 : w;
        float r = snap(drs_step(&s->p, s->cur, R[w], 1.0f, 2.0f, cap, s->t));
        if (r > s->cur + 1e-3f) s->down++; else if (r < s->cur - 1e-3f) s->up++;
        s->cur = r; double dt = 1.0 / fps[at(r)]; s->t += dt; if (r < 1.001f) s->full += dt;
    }
}
#define CHECK(c) do { if (!(c)) { printf("line %d: %s\n", __LINE__, #c); return 1; } } while (0)
int main(void) {
    static const sim zero;
    const float full[] = {60, 60, 60, 60, 60, 60}, near[] = {57.5f, 60, 60, 60, 60, 60}, mine[] = {48, 53, 55, 56, 60, 60}, heavy[] = {20, 21, 22, 23, 24, 25};
    // a size that holds the cap, or is a hair under it, stays whatever the game's budget says
    { sim s = zero; run(&s, full, 1, 60, 3600); CHECK(s.down == 0 && s.cur == 1.0f); }
    { sim s = zero; run(&s, near, 1, 60, 3600); CHECK(s.down == 0); }
    // the mine at 1080p: down to the first size that holds 60, one step at a time, within 6 s
    { sim s = zero; run(&s, mine, 1, 60, 330); CHECK(s.cur == R[4] && s.down == 4 && s.up == 0 && s.t - 100 < 6.5); }
    // and there it stays, but for a try now and then, further and further apart (the game asks for nothing)
    { sim s = zero; run(&s, mine, 1, 60, 330); int d = s.down;
      for (int k = 0; k < 300; k++) { run(&s, mine, 0, 60, 30); if (s.cur < R[4] - 1e-3f) run(&s, mine, 1, 60, 80); }
      CHECK(s.cur == R[4]); CHECK(s.up >= 3 && s.up <= 7 && s.down == d + s.up); }
    // one hitch of 150 ms as a level opens costs nothing
    { sim s = zero; run(&s, full, 1, 60, 100); s.t += 0.15; run(&s, full, 1, 60, 600); CHECK(s.down == 0); }
    // a second at 40 fps does cost a size, and it comes back by itself after some 4 s though the game asks for nothing
    { sim s = zero; const float slow[] = {40, 60, 60, 60, 60, 60}; run(&s, full, 0, 60, 100); run(&s, slow, 1, 60, 60); CHECK(s.down == 1 && s.cur == R[1]);
      run(&s, full, 0, 60, 200); CHECK(s.up == 0); run(&s, full, 0, 60, 90); CHECK(s.up == 1 && s.cur == 1.0f); run(&s, full, 1, 60, 3600); CHECK(s.down == 1 && s.cur == 1.0f); }
    // a larger size the game asks for: not within the wait, then at once
    { sim s = zero; run(&s, mine, 1, 60, 330); double t = s.t; run(&s, full, -1, 60, 400); CHECK(s.cur == 1.0f && s.up <= 4 && s.t - t < 7); }
    // a cap of 30: 29 fps is fine, 27 is not
    { sim s = zero; const float c30[] = {27, 29, 30, 30, 30, 30}; run(&s, c30, 1, 30, 600); CHECK(s.cur == R[1] && s.down == 1); }
    // too heavy at every size: the smallest, and no smaller
    { sim s = zero; run(&s, heavy, 1, 60, 600); CHECK(s.cur == 2.0f && s.down == NR - 1); }
    // a rate outside the range goes into it at once (Off chosen while the game runs)
    { drs_pace_t p = {0}; CHECK(drs_step(&p, 2.0f, 2.0f, 1.0f, 1.0f, 60, 5) == 1.0f); }
    puts("ok"); return 0;
}
'''


class DrsPace(unittest.TestCase):
    @unittest.skipUnless(shutil.which('cc'), 'C compiler required')
    def test_steps(self):
        with tempfile.TemporaryDirectory() as td:
            src, exe = Path(td) / 'drs.c', Path(td) / 'drs'
            src.write_text(HARNESS, encoding='utf-8')
            built = subprocess.run(['cc', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-I', str(ROOT / 'dm/host'), '-o', str(exe), str(src)],
                                   capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            ran = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(ran.returncode, 0, ran.stdout + ran.stderr)

    def test_the_clamp_uses_it(self):
        probe = (ROOT / 'dm/host/probe.c').read_text(encoding='utf-8')
        self.assertIn('#include "drs_pace.h"', probe)
        self.assertIn('drs_step(&pace, cur, pick, lo, hi, drs_cap(), now)', probe)


if __name__ == '__main__':
    unittest.main()
