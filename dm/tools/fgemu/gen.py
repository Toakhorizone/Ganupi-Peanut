#!/usr/bin/env python3
"""GANUPI: dm/gfx/vk_android/qfg/qfg_<name>.comp -> sh_<name>.cpp for the Mac runner (glsl.h): the shader's own text with its declarations turned into C++"""
import re, sys
src, out = sys.argv[1], sys.argv[2]
for name in sys.argv[3:]:
    s = open(f'{src}/qfg_{name}.comp').read(); binds = []; co = 'barrier()' in s
    s = re.sub(r'^#version.*\n', '', s); s = re.sub(r'^layout\(local_size.*\n', '', s, flags=re.M)
    def bind(m): binds.append((int(m.group(1)), m.group(3), 'Sampler' if m.group(2).strip() == 'sampler2D' else 'Image')); return f"static {binds[-1][2]} {m.group(3)};"
    s = re.sub(r'^layout\(binding = (\d+)\) uniform ((?:writeonly )?\w+) (\w+);', bind, s, flags=re.M)
    s = re.sub(r'^layout\(push_constant\) uniform P (\{.*?\}) p;', r'struct P \1; static P p;', s, flags=re.M)
    s = re.sub(r'^shared ', 'static thread_local ', s, flags=re.M)
    s = re.sub(r'^(vec\d|float|int) (\w+);', r'static thread_local \1 \2;', s, flags=re.M)
    while (m := re.search(r'= vec\d\[\d+\]\(', s)):   # an array constructor -> a braced list
        i = m.end(); d = 1
        while d: d += {'(': 1, ')': -1}.get(s[i], 0); i += 1
        s = s[:m.start()] + '= {' + s[m.end():i - 1] + '}' + s[i:]
    s = re.sub(r'\.(xy|zw|rgb|xyz)\b', r'.\1()', s); s = re.sub(r'\bnew\b', 'new_', s)
    i = s.index('void main()'); body = s[i:]
    if co: body = body.replace('void main()', 'static Task main_()').replace('barrier();', 'co_await Bar{};').replace('return;', 'co_return;')
    else: body = body.replace('void main()', 'static void main_()')
    s = s[:i] + body
    binds.sort()
    run = (f"void run(const void *push, size_t bytes, int ew, int eh, int y0, int y1) {{\n" + ("    if (bytes) memcpy(&p, push, bytes < sizeof p ? bytes : sizeof p);\n" if 'static P p;' in s else "")
           + "    for (int gy = y0; gy < y1; gy++) for (int gx = 0; gx < (ew + 7) / 8; gx++) {\n        gl_WorkGroupID = uvec3{(uint)gx, (uint)gy, 0};\n")
    setid = "gl_LocalInvocationID = uvec3{(uint)(i & 7), (uint)(i >> 3), 0}; gl_LocalInvocationIndex = (uint)i; gl_GlobalInvocationID = uvec3{(uint)(gx * 8 + (i & 7)), (uint)(gy * 8 + (i >> 3)), 0};"
    if co: run += (f"        Task t[64]; for (int i = 0; i < 64; i++) {{ {setid} t[i] = main_(); }}\n        for (bool live = true; live;) {{ live = false; for (int i = 0; i < 64; i++) if (!t[i].h.done()) {{ {setid} t[i].h.resume(); live = live || !t[i].h.done(); }} }}\n"
                   "        for (int i = 0; i < 64; i++) t[i].h.destroy();\n")
    else: run += f"        for (int i = 0; i < 64; i++) {{ {setid} main_(); }}\n"
    run += "    }\n}\n"
    bindf = "void bind(int i, Tex *t) { switch (i) { " + ' '.join(f"case {n}: {v}.t = t; break;" for n, v, k in binds) + " } }\n"
    open(f'{out}/sh_{name}.cpp', 'w').write(f'// made by gen.py from qfg_{name}.comp\n#include "glsl.h"\nnamespace glsl {{ namespace sh_{name} {{\n{s}\n{bindf}{run}}} }}\n')
