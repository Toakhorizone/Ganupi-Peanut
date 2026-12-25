"""vka_spv_gmem_root (dm/gfx/vk_android/vka_gmem_root.c): raw global memory loads at one loaded pointer plus an offset, with the pool looked up once a pointer.

The helpers are shaped as the translator's (test_vk_gmem_helpers.py: the last entry, the 2 MiB chunk's hint, the 13-step search, the inPool check), one of one word and one
of four (words 1 to 3 in a Private array), after promote_locals and loop_pool_search, with and without cache_raw_loads. main reads two pointers from io and loads at the
first plus constants, plus an index times a stride and plus a shift, with the translator's carries, and a single word at the second.

A third and a fourth module are the first two as a task or a mesh shader comes from the translator: the code in a function main calls, and the first pointer's low word in a
Function variable stored once and loaded again at every use (in_a_function).

The module is run by the small interpreter of test_vk_gmem_cache.py before and after, over a table of 300 pools: pointers at a pool's start and middle, near its end, found
by the hint and by the search, and in no pool (all zeros). Every word written is the same. An address past the pool's end reads the pool's last words. Built with the
host's C compiler; without one, VKA_GMEM_ROOT_CMD names a program taking the same arguments (in, out, binding, least loads)."""
import os
from pathlib import Path
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[0] / 'tools'))
sys.path.insert(0, str(HERE))
import vk_android_spv as spv  # noqa: E402
import test_vk_gmem_cache as cache  # noqa: E402
from test_vk_gmem_helpers import ADDR, FIND_NEW, pool_table, word_at as pool_word  # noqa: E402

C = HERE.parents[0] / 'vk_android/vka_gmem_root.c'
MAIN = r'''
#include "vka_gmem_root.h"
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) {
    if (c < 5) return 9;
    FILE *f = fopen(v[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint32_t *w = malloc((size_t)n); if (fread(w, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    size_t on = 0; int calls = 0, roots = 0; char err[160]; uint32_t *o = vka_spv_gmem_root(w, (size_t)n / 4, 0, (uint32_t)atoi(v[3]), atoi(v[4]), &on, &calls, &roots, err, sizeof err);
    printf("%d %d %s\n", calls, roots, err); free(w);
    if (!o) return err[0] ? 3 : 4;
    f = fopen(v[2], "wb"); fwrite(o, 4, on, f); fclose(f); free(o); return 0;
}
'''
SHADER = '''#version 450
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_shader_explicit_arithmetic_types_int64 : require
layout(local_size_x = 1) in;
layout(set = 0, binding = 0, std430) readonly buffer Map { uint w[]; } map;
layout(set = 0, binding = 1, std430) buffer Log { uint w[]; } glog;
layout(set = 0, binding = 2, std430) buffer Io { uint w[]; } io;
layout(buffer_reference, std430, buffer_reference_align = 4) buffer Word { uint v; };
layout(buffer_reference, std430, buffer_reference_align = 4) buffer Quad { uvec4 v; };
uint g_last = 0u;
uint g_wide[3];

uint gload(const uint lo, const uint hi)
{
@LOAD@
@ADDR@
        return Word(packUint2x32(uvec2(hl, hh))).v;
}

uint gload4(const uint lo, const uint hi)
{
@LOAD4@
@ADDR@
        uvec4 q = Quad(packUint2x32(uvec2(hl, hh))).v;
        g_wide[0] = q.y; g_wide[1] = q.z; g_wide[2] = q.w;
        return q.x;
}

void main()
{
    uint lo = io.w[0], hi = io.w[1], k = io.w[4];   // (one store a variable, as the translator writes them)
    io.w[8] = max(gload(lo, hi), 0u);   // (max: GLSL.std.450 in the module)
    uint a = lo + 4u, ah = hi + (a < lo ? 1u : 0u); io.w[9] = gload(a, ah);
    uint b = lo + k * 24u, bh = hi + (b < lo ? 1u : 0u); io.w[10] = gload(b, bh);
    uint c = b + 8u, ch = bh + (c < b ? 1u : 0u); io.w[11] = gload(c, ch);
    uint d = lo + 16u, dh = hi + (d < lo ? 1u : 0u); io.w[12] = gload4(d, dh); io.w[13] = g_wide[0]; io.w[14] = g_wide[1]; io.w[15] = g_wide[2];
    uint e = lo + (k << 4u), eh = hi + (e < lo ? 1u : 0u); io.w[16] = gload4(e, eh); io.w[17] = g_wide[0]; io.w[18] = g_wide[1]; io.w[19] = g_wide[2];
    io.w[20] = gload(io.w[2], io.w[3]);
}
'''.replace('@LOAD@', FIND_NEW.replace('@RET@', ' 0u')).replace('@LOAD4@', FIND_NEW.replace('return@RET@;', '{ g_wide[0] = 0u; g_wide[1] = 0u; g_wide[2] = 0u; return 0u; }')).replace('@ADDR@', ADDR)
M = 0xffffffff
OUT = range(8, 21)
SINK = pool_table(0)[2]


def word_at(a): return 0 if SINK <= a < SINK + 16 else pool_word(a)   # the table's sink reads zeros


def compile_glsl(src, out):
    g = shutil.which('glslangValidator')
    cmd = [g, '-V', '--target-env', 'vulkan1.2', str(src), '-o', str(out)] if g else [shutil.which('glslc'), '-O0', '--target-env=vulkan1.2', str(src), '-o', str(out)]
    for c in (cmd, ['spirv-opt', '--convert-local-access-chains', '--eliminate-local-single-store', str(out), '-o', str(out)]):   # (a vector's words taken from the value, as the translator writes them)
        r = subprocess.run(c, capture_output=True, text=True); assert r.returncode == 0, r.stdout + r.stderr


def in_a_function(data):
    """main's code moved into a function main calls, and the first pointer's low word (io.w[0]) through a Function variable. The variable's id is 41, which is also UMax's number in
    the code: Ocarina of Time's 75 was both a variable and FindUMsb"""
    var = 41; m = spv.Module(data); away = m.new_id()
    for x in m.ins:   # what had that id gets another one
        op = x[0] & 0xffff; number = {12: (4,), spv.OP_CONSTANT: range(3, len(x)), 5: range(2, len(x)), 6: range(2, len(x)), 71: range(2, len(x)), 72: range(2, len(x))}.get(op, ())
        if op not in (3, 8, 10, 11, 14, 17): x[1:] = [away if v == var and k not in number else v for k, v in enumerate(x[1:], 1)]
    m.index(); ent = m.entry_function(); a, e = m.function_range(ent); fn = m.ins[a:e + 1]; body, label, ptr = m.new_id(), m.new_id(), m.new_id()
    io = next(v['id'] for v in m.resources() if v['binding'] == 2); zero = {i for i, (_, v) in m.consts.items() if v == [0]}
    chains = {x[2] for x in fn if x[0] & 0xffff == spv.OP_ACCESS_CHAIN and x[3] == io and x[5] in zero}
    k = next(i for i, x in enumerate(fn) if x[0] & 0xffff == spv.OP_LOAD and x[3] in chains); _, ty, word, _ = fn[k]
    out = [[fn[0][0], fn[0][1], body, *fn[0][3:]], fn[1], [4 << 16 | spv.OP_VARIABLE, ptr, var, 7], *fn[2:k + 1], [3 << 16 | spv.OP_STORE, var, word]]
    for x in fn[k + 1:]:
        x = list(x)
        for j in range(1, len(x)):
            if x[j] == word: x[j] = m.new_id(); out.append([4 << 16 | spv.OP_LOAD, ty, x[j], var])
        out.append(x)
    m.ins[a:e + 1] = [*out, fn[0], [2 << 16 | spv.OP_LABEL, label], [4 << 16 | spv.OP_FUNCTION_CALL, fn[0][1], m.new_id(), body], [1 << 16 | spv.OP_RETURN], fn[-1]]
    m.ins.insert(next(i for i, x in enumerate(m.ins) if x[0] & 0xffff == spv.OP_FUNCTION), [4 << 16 | 32, ptr, 7, ty])
    return m.data()


def run_main(m, table, io): return Runner(m, table, io).io


class Runner:
    """main run once: the operations these modules use (cache.run knows neither the wide loads nor the Private array)"""
    def __init__(self, m, table, io):
        self.m, self.table, self.io, self.mem, self.steps = m, table, dict(io), {}, 0
        res = {v['binding']: v['id'] for v in m.resources()}
        self.var = {res[b]: n for b, n in ((0, 'map'), (1, 'log'), (2, 'io')) if b in res}
        self.glob = {i: (v[0] if len(v) == 1 else v) for i, (_, v) in m.consts.items()}
        for x in m.ins:
            op = x[0] & 0xffff
            if op in (41, 42): self.glob[x[2]] = op == 41
            elif op in (1, spv.OP_CONSTANT_NULL): self.glob[x[2]] = (0,) * m.types[x[1]][3] if m.op(x[1]) == spv.OP_TYPE_VECTOR else 0   # (1: OpUndef)
            elif op == spv.OP_CONSTANT_COMPOSITE: self.glob[x[2]] = tuple(self.glob[c] for c in x[3:])
            elif op == spv.OP_VARIABLE and x[3] == spv.SC_PRIVATE: self.glob[x[2]] = ('v', x[2]); self.mem[('v', x[2])] = self.glob[x[4]] if len(x) > 4 else 0
            elif op == spv.OP_FUNCTION: break
        self.call(m.entry_function(), [])

    def call(self, f, args):
        m, a_e = self.m, self.m.function_range(f)
        body = m.ins[a_e[0]:a_e[1] + 1]; val = dict(self.glob); labels = {x[1]: k for k, x in enumerate(body) if x[0] & 0xffff == spv.OP_LABEL}
        for x, v in zip([x for x in body if x[0] & 0xffff == spv.OP_FUNCTION_PARAMETER], args): val[x[2]] = v
        k = min(labels.values()); blk = prev = None
        while True:
            self.steps += 1; assert self.steps < 2_000_000, 'too many steps'
            x = body[k]; op = x[0] & 0xffff; k += 1
            if op == spv.OP_LABEL:
                prev, blk = blk, x[1]; new = {}
                while body[k][0] & 0xffff == spv.OP_PHI: y = body[k]; new[y[2]] = next(val[v] for v, p in zip(y[3::2], y[4::2]) if p == prev); k += 1
                val.update(new)
            elif op in (spv.OP_SELECTION_MERGE, spv.OP_LOOP_MERGE, 8, 317): pass
            elif op == spv.OP_VARIABLE: val[x[2]] = ('v', (x[2], self.steps)); self.mem[val[x[2]]] = val.get(x[4]) if len(x) > 4 else 0
            elif op == spv.OP_BRANCH: k = labels[x[1]]
            elif op == spv.OP_BRANCH_CONDITIONAL: k = labels[x[2] if val[x[1]] else x[3]]
            elif op == spv.OP_RETURN_VALUE: return val[x[1]]
            elif op == spv.OP_RETURN: return None
            elif op == spv.OP_STORE:
                p = val[x[1]]
                if p[0] == 'io': self.io[p[1]] = val[x[2]]
                else: self.mem[p] = val[x[2]]
            elif op == spv.OP_LOAD:
                p = val[x[3]]; vec = m.op(x[1]) == spv.OP_TYPE_VECTOR
                if p[0] == 'phys': assert p[1] % 4 == 0; val[x[2]] = tuple(word_at(p[1] + 4 * i) for i in range(m.types[x[1]][3])) if vec else word_at(p[1])
                else: val[x[2]] = self.table[p[1]] if p[0] == 'map' else self.io.get(p[1], 0) if p[0] == 'io' else 0 if p[0] == 'log' else self.mem.get(p, 0)
            elif op == spv.OP_ACCESS_CHAIN:
                if x[3] in self.var: val[x[2]] = (self.var[x[3]], val[x[5]])
                else: b = val[x[3]]; val[x[2]] = b if b[0] == 'phys' else ('v', (b[1], val[x[4]]))
            elif op == spv.OP_FUNCTION_CALL: val[x[2]] = self.call(x[3], [val[i] for i in x[4:]])
            elif op in (spv.OP_BITCAST, spv.OP_COPY_OBJECT): v = val[x[3]]; val[x[2]] = v[0] | v[1] << 32 if isinstance(v, tuple) and v[0] != 'v' and m.op(x[1]) == spv.OP_TYPE_INT else v
            elif op == spv.OP_CONVERT_U_TO_PTR: val[x[2]] = ('phys', val[x[3]])
            elif op == spv.OP_COMPOSITE_CONSTRUCT: val[x[2]] = tuple(val[i] for i in x[3:])
            elif op == spv.OP_COMPOSITE_EXTRACT:
                v = val[x[3]]
                for i in x[4:]: v = v[i]
                val[x[2]] = v
            elif op == 12: assert x[4] in (38, 41), x[4]; val[x[2]] = (min if x[4] == 38 else max)(val[x[5]], val[x[6]])   # UMin, UMax
            elif op == 78: v = list(val[x[3]]); v[val[x[5]]] = val[x[4]]; val[x[2]] = tuple(v)   # OpVectorInsertDynamic
            elif op == 154: val[x[2]] = any(val[x[3]])
            elif op == 155: val[x[2]] = all(val[x[3]])
            elif op == 168: val[x[2]] = not val[x[3]]
            elif op == spv.OP_SELECT: val[x[2]] = val[x[4]] if val[x[3]] else val[x[5]]
            else: val[x[2]] = cache.BIN[op](val[x[3]], val[x[4]])


@unittest.skipUnless((shutil.which('glslangValidator') or shutil.which('glslc')) and shutil.which('spirv-val') and shutil.which('spirv-opt') and (shutil.which('cc') or os.environ.get('VKA_GMEM_ROOT_CMD')), 'needs glslang, SPIRV-Tools and a C compiler')
class GmemRoot(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(); d = cls.d = Path(cls.tmp.name)
        if os.environ.get('VKA_GMEM_ROOT_CMD'): cls.cmd = shlex.split(os.environ['VKA_GMEM_ROOT_CMD'])
        else:
            (d / 'main.c').write_text(MAIN)
            subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-I', str(C.parent), str(d / 'main.c'), str(C), '-o', str(d / 'root')], check=True)
            cls.cmd = [str(d / 'root')]
        (d / 's.comp').write_text(SHADER); compile_glsl(d / 's.comp', d / 's.spv')
        cls.mods = {}
        for kind in ('translator', 'cached'):
            m = spv.Module((d / 's.spv').read_bytes()); spv.promote_locals(m); spv.loop_pool_search(m); table = next(v['id'] for v in m.resources() if v['binding'] == 0)
            if kind == 'cached': spv.cache_raw_loads(m, {table})
            before = m.data(); cls.mods[kind] = (before, *cls.rewrite(before))
            before = in_a_function(before); cls.mods[kind + ', in a function'] = (before, *cls.rewrite(before))

    @classmethod
    def tearDownClass(cls): cls.tmp.cleanup()

    @classmethod
    def rewrite(cls, data, least=4, binding=0):
        """(exit code, 'loads lookups reason', the module or None)"""
        i, o = cls.d / 'in.spv', cls.d / 'out.spv'; i.write_bytes(data); o.unlink(missing_ok=True)
        r = subprocess.run([*cls.cmd, str(i), str(o), str(binding), str(least)], capture_output=True, text=True)
        return r.returncode, r.stdout.strip(), o.read_bytes() if o.exists() else None

    def test_valid(self):
        for kind, (_, rc, said, out) in self.mods.items():
            with self.subTest(kind):
                self.assertEqual(rc, 0, said); (self.d / 'v.spv').write_bytes(out)
                r = subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', str(self.d / 'v.spv')], capture_output=True, text=True); self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_loads(self):
        """the loads at the first pointer replaced, one lookup for them; the single load at the second pointer keeps its helper"""
        for kind, (before, _, said, out) in self.mods.items():
            with self.subTest(kind):
                b, a = spv.Module(before), spv.Module(out); ent = a.entry_function()
                if 'function' in kind: x, y = a.function_range(ent); ent = next(i[3] for i in a.ins[x:y] if i[0] & 0xffff == spv.OP_FUNCTION_CALL)
                s, e = a.function_range(ent); s0, e0 = b.function_range(ent)
                n0 = sum(x[0] & 0xffff == spv.OP_FUNCTION_CALL for x in b.ins[s0:e0]); n1 = sum(x[0] & 0xffff == spv.OP_FUNCTION_CALL for x in a.ins[s:e])
                self.assertEqual(said, f'{n0 - 1} 1'); self.assertEqual(n1, 2, 'one lookup and the single load')

    def test_same_words(self):
        table, pools, _ = pool_table(300); n = zero = 0
        hinted = lambda a: table[((a >> 21) & 8191) * 8 + 6] >> 13 == (a >> 21) & 0x7ffff and table[((a >> 21) & 8191) * 8 + 6] & 8191
        ptrs = [0, 0x0f_ffff_f000]
        for p in (1, 2, 64, 65, 151, 200, 299, 300):
            s, e, _ = pools[p - 1]; ptrs += [s, (s + e) // 2 & ~15, e - 256]
        ptrs.append(next(a for a in range(pools[199][0], pools[199][1] - 256, 0x10000) if not hinted(a)))
        self.assertTrue(any(hinted(a) for a in ptrs) and not hinted(ptrs[-1]))
        for kind, (before, _, _, out) in self.mods.items():
            b, a = spv.Module(before), spv.Module(out)
            for p in ptrs:
                for k in (0, 1, 7):
                    q = pools[6][0] + 32; io = {0: p & M, 1: p >> 32, 2: q & M, 3: q >> 32, 4: k}
                    want, got = run_main(b, table, io), run_main(a, table, io)
                    self.assertEqual([want.get(i) for i in OUT], [got.get(i) for i in OUT], f'{kind}: pointer {p:#x}, index {k}'); n += 1; zero += not any(want[i] for i in range(8, 20))
        self.assertGreater(n, 300); self.assertGreater(zero, 0); self.assertLess(zero, n // 4)

    def test_past_the_end(self):
        """an offset that leaves the pool reads its last word, never memory outside it"""
        table, pools, _ = pool_table(300); s, e, d = pools[64]; _, _, _, out = self.mods['translator']; m = spv.Module(out)
        io = {0: e - 16 & M, 1: e - 16 >> 32, 4: 1000}; got = run_main(m, table, io)
        self.assertEqual(got[10], word_at((e - 4 + d) & (1 << 64) - 1)); self.assertEqual([got[i] for i in range(16, 20)], [word_at((e - 16 + 4 * i + d) & (1 << 64) - 1) for i in range(4)])

    def test_left_alone(self):
        """fewer loads than asked for, another binding, a module cut short"""
        before = self.mods['translator'][0]
        self.assertEqual(self.rewrite(before, least=50)[0::2], (4, None)); self.assertEqual(self.rewrite(before, binding=2)[0::2], (4, None))
        rc, said, out = self.rewrite(before[:len(before) // 2 // 4 * 4 - 4]); self.assertIn(rc, (3, 4)); self.assertIsNone(out)


if __name__ == '__main__': unittest.main()
