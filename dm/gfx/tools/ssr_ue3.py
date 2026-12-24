# An Unreal Engine 3 global shader cache (BMSG) or package (ue3_body, ue3_shaders: Batman: Arkham Knight).
# A reader of shader_split.py: shader_readers.py has the contract and the order
#
# GANUPI: and NetherRealm Studios' packages (Mortal Kombat 11), Unreal Engine 3's tag and version 0x301 with a section table and 64-bit sizes of their own. The sections of a
# <package>_shaders.xxx file hold the shader records, under any name (ShaderCache, or by use: FX, Props, Supermove, Other). Table: u32 count, the first section HeaderData. Entry: u32 name length, name with its NUL, u64 raw offset, raw size, file offset and stored size, u32 chunk count, then per
# chunk u64 raw offset, raw size, file offset and stored size. Chunk at its file offset: u64 tag, block size, stored size, raw size, then per block u64 stored and raw size, then the blocks
# (0x20000 bytes raw, Oodle Kraken; equal sizes: stored whole). Record: u32 control length, u32 code length, u32 0, u32 code offset (= the control length), the control section, the code
# area; a compute shader's code area has no header
import struct

MAGICS = ((0, b'BMSG'), (0, bytes.fromhex('c1832a9e')))
JOB = None


def takes(ss, path, rel, head, args):
    return head[:4] == b'BMSG' or ss.ue3_package(head)   # a package: the tag and a positive file version (UE3)


NRS_HEAD = struct.pack('<IHH', 0x9E2A83C1, 0x301, 0x9D)
NRS_TABLE = struct.pack('<I', 11) + b'HeaderData\0'
NRS_CTL_MIN = 0x760   # the shortest control section: a section with fewer bytes holds no shader


def lzb_block(b, n):
    """An Oodle LZB16 block of one quantum (block header 8C 02, then a u16 BE of the stored length less one), which some short last blocks are (Mortal Kombat 11: 88 in 59,074) and the ooz
    worker does not know; None when it is not one. Token: low 4 bits the literals, high 4 the match length less 4, each 15 with an excess after it, then a u16 offset; a match excess with its
    top bit set holds an offset of 1 to 7 in its low bits instead"""
    if len(b) < 5 or b[0] & 0x7f != 0x0c or b[1] != 2 or n > 0x4000 or struct.unpack_from('>H', b, 2)[0] + 5 != len(b): return None
    out, i = bytearray(), 4

    def excess(have, i):
        v = b[i]
        return (have + v, i + 1) if v < 0xc0 else (((v << 8) - 0xc000 | have) + b[i + 1], i + 2)

    try:
        while True:
            t = b[i]; i += 1; lit, ml = t & 15, (t >> 4) + 4
            if lit == 15: lit, i = excess(15, i)
            if lit >= n - len(out): return bytes(out + b[i:]) if len(out) + len(b) - i == n else None   # the last literals: the token may name more than are left
            out += b[i:i + lit]; i += lit
            if ml == 19 and b[i] & 0x80:
                ml, off = (b[i] >> 3 & 15) + 4, b[i] & 7; i += 1
                if ml == 19: ml, i = excess(ml, i)
            else:
                e = 0
                if ml == 19: e = b[i]; ml += e; i += 1
                off = b[i] | b[i + 1] << 8; i += 2
                if e == 0x7f: ml, i = excess(ml, i)
            if not 0 < off <= len(out) or len(out) + ml > n: return None
            for _ in range(ml): out.append(out[-off])
    except IndexError: return None


def nrs_chunk(ss, d, at, where):
    tag, block, _, raw = struct.unpack('<4Q', ss.span(d, at, 32, where))
    if tag != 0x9E2A83C1 or not 0 < block <= 1 << 24: ss.red(f'{where}: no compressed chunk at {at:#x}')
    n = (raw + block - 1) // block
    sizes = struct.unpack(f'<{2 * n}Q', ss.span(d, at + 32, 16 * n, where)); o = at + 32 + 16 * n; out = []
    for c, u in zip(sizes[::2], sizes[1::2]):
        b = ss.span(d, o, c, where); out.append(b if c == u else lzb_block(b, u) or ss.oodle(b, u)); o += c
    out = b''.join(out)
    if len(out) != raw: ss.red(f'{where}: the chunk at {at:#x} has {len(out):#x} bytes, not {raw:#x}')
    return out


def nrs_sections(ss, d, where):
    """(name, bytes) of each section long enough for a shader, decoded"""
    i = d.find(NRS_TABLE, 4, 0x1000)
    if i < 0: ss.red(f'{where}: no section table')
    count = struct.unpack_from('<I', d, i - 4)[0]
    for _ in range(count):
        n = struct.unpack('<I', ss.span(d, i, 4, where))[0]; name = ss.span(d, i + 4, n, where)[:-1].decode('latin-1'); i += 4 + n
        base, size, _, _, chunks = struct.unpack('<4QI', ss.span(d, i, 36, where)); i += 36
        table = struct.unpack(f'<{4 * chunks}Q', ss.span(d, i, 32 * chunks, where)); i += 32 * chunks
        if size < NRS_CTL_MIN or name in ('HeaderData', 'Package'): continue   # the package's name table and flags
        out = bytearray()
        for raw, length, at, _ in zip(*[iter(table)] * 4):
            b = nrs_chunk(ss, d, at, where)
            if raw != base + len(out) or len(b) != length: ss.red(f'{where}: a chunk of section {name} is not where its table says')
            out += b
        if len(out) != size: ss.red(f'{where}: section {name} has {len(out):#x} bytes, not {size:#x}')
        yield name, bytes(out)


def nrs_shaders(ss, d, where):
    out, at = [], 0
    while (c := d.find(ss.CTL_MAGIC, at)) >= 0:
        at = c + 4
        if c < 16: continue
        nctl, ncode, zero, off = struct.unpack_from('<4I', d, c - 16)
        if zero or off != nctl or not NRS_CTL_MIN <= nctl <= 1 << 20 or c + nctl + ncode > len(d): continue
        ctl, code = d[c:c + nctl], d[c + nctl:c + nctl + ncode]
        st = ss.sph_stage(code) if code[:4] == ss.GFX_MAGIC else 'cs'
        why = ss.check(where, st, ctl, code) if st else 'no stage in the code area header'
        if why: ss.red(f'{where}: shader record at {c:#x} ({st}): {why}')
        out.append((f'{where}#UE3@{c:x}', st, ctl, code)); at = c + nctl + ncode
    n = d.count(ss.CTL_MAGIC)
    if n != len(out): print(f'[RED] {where}: {n - len(out)} of {n} control sections are in no shader record (left out)', flush=True)
    return out


def scan(ss, path, rel, head, args, found, trees):
    with ss.open(path, 'rb') as f: d = f.read()
    if d[:8] == NRS_HEAD:
        for name, b in nrs_sections(ss, d, '/' + rel): found += nrs_shaders(ss, b, f'/{rel}#{name}')
        return rel, ss.uniq_keys(found), ss.var_pairs(found), trees
    found += ss.ue3_shaders(ss.ue3_body(d, '/' + rel) if d[:4] == ss.UE3_TAG else d, '/' + rel)
    return rel, ss.uniq_keys(found), ss.var_pairs(found), trees
