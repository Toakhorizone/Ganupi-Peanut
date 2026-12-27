"""vka_spv_mesh_lean (dm/gfx/vk_android/vka_mesh_lean.c): a mesh shader's outputs written without the copy in workgroup memory, and a blade's light read from one probe of eight.

The modules are written here in the translator's form (SpirvMeshEntry.cs: mesh_vertex_copy with its defaults, mesh_plane_store, the copy-out between two barriers), four threads
of three vertices each. A small interpreter runs the whole workgroup, thread by thread up to each barrier, before and after. Without the probes every output is the same, bit for
bit. With them, a blade has one probe's rows times the sum of the weights: the same as before where one probe has all the weight, and the same in the mean over many blades."""
import math
from pathlib import Path
import random
import shutil
import struct
import subprocess
import tempfile
import unittest

C = Path(__file__).resolve().parents[1] / 'vk_android/vka_mesh_lean.c'
MAIN = r'''
#include "vka_mesh_lean.h"
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) {
    if (c < 4) return 9;
    FILE *f = fopen(v[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint32_t *w = malloc((size_t)n); if (fread(w, 1, (size_t)n, f) != (size_t)n) return 2; fclose(f);
    size_t on = 0; int did = 0; char err[160]; uint32_t *o = vka_spv_mesh_lean(w, (size_t)n / 4, atoi(v[3]), &on, &did, err, sizeof err); free(w);
    printf("%d%s", did, err); if (!o) return 0;
    f = fopen(v[2], "wb"); fwrite(o, 4, on, f); fclose(f); free(o); return 0;
}
'''
THREADS, VERTS, NAMES, WEIGHTS, ROOT, STRIDE = 4, 12, 0x100, 0x200, 0x1000, 8


class Text:
    def __init__(self): self.n, self.consts, self.body = 0, {}, []
    def id(self): self.n += 1; return f'%x{self.n}'
    def c(self, t, v): return self.consts.setdefault((t, v), f'%{t}_{len(self.consts)}')
    def op(self, name, t, *a): i = self.id(); self.body.append(f'{i} = Op{name} %{t} ' + ' '.join(map(str, a))); return i
    def do(self, s): self.body.append(s)


def module(planes=5, probes=False, twice=False, other_block=False):
    """planes words a vertex: position x y z w, then an output of one word each. twice: a word stored two times; other_block: the last stores behind a branch"""
    t = Text(); u, i, f = (lambda v: t.c('uint', v)), (lambda v: t.c('int', v)), (lambda v: t.c('float', v)); chunk = planes * 32
    lid = t.op('Load', 'uint', '%lid'); index = t.op('Load', 'uint', '%group'); li = t.op('Bitcast', 'int', lid)
    slot = t.op('ISub', 'int', i(THREADS - 1), li); first = t.op('IMul', 'int', slot, i(3))   # (another order than the threads')
    seed = t.op('ConvertUToF', 'float', t.op('IAdd', 'uint', t.op('IMul', 'uint', index, u(THREADS)), lid)); sums = []
    if probes:
        wide = lambda k: t.op('Load', 'uint', t.op('AccessChain', 'pp_uint', '%wide', i(k)))
        load = lambda a: t.op('FunctionCall', 'int', '%load', a, i(0))
        blade = t.op('IMul', 'int', t.op('Bitcast', 'int', t.op('IAdd', 'uint', t.op('IMul', 'uint', index, u(THREADS)), lid)), i(32))
        w = []
        for k in (0, 4): x = load(t.op('IAdd', 'int', blade, i(WEIGHTS + 4 * k))); w += [x, *(wide(j) for j in range(3))]
        w = [t.op('Bitcast', 'float', x) for x in w]
        name = load(i(NAMES)); names = [t.op('Bitcast', 'uint', name), *(wide(j) for j in range(3))]; fin = {}
        base = []
        for k in range(8):
            x = t.op('BitwiseOr', 'uint', t.op('BitwiseAnd', 'uint', t.op('BitFieldUExtract', 'uint', names[k // 2], u(16 * (k & 1)), u(16)), u(0xffff)), u(0))
            base.append(t.op('IMul', 'int', t.op('IAdd', 'int', i(1), t.op('Bitcast', 'int', x)), i(STRIDE)))
        for r in range(1, 8):
            for k in range(8):
                x = load(t.op('IAdd', 'int', t.op('IMul', 'int', t.op('IAdd', 'int', base[k], i(r)), i(16)), i(ROOT)))
                for q, y in enumerate([x, *(wide(j) for j in range(3))]):
                    y = t.op('Bitcast', 'float', y); fin[r, q] = t.op('ExtInst', 'float', '%glsl', 'Fma', y, w[k], fin[r, q]) if k else t.op('FMul', 'float', y, w[k])
        sums = [fin[r, q] for r in range(1, 8) for q in range(4)]
    t.do(f'OpStore %vert {first}')   # (after the loads: the pass moves none across a store)
    def store(v, p, x):
        a = t.op('Load', 'int', v[0]); b = t.op('Load', 'int', v[0])
        if v[1]: a, b = t.op('IAdd', 'int', a, i(v[1])), t.op('IAdd', 'int', b, i(v[1]))
        a = t.op('IAdd', 'int', t.op('IMul', 'int', t.op('ShiftRightLogical', 'int', a, i(5)), i(chunk * 4)), t.op('BitwiseAnd', 'int', i(124), t.op('ShiftLeftLogical', 'int', b, i(2))))
        if p: a = t.op('IAdd', 'int', a, i(128 * p))
        t.op('FunctionCall', 'void', '%mesh_plane_store', t.op('Bitcast', 'uint', t.op('ShiftRightLogical', 'int', a, i(2))), t.op('Bitcast', 'uint', x))
    for v in range(3):
        for p in range(planes):
            if other_block and (v, p) == (2, 0): less = t.op('ULessThan', 'bool', index, u(99)); t.do('OpSelectionMerge %join None'); t.do(f'OpBranchConditional {less} %join %skip'); t.do('%skip = OpLabel'); t.do('OpBranch %join'); t.do('%join = OpLabel')
            x = t.op('FAdd', 'float', t.op('FMul', 'float', seed, f(1.0 + v)), f(0.25 + p))
            store(('%vert', v), p, sums[(v * planes + p) % 28] if probes else x)
    if twice: store(('%vert', 0), 0, seed)
    program, t.body = t.body, []
    # The entry point
    lid = t.op('Load', 'uint', '%lid'); t.do(f'OpSetMeshOutputsEXT {u(VERTS)} {u(THREADS)}'); idx = [lid] + [t.op('IAdd', 'uint', lid, u(THREADS * k)) for k in (1, 2)]
    def at(v, p): b = t.op('IMul', 'uint', v, u(planes)); return t.op('AccessChain', 'wp_uint', '%mesh_vertex_copy', t.op('IAdd', 'uint', b, u(p)) if p else b)
    for v in idx:
        for p in range(planes): t.do(f'OpStore {at(v, p)} {u(0x3f800000 if p == 3 else 0)}')
    t.do(f'OpControlBarrier {u(2)} {u(2)} {u(264)}'); t.op('FunctionCall', 'void', '%program'); t.do(f'OpControlBarrier {u(2)} {u(2)} {u(264)}')
    for v in idx:
        x = [t.op('Bitcast', 'float', t.op('Load', 'uint', at(v, p))) for p in range(planes)]
        z = t.op('ExtInst', 'float', '%glsl', 'Fma', x[2], f(0.5), t.op('FMul', 'float', x[3], f(0.5)))
        t.do(f'OpStore {t.op("AccessChain", "op_v4", "%position", v, u(0))} {t.op("CompositeConstruct", "v4float", x[0], x[1], z, x[3])}')
        for p in range(4, planes): t.do(f'OpStore {t.op("AccessChain", "op_float", f"%out{p}", v)} {x[p]}')
    main, t.body = t.body, []
    a = t.op('UDiv', 'uint', '%pa', u(chunk)); b = t.op('UMod', 'uint', '%pa', u(chunk))
    a = t.op('IAdd', 'uint', t.op('IMul', 'uint', t.op('IAdd', 'uint', t.op('IMul', 'uint', a, u(32)), t.op('BitwiseAnd', 'uint', b, u(31))), u(planes)), t.op('ShiftRightLogical', 'uint', b, u(5)))
    t.do(f'OpStore {t.op("AccessChain", "wp_uint", "%mesh_vertex_copy", a)} %pb'); store_fn, t.body = t.body, []
    a = t.op('ShiftRightLogical', 'uint', t.op('Bitcast', 'uint', '%la'), u(2)); x = [t.op('Load', 'uint', t.op('AccessChain', 'bp_uint', '%mem', u(0), t.op('IAdd', 'uint', a, u(k)))) for k in range(4)]
    for k in range(3): t.do(f'OpStore {t.op("AccessChain", "pp_uint", "%wide", i(k))} {x[k + 1]}')
    t.do(f'OpReturnValue {t.op("Bitcast", "int", x[0])}'); load_fn, t.body = t.body, []
    three, one, size = u(3), u(1), u(VERTS * planes); verts = u(VERTS); outs = [f'%out{p}' for p in range(4, planes)]; nl = '\n'
    return f'''OpCapability Shader
OpCapability MeshShadingEXT
OpExtension "SPV_EXT_mesh_shader"
%glsl = OpExtInstImport "GLSL.std.450"
OpMemoryModel Logical GLSL450
OpEntryPoint MeshEXT %main "main" %lid %group %position %mem %wide %mesh_vertex_copy {' '.join(outs)}
OpExecutionMode %main LocalSize {THREADS} 1 1
OpExecutionMode %main OutputVertices {VERTS}
OpExecutionMode %main OutputPrimitivesEXT {THREADS}
OpExecutionMode %main OutputTrianglesEXT
OpName %mesh_vertex_copy "mesh_vertex_copy"
OpName %mesh_plane_store "mesh_plane_store"
OpDecorate %lid BuiltIn LocalInvocationIndex
OpDecorate %group BuiltIn DrawIndex
OpDecorate %block Block
OpMemberDecorate %block 0 Offset 0
OpDecorate %words ArrayStride 4
OpDecorate %mem DescriptorSet 0
OpDecorate %mem Binding 0
OpDecorate %pv Block
OpMemberDecorate %pv 0 BuiltIn Position
{nl.join(f'OpDecorate %out{p} Location {p}' for p in range(4, planes))}
%void = OpTypeVoid
%bool = OpTypeBool
%uint = OpTypeInt 32 0
%int = OpTypeInt 32 1
%float = OpTypeFloat 32
%v4uint = OpTypeVector %uint 4
%v4float = OpTypeVector %float 4
{nl.join(f'{n} = OpConstant %{ty} {v}' for (ty, v), n in t.consts.items())}
%fv = OpTypeFunction %void
%fs = OpTypeFunction %void %uint %uint
%fl = OpTypeFunction %int %int %int
%words = OpTypeRuntimeArray %uint
%block = OpTypeStruct %words
%bp = OpTypePointer StorageBuffer %block
%bp_uint = OpTypePointer StorageBuffer %uint
%w3 = OpTypeArray %uint {three}
%pp = OpTypePointer Private %w3
%pp_uint = OpTypePointer Private %uint
%wa = OpTypeArray %uint {size}
%wp = OpTypePointer Workgroup %wa
%wp_uint = OpTypePointer Workgroup %uint
%ip = OpTypePointer Input %uint
%pv = OpTypeStruct %v4float
%pva = OpTypeArray %pv {verts}
%opv = OpTypePointer Output %pva
%op_v4 = OpTypePointer Output %v4float
%fa = OpTypeArray %float {verts}
%op_fa = OpTypePointer Output %fa
%op_float = OpTypePointer Output %float
%fp = OpTypePointer Function %int
%lid = OpVariable %ip Input
%group = OpVariable %ip Input
%mem = OpVariable %bp StorageBuffer
%wide = OpVariable %pp Private
%mesh_vertex_copy = OpVariable %wp Workgroup
%position = OpVariable %opv Output
{nl.join(f'{o} = OpVariable %op_fa Output' for o in outs)}
%load = OpFunction %int None %fl
%la = OpFunctionParameter %int
%lb = OpFunctionParameter %int
%ll = OpLabel
{nl.join(load_fn)}
OpFunctionEnd
%mesh_plane_store = OpFunction %void None %fs
%pa = OpFunctionParameter %uint
%pb = OpFunctionParameter %uint
%pl = OpLabel
{nl.join(store_fn)}
OpReturn
OpFunctionEnd
%program = OpFunction %void None %fv
%gl = OpLabel
%vert = OpVariable %fp Function
{nl.join(program)}
OpReturn
OpFunctionEnd
%main = OpFunction %void None %fv
%ml = OpLabel
{nl.join(main)}
OpReturn
OpFunctionEnd
'''


def f32(x): return struct.unpack('<f', struct.pack('<f', x))[0]
def bits(x): return struct.unpack('<I', struct.pack('<f', x))[0] if isinstance(x, float) else x & 0xffffffff
def real(x): return x if isinstance(x, float) else struct.unpack('<f', struct.pack('<I', x & 0xffffffff))[0]


class Group:
    """One workgroup of a module's text (spirv-dis --raw-id). Integers are kept as 32 bits, floats as floats"""
    def __init__(self, text, group, mem):
        self.ins = [l.split() for l in text.splitlines() if l.strip() and not l.startswith(';')]; self.mem, self.group = mem, group
        self.defs = {x[0]: x[2:] for x in self.ins if len(x) > 2 and x[1] == '='}; self.fns, cur = {}, None; self.out, self.shared, self.glob = {}, {}, {}
        for x in self.ins:
            if len(x) > 2 and x[2] == 'OpFunction': cur = self.fns[x[0]] = []
            elif cur is not None: cur.append(x)
        for k, d in self.defs.items():
            if d[0] == 'OpConstant': self.glob[k] = float(d[2]) if self.defs[d[1]][0] == 'OpTypeFloat' else int(d[2]) & 0xffffffff
            elif d[0] == 'OpVariable' and d[2] != 'Function': self.glob[k] = (k,)
        self.role = {k: next((x[3] for x in self.ins if x[0] == 'OpDecorate' and x[1] == k and x[2] == 'BuiltIn'), None) for k in self.glob}
        entry = next(x for x in self.ins if x[0] == 'OpEntryPoint')[2]; live = [self.call(entry, [], n, {}) for n in range(THREADS)]
        while live:
            at = [next(g, 'end') for g in live]; assert len(set(at)) == 1, 'a barrier not every thread reaches'
            if at[0] == 'end': break

    def call(self, fn, args, n, priv):
        val, body, k = dict(self.glob), self.fns[fn], 0; local = {}; labels = {x[0]: j for j, x in enumerate(body) if len(x) > 2 and x[2] == 'OpLabel'}
        for x, a in zip([x for x in body if len(x) > 2 and x[2] == 'OpFunctionParameter'], args): val[x[0]] = a
        while True:
            x = body[k]; k += 1
            if x[0] == 'OpStore':
                p, v = val[x[1]], val[x[2]]; sc = self.space(p, local)
                (self.out if sc == 'Output' else self.shared if sc == 'Workgroup' else priv if sc == 'Private' else local)[p] = v
            elif x[0] == 'OpControlBarrier': yield 'barrier'
            elif x[0] == 'OpReturn': return None
            elif x[0] == 'OpReturnValue': return val[x[1]]
            elif x[0] == 'OpBranch': k = labels[x[1]]
            elif x[0] == 'OpBranchConditional': k = labels[x[2] if val[x[1]] else x[3]]
            elif x[1] == '=':
                r, op, a = x[0], x[2], x[4:]
                if op in ('OpLabel', 'OpFunctionParameter'): continue
                if op == 'OpVariable': val[r] = (r,); continue
                if op == 'OpLoad':
                    p = val[a[0]]; sc = self.space(p, local); role = self.role.get(p[0])
                    val[r] = (n if role == 'LocalInvocationIndex' else self.group) if role in ('LocalInvocationIndex', 'DrawIndex') else self.mem.get(p[-1], 0) if sc == 'StorageBuffer' else (self.shared if sc == 'Workgroup' else priv if sc == 'Private' else local)[p]
                elif op == 'OpAccessChain': val[r] = val[a[0]] + tuple(val[i] for i in a[1:])
                elif op == 'OpFunctionCall': val[r] = yield from self.call(a[0], [val[i] for i in a[1:]], n, priv)
                elif op == 'OpBitcast': val[r] = real(val[a[0]]) if self.defs[x[3]][0] == 'OpTypeFloat' else bits(val[a[0]])
                elif op == 'OpCompositeConstruct': val[r] = tuple(val[i] for i in a)
                elif op == 'OpExtInst':
                    v = [val[i] for i in a[2:]]; val[r] = f32(f32(v[0] * v[1]) + v[2]) if a[1] == 'Fma' else min(v) if a[1] == 'UMin' else f32(v[0] - math.floor(v[0])) if a[1] == 'Fract' else self.fail(a[1])
                else:
                    v = [val[i] for i in a]
                    val[r] = {'OpFMul': lambda: f32(v[0] * v[1]), 'OpFAdd': lambda: f32(v[0] + v[1]), 'OpIAdd': lambda: v[0] + v[1] & 0xffffffff, 'OpISub': lambda: v[0] - v[1] & 0xffffffff, 'OpIMul': lambda: v[0] * v[1] & 0xffffffff,
                              'OpUDiv': lambda: v[0] // v[1], 'OpUMod': lambda: v[0] % v[1], 'OpShiftRightLogical': lambda: v[0] >> v[1], 'OpShiftLeftLogical': lambda: v[0] << v[1] & 0xffffffff, 'OpBitwiseAnd': lambda: v[0] & v[1],
                              'OpBitwiseOr': lambda: v[0] | v[1], 'OpBitFieldUExtract': lambda: v[0] >> v[1] & (1 << v[2]) - 1, 'OpConvertUToF': lambda: f32(float(v[0])), 'OpULessThan': lambda: v[0] < v[1], 'OpFOrdGreaterThanEqual': lambda: v[0] >= v[1],
                              'OpSelect': lambda: v[1] if v[0] else v[2], 'OpVectorExtractDynamic': lambda: v[0][v[1]]}[op]()

    def space(self, p, local): d = self.defs[p[0]]; return d[2]
    def fail(self, what): raise AssertionError(what)
    def outputs(self): return {(next((x[3] for x in self.ins if x[0] == 'OpDecorate' and x[1] == p[0] and x[2] == 'Location'), 'position'), *p[1:]): v for p, v in self.out.items()}


def memory(weights, value):
    """the words the probe modules read: weights[blade][probe], each probe's rows value(probe, row, word), the probes' numbers"""
    m = {NAMES // 4 + k // 2: 0 for k in range(8)}; number = [3, 9, 4, 17, 0, 12, 6, 21]
    for k, n in enumerate(number):
        m[NAMES // 4 + k // 2] |= n << 16 * (k & 1)
        for r in range(8):
            for q in range(4): m[(((n + 1) * STRIDE + r) * 16 + ROOT) // 4 + q] = bits(f32(value(k, r, q)))
    for b, w in enumerate(weights):
        for k in range(8): m[(WEIGHTS + 32 * b) // 4 + k] = bits(f32(w[k]))
    return m


@unittest.skipUnless(all(map(shutil.which, ('spirv-as', 'spirv-dis', 'spirv-val', 'cc'))), 'needs SPIRV-Tools and a C compiler')
class MeshLean(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(); cls.d = Path(cls.tmp.name); (cls.d / 'main.c').write_text(MAIN)
        subprocess.run(['cc', '-std=gnu11', '-g', '-fsanitize=address,undefined', '-Wall', '-Wextra', '-Werror', '-I', str(C.parent), str(cls.d / 'main.c'), str(C), '-o', str(cls.d / 'lean')], check=True)

    @classmethod
    def tearDownClass(cls): cls.tmp.cleanup()

    def sh(self, *a):
        r = subprocess.run([str(x) for x in a], capture_output=True, text=True); self.assertEqual(r.returncode, 0, r.stdout + r.stderr); return r.stdout

    def both(self, text, forms):
        """(what it did, the module's text before, after or None), each valid"""
        i, o = self.d / 'in.spv', self.d / 'out.spv'; o.unlink(missing_ok=True); (self.d / 'a.txt').write_text(text); v = ('--target-env', 'vulkan1.3')
        self.sh('spirv-as', '--target-env', 'spv1.6', self.d / 'a.txt', '-o', i); self.sh('spirv-val', *v, i); did = self.sh(self.d / 'lean', i, o, forms)
        if o.exists(): self.sh('spirv-val', *v, o)
        return did, self.sh('spirv-dis', '--raw-id', '--no-color', i), self.sh('spirv-dis', '--raw-id', '--no-color', o) if o.exists() else None

    def same(self, a, b, mem, group):
        x, y = Group(a, group, mem).outputs(), Group(b, group, mem).outputs(); self.assertEqual(len(x), len(x | y)); self.assertEqual(x, y); return x

    def test_direct(self):
        did, a, b = self.both(module(), 3); self.assertEqual(did, '1')
        for group in range(4): out = self.same(a, b, {}, group); self.assertEqual(len(out), 2 * VERTS); self.assertGreater(len(set(map(str, out.values()))), VERTS)
        self.assertNotIn('OpTypePointer Workgroup %x', b); self.assertNotIn('mesh_vertex_copy', b); self.assertNotIn('mesh_plane_store', b); self.assertEqual(b.count('OpControlBarrier'), 2)

    def test_one_probe(self):
        rnd = random.Random(5); value = lambda k, r, q: 1.0 + k * 0.5 + r * 0.125 + q
        did, a, b = self.both(module(14, probes=True), 3); self.assertEqual(did, '3'); self.assertLess(b.count('OpFunctionCall'), a.count('OpFunctionCall') - 90)
        for group in range(2):   # one probe with all the weight: nothing changes
            self.same(a, b, memory([[0.75 if k == (n + 3 * group) % 8 else 0.0 for k in range(8)] for n in range(8)], value), group)
        total = lambda t, mem, group: sum(v[0] for (where, *_), v in Group(t, group, mem).outputs().items() if where == 'position')
        blades = [[rnd.random() ** 2 for _ in range(8)] for _ in range(4 * 60)]; blades = [[x / sum(w) for x in w] for w in blades]; mem = memory(blades, value)
        x = sum(total(a, mem, g) for g in range(60)); y = sum(total(b, mem, g) for g in range(60)); self.assertNotEqual(x, y); self.assertLess(abs(x - y) / x, 0.03)

    def test_forms(self):
        many = module(14); probes = module(14, probes=True)
        self.assertEqual(self.both(many, 3)[0], '0', 'many words a vertex and no probes: slower, so not made'); self.assertEqual(self.both(probes, 1)[0], '0'); self.assertEqual(self.both(module(), 2)[0], '0')
        did, a, b = self.both(probes, 2); self.assertEqual(did, '2'); self.assertIn('mesh_vertex_copy', b)

    def test_left_alone(self):
        """a word stored twice (the last one counts), stores in two blocks, a module cut short"""
        self.assertEqual(self.both(module(twice=True), 3)[0], '0'); self.assertEqual(self.both(module(other_block=True), 3)[0], '0')
        i, o = self.d / 'in.spv', self.d / 'out.spv'; self.both(module(), 3); data = i.read_bytes(); o.unlink()
        for n in range(4, len(data), 404): i.write_bytes(data[:n // 4 * 4]); self.sh(self.d / 'lean', i, o, 3)


if __name__ == '__main__': unittest.main()
