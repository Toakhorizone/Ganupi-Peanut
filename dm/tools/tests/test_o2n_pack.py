"""GANUPI: a packed RomFS of Ounce2NX (romfs.o2n-pack/ in a version folder's romfs/ place) reads the same as the folder it was made from, by each of its three
readers: the build's tools (dm/tools/romfs.py), the host (dm/host/o2n_pack.h, through a small program) and the launcher (O2nPack.java and DumpLayout's finding of
it, on the JVM). A made-up tree and parts of a few hundred bytes, so files cross from one part into the next; no game data."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path[:0] = [str(REPO / 'dm/tools'), str(REPO / 'scripts')]
import romfs
import pack_dump

LAUNCHER = REPO / 'android/app/src/main/java/dev/nxnative/android'
FILES = {'version.txt': b'e25c90c1\n', 'Font/a.zs': bytes(range(256)) * 3, 'Font/a-b.bin': b'x' * 700, 'Font.txt': b'beside the folder', 'Font/sub/deep/z': b'z' * 33,
         'Data/empty': b'', 'Data/b': b'b', 'Data/B': b'capital', 'Data/\u00e9.bin': 'é'.encode() * 40, 'Pack/whole': b'0123456789abcdef' * 60}
DIRS = ['Data/nothing', 'Zero']


def pack(files, dirs, out, part=512):
    """The format as Ounce2NX's packer writes it (tools/host/o2n_romfs_pack.py), with small parts"""
    out.mkdir(parents=True)
    data, entries = bytearray(), []
    for p in sorted([*files, *dirs]):
        if p in files: data += bytes(-len(data) % 16); entries.append((p, len(data), len(files[p]), 0)); data += files[p]
        else: entries.append((p, 0, 0, 1))
    data = bytes(data) or bytes(16)
    parts = [data[k:k + part] for k in range(0, len(data), part)]
    for k, b in enumerate(parts): (out / str(k)).write_bytes(b)
    index = bytearray(b'O2NRPAK1' + struct.pack('<IIQ', len(entries), len(parts), len(data)) + b''.join(struct.pack('<Q', len(b)) for b in parts))
    for p, off, size, flags in entries:
        n = p.encode(); index += bytes(-len(index) % 8) + struct.pack('<QQHH', off, size, flags, len(n)) + n
    (out / 'index').write_bytes(index)
    (out / '.o2n-pack.json').write_text(json.dumps({'parts': len(parts)}))
    return parts


def image(files, dirs, out, part=512):
    """The second form: a RomFS image as the console has it (level 3: header, folder and file tables, data), cut into parts of one size"""
    out.mkdir(parents=True)
    folders = sorted({'', *dirs, *('/'.join(p.split('/')[:k]) for p in [*files, *dirs] for k in range(1, p.count('/') + 1))})
    up = lambda p: p.rpartition('/')[0]
    name = lambda p: p.rpartition('/')[2].encode()
    place, at = {}, 0
    for d in folders: place[d] = at; at += 24 + (len(name(d)) + 3 & ~3)
    fplace, order, at = {}, sorted(files, key=lambda p: (folders.index(up(p)), p)), 0
    for p in order: fplace[p] = at; at += 32 + (len(name(p)) + 3 & ~3)
    link = lambda mine, places: places[mine[0]] if mine else 0xFFFFFFFF
    sibling = lambda p, all_, places: link([q for q in all_ if up(q) == up(p) and all_.index(q) > all_.index(p)], places)
    dt = b''.join(struct.pack('<6I', place[up(d)], sibling(d, folders[1:], place) if d else 0xFFFFFFFF, link([q for q in folders[1:] if up(q) == d], place), link([q for q in order if up(q) == d], fplace),
                              0xFFFFFFFF, len(name(d))) + name(d) + bytes(-len(name(d)) % 4) for d in folders)
    data, ft = bytearray(), b''
    for p in order:
        data += bytes(-len(data) % 16)
        ft += struct.pack('<IIQQII', place[up(p)], sibling(p, order, fplace), len(data), len(files[p]), 0xFFFFFFFF, len(name(p))) + name(p) + bytes(-len(name(p)) % 4); data += files[p]
    data += bytes(-len(data) % 16)
    a = 0x200 + len(data)   # the tables behind the data, as a console's image has them: folder hashes, folders, file hashes, files
    whole = struct.pack('<10Q', 0x50, a, 4, a + 4, len(dt), a + 4 + len(dt), 4, a + 8 + len(dt), len(ft), 0x200) + bytes(0x200 - 0x50) + data + b'\xff' * 4 + dt + b'\xff' * 4 + ft
    parts = [whole[k:k + part] for k in range(0, len(whole), part)]
    for k, b in enumerate(parts): (out / str(k)).write_bytes(b)
    return parts


HOST = r'''#include "o2n_pack.h"
static void walk(romfs_img *m, uint64_t k, const char *at) {
    for (uint64_t j = 0; j < m->e[k].b; j++) {
        const img_ent *x = &m->e[m->e[k].a + j]; char p[2048]; snprintf(p, sizeof p, "%s%s%.*s", at, *at ? "/" : "", x->nlen, m->names + x->name);
        if (j) { const img_ent *w = x - 1; size_t n = w->nlen < x->nlen ? w->nlen : x->nlen; int c = memcmp(m->names + w->name, m->names + x->name, n); if (c > 0 || (!c && w->nlen >= x->nlen)) printf("UNSORTED %s\n", p); }
        if (!x->type) { printf("dir %s\n", p); walk(m, m->e[k].a + j, p); continue; }
        uint8_t *b = malloc(x->b + 1), *c = malloc(x->b + 1); uint64_t h = 1469598103934665603ull;
        if (!o2n_read(m, b, x->b, x->a)) { printf("UNREAD %s\n", p); continue; }
        for (uint64_t i = 0; i < x->b; i++) if (!o2n_read(m, c + i, 1, x->a + i) || c[i] != b[i]) { printf("DIFFERS %s\n", p); break; }
        for (uint64_t i = 0; i < x->b; i++) h = (h ^ b[i]) * 1099511628211ull;
        printf("file %s %llu %016llx\n", p, (unsigned long long)x->b, (unsigned long long)h); free(b); free(c);
    }
}
int main(int argc, char **argv) {
    char why[400] = ""; if (argc < 2 || !o2n_is_pack(argv[1])) { puts("no pack"); return 3; }
    romfs_img *m = o2n_open(argv[1], why, sizeof why); if (!m) { puts(why); return 2; }
    if (!o2n_is_image(m)) return 4;
    walk(m, 0, ""); romfs_image_close(m); return 0;
}
'''

JAVA = r'''package dev.nxnative.android;
import java.io.File;
public final class O2nPackJvm {
    public static void main(String[] a) throws Exception {
        File pack = new File(a[0]);
        System.out.println("problem " + O2nPack.problem(pack));
        File found = O2nPack.romfs(pack.getParentFile());
        System.out.println("romfs " + (found == null ? null : found.getName()));
        for (int i = 1; i < a.length; i++) {
            byte[] b;
            try { b = O2nPack.read(pack, a[i], 1 << 20); } catch (java.io.IOException e) { System.out.println("error"); continue; }
            StringBuilder s = new StringBuilder();
            if (b != null) for (byte x : b) s.append(String.format("%02x", x & 0xff));
            System.out.println(b == null ? "none" : "read " + s);
        }
    }
}
'''


def fnv(b):
    h = 1469598103934665603
    for x in b: h = (h ^ x) * 1099511628211 & (1 << 64) - 1
    return f'{h:016x}'


class Packed(unittest.TestCase):
    make = staticmethod(pack)
    WHERE = 'romfs.o2n-pack'

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix='o2n_'); self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name).resolve()
        self.ver = self.root / 'games/bananza/updates/458752'
        self.src, self.pack = self.root / 'plain/romfs', self.ver / self.WHERE
        for p, b in FILES.items():
            f = self.src / 'by number' / str(list(FILES).index(p)); f.parent.mkdir(parents=True, exist_ok=True); f.write_bytes(b)   # (a Mac's file system may take Data/b for Data/B)
        self.parts = self.make(FILES, DIRS, self.pack)
        self.assertGreater(len(self.parts), 4)

    def test_the_tools_read_it_as_a_folder(self):
        top = romfs.Path(self.pack); found, folders = {}, []
        for d, dirs, files in romfs.os.walk(str(top)):
            rel = os.path.relpath(d, top)
            folders += [os.path.normpath(os.path.join(rel, n)) for n in dirs]
            for n in files:
                p = os.path.join(d, n)
                with romfs.open(p, 'rb') as f: found[os.path.normpath(os.path.join(rel, n))] = f.read()
                self.assertEqual(romfs.os.path.getsize(p), len(found[os.path.normpath(os.path.join(rel, n))]))
        self.assertEqual(found, FILES)
        self.assertEqual(sorted(folders), ['Data', 'Data/nothing', 'Font', 'Font/sub', 'Font/sub/deep', 'Pack', 'Zero'])
        self.assertEqual([p.name for p in sorted((top / 'Font').iterdir())], ['a-b.bin', 'a.zs', 'sub'])
        self.assertFalse((top / 'index').exists()); self.assertFalse((top / '0').exists())
        with self.assertRaises(FileNotFoundError): romfs.open(top / 'Font/none', 'rb')
        with self.assertRaises(OSError): romfs.open(top / 'Data/b', 'wb')

    def test_seeks_slices_and_maps(self):
        crossing = whole = 0
        for p, want in FILES.items():
            if not want: continue
            with romfs.open(romfs.Path(self.pack) / p, 'rb') as f:
                split = getattr(f.raw, 'copies_on_fileno', False); crossing += split; whole += not split
                f.seek(len(want) // 2); self.assertEqual(f.read(40), want[len(want) // 2:][:40])
                m = romfs.mmap.whole(f)
                self.assertEqual((m[:], m[3:9], len(m)), (want, want[3:9], len(want)))
                if not split: m.close()
                m = romfs.mmap.mmap(f.fileno(), 0, access=romfs.mmap.ACCESS_READ); self.assertEqual(m[:], want); m.close()
        self.assertTrue(crossing and whole, 'files inside one part and files that cross')

    def npdm(self):
        b = bytearray(0x800); b[:4] = b'META'; struct.pack_into('<II', b, 0x70, 0x100, 0x100); b[0x100:0x104] = b'ACI0'; struct.pack_into('<Q', b, 0x110, 0x040074A01BF12000)
        (self.ver / 'exefs').mkdir(); (self.ver / 'exefs/main').write_bytes(b'NSO0'); (self.ver / 'exefs/main.npdm').write_bytes(b)

    def test_the_build_takes_it_for_the_romfs(self):
        self.npdm(); dump = self.root / 'games/bananza'
        self.assertTrue(pack_dump.is_dump(dump))
        app, vers, dlc = pack_dump.scan(dump)
        self.assertEqual((f'{app:016X}', list(vers), dlc), ('040074A01BF12000', [458752], {}))
        rom = pack_dump.version_part(dump, vers, 458752, 'romfs')
        self.assertEqual((rom / 'version.txt').read_bytes(), FILES['version.txt'])
        self.assertEqual(rom.relative_to(dump).as_posix(), 'updates/458752/romfs.o2n-pack')
        (self.ver / 'romfs').mkdir()   # an empty romfs/ beside it changes nothing; one with files is the version's own
        self.assertEqual(pack_dump.version_part(dump, vers, 458752, 'romfs').name, 'romfs.o2n-pack')
        (self.ver / 'romfs/a').write_bytes(b'a'); self.assertEqual(pack_dump.version_part(dump, vers, 458752, 'romfs').name, 'romfs')

    def test_an_add_on_may_be_packed_too(self):
        self.npdm(); dump = self.root / 'games/bananza'
        pack({'dlc.bin': b'add-on'}, [], dump / 'dlc/040074A01BF13001/romfs.o2n-pack')
        _, _, dlc = pack_dump.scan(dump)
        self.assertEqual([(p / 'dlc.bin').read_bytes() for p in dlc.values()], [b'add-on'])

    def test_not_complete(self):
        self.npdm(); dump = self.root / 'games/bananza'
        (self.pack / 'index').rename(self.pack / 'index.o2n-part')
        self.assertFalse(pack_dump.is_dump(dump), 'without its index the copy did not finish')
        (self.pack / 'index.o2n-part').rename(self.pack / 'index')
        (self.pack / '1').write_bytes(self.parts[1][:-1])
        with self.assertRaisesRegex(ValueError, 'part 1 has 511 of 512'): romfs.O2nPack(str(self.pack))

    def host(self):
        c = self.root / 'host.c'; c.write_text(HOST); exe = self.root / 'host'
        subprocess.run([shutil.which('clang') or 'cc', '-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-fsanitize=address,undefined', '-I', str(REPO / 'dm/host'), str(c), '-o', str(exe)], check=True)
        return lambda: subprocess.run([str(exe), str(self.pack)], capture_output=True, text=True, encoding='utf-8', errors='replace')

    def listing(self):
        return sorted([f'file {p} {len(b)} {fnv(b)}' for p, b in FILES.items()]
                      + [f'dir {d}' for d in ['Data', 'Data/nothing', 'Font', 'Font/sub', 'Font/sub/deep', 'Pack', 'Zero']])

    @unittest.skipUnless(shutil.which('cc') or shutil.which('clang'), 'no C compiler')
    def test_the_host_reads_the_same(self):
        run = self.host()
        r = run(); self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(sorted(r.stdout.splitlines()), self.listing())
        index = (self.pack / 'index').read_bytes()
        (self.pack / '1').write_bytes(self.parts[1][:-1]); r = run(); self.assertEqual((r.returncode, 'part 1 has 511 of 512 bytes' in r.stdout), (2, True), r.stdout)
        (self.pack / '1').unlink(); r = run(); self.assertEqual((r.returncode, 'part 1 is missing' in r.stdout), (2, True), r.stdout)
        (self.pack / '1').write_bytes(self.parts[1])
        for cut in range(0, len(index), 7):   # a cut or altered index is refused or read, never past its end (the sanitizers watch)
            (self.pack / 'index').write_bytes(index[:cut]); self.assertEqual(run().returncode, 2, cut)
            b = bytearray(index); b[cut] ^= 0xFF; (self.pack / 'index').write_bytes(b); self.assertIn(run().returncode, (0, 2, 3), cut)
        (self.pack / 'index').unlink(); r = run(); self.assertEqual((r.returncode, 'did not finish' in r.stdout), (2, True), r.stdout)

    def launcher(self):
        out = self.root / 'classes'; out.mkdir(); j = self.root / 'O2nPackJvm.java'; j.write_text(JAVA, encoding='utf-8')
        subprocess.run(['javac', '-Xlint:all', '-Werror', '-encoding', 'UTF-8', '-d', str(out), str(LAUNCHER / 'O2nPack.java'), str(j)], check=True)
        return lambda *a: subprocess.run(['java', '-cp', str(out), 'dev.nxnative.android.O2nPackJvm', str(self.pack), *a], capture_output=True, text=True, check=True).stdout.splitlines()

    @unittest.skipUnless(shutil.which('javac') and shutil.which('java'), 'no JDK')
    def test_the_launcher_reads_the_same(self):
        run = self.launcher()
        names = [p for p in FILES if p.isascii()]
        self.assertEqual(run(*names, '/version.txt', 'Data', 'Data/nothing', 'nope'),
                         ['problem null', 'romfs romfs.o2n-pack'] + [f'read {FILES[p].hex()}' for p in names] + [f'read {FILES["version.txt"].hex()}', 'none', 'none', 'none'])
        (self.pack / '1').write_bytes(self.parts[1][:-1])
        self.assertEqual(run('version.txt'), ['problem Its part 1 has 511 of 512 bytes.', 'romfs null', 'error'])
        (self.pack / 'index').unlink()
        self.assertEqual(run('version.txt'), ['problem Its index file is not there yet.', 'romfs null', 'error'])

    def test_the_launcher_looks_for_it_where_it_looks_for_romfs(self):
        dump, p = ((LAUNCHER / n).read_text(encoding='utf-8') for n in ('DumpLayout.java', 'Pack.java'))
        self.assertIn('return romfs ? O2nPack.romfs(verDir) != null', dump)
        self.assertIn('The game\'s folder in switch is not complete', dump)
        self.assertIn('File f = O2nPack.romfs(pkg)', p)
        for n in ('RomfsCheck.java', 'GameFilesBridge.java'): self.assertIn('O2nPack.is(new File(romfs))', (LAUNCHER / n).read_text(encoding='utf-8'))
        host = (REPO / 'dm/host/hle_fs.c').read_text(encoding='utf-8')
        self.assertIn('if (parts) fd = o2n_part(parts, &at, &want);', host)


class ImageInParts(Packed):
    """The same checks on the second form, romfs/romfs.img.o2n-parts-hybrid/, but for what is about the first one's index and place"""
    make = staticmethod(image)
    WHERE = 'romfs/romfs.img.o2n-parts-hybrid'

    def test_the_build_takes_it_for_the_romfs(self):
        self.npdm(); dump = self.root / 'games/bananza'
        self.assertTrue(pack_dump.is_dump(dump))
        _, vers, _ = pack_dump.scan(dump)
        (self.ver / 'romfs/Movie').mkdir(); (self.ver / 'romfs/Movie/a.webm').write_bytes(b'a copy of a file of the image')   # the port keeps its films beside the image too
        rom = pack_dump.version_part(dump, vers, 458752, 'romfs')
        self.assertEqual(rom.relative_to(dump).as_posix(), 'updates/458752/' + self.WHERE)
        self.assertEqual((rom / 'version.txt').read_bytes(), FILES['version.txt'])

    def test_an_add_on_may_be_packed_too(self): pass

    def test_not_complete(self):
        last = len(self.parts) - 1
        for k, body, why in ((1, self.parts[1][:-1], 'part sizes'), (last, self.parts[last][:-1], 'behind its end'), (last, None, 'behind its end'), (0, b'x' * 512, 'header')):
            if body is None: (self.pack / str(k)).unlink()
            else: (self.pack / str(k)).write_bytes(body)
            with self.assertRaisesRegex(ValueError, why): romfs.O2nImage(str(self.pack))
            (self.pack / str(k)).write_bytes(self.parts[k])
        romfs.O2nImage(str(self.pack))

    @unittest.skipUnless(shutil.which('cc') or shutil.which('clang'), 'no C compiler')
    def test_the_host_reads_the_same(self):
        run = self.host(); r = run(); self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(sorted(r.stdout.splitlines()), self.listing())
        last, whole = len(self.parts) - 1, b''.join(self.parts)
        for k, body, why in ((1, self.parts[1][:-1], 'another size'), (last, self.parts[last][:-1], 'did not finish'), (last, None, 'did not finish'), (0, None, 'not there')):
            if body is None: (self.pack / str(k)).unlink()
            else: (self.pack / str(k)).write_bytes(body)
            r = run(); self.assertEqual((r.returncode, why in r.stdout), (2, True), r.stdout)
            (self.pack / str(k)).write_bytes(self.parts[k])
        head = struct.unpack_from('<10Q', whole)
        for at in [*range(0, 0x50, 3), *range(head[3], head[3] + head[4], 5), *range(head[7], len(whole), 5)]:   # altered tables are refused or read, never past their ends (the sanitizers watch)
            b = bytearray(whole); b[at] ^= 0xFF
            for k in range(len(self.parts)): (self.pack / str(k)).write_bytes(b[k * 512:(k + 1) * 512])
            r = run(); self.assertIn(r.returncode, (0, 2), (at, r.stderr[-600:]))

    @unittest.skipUnless(shutil.which('javac') and shutil.which('java'), 'no JDK')
    def test_the_launcher_reads_the_same(self):
        run, names = self.launcher(), [p for p in FILES if p.isascii()]
        self.assertEqual(run(*names, '/version.txt', 'Data', 'Data/nothing', 'nope', 'nope/a', 'Font/sub/deep/y'),
                         ['problem null', 'romfs null'] + [f'read {FILES[p].hex()}' for p in names] + [f'read {FILES["version.txt"].hex()}'] + ['none'] * 5)   # romfs null: asked for the folder above, romfs/
        (self.pack / '1').write_bytes(self.parts[1][:-1])
        self.assertEqual(run('version.txt'), ['problem Its part 1 has 511 bytes, its first 512.', 'romfs null', 'error'])


if __name__ == '__main__':
    unittest.main()
