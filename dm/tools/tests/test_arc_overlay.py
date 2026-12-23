"""Mods' loose files inside a Monolith ARH1 archive (dm/host/arc_overlay.h): the patched index, the reads past the archive's end, and damaged indexes. Synthetic archives only."""
import os
from pathlib import Path
import shlex
import struct
import subprocess
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[3]
CHECK_C = r'''#include "arc_overlay.h"
#include <inttypes.h>
/* INDEX ARD_SIZE NAME FOLDERS OUT [OFFSET SIZE]...: the patched index goes to OUT; each read is printed as hex */
int main(int argc, char **argv) {
    if (argc < 6) return 2;
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2;
    fseek(f, 0, SEEK_END); size_t n = (size_t)ftell(f); rewind(f); uint8_t *d = malloc(n + 1); if (!d || fread(d, 1, n, f) != n) return 2;
    fclose(f);
    arc_index ix; arc_index_make(&ix, argv[4]); const char *why; arc_ext *x = arc_patch(d, n, strtoull(argv[2], 0, 0), argv[3], &ix, &why);
    printf("files %zu patched %zu why %s end %" PRIu64 "\n", ix.n, x ? x->nf : (size_t)0, why ? why : "-", x ? x->end : 0); if (!x) return 0;
    f = fopen(argv[5], "wb"); if (!f || fwrite(x->arh, 1, x->arh_n, f) != x->arh_n) return 2;
    fclose(f);
    for (int i = 6; i + 1 < argc; i += 2) {
        size_t sz = strtoull(argv[i + 1], 0, 0), got = 0; uint8_t *b = malloc(sz + 1); if (!b) return 2;
        memset(b, 0xEE, sz + 1); int ok = arc_read(x, strtoull(argv[i], 0, 0), b, sz, &got); printf("read %d %zu ", ok, got);
        for (size_t k = 0; k < got; k++) printf("%02x", b[k]);
        printf("%s\n", b[sz] == 0xEE ? "" : " OVERRUN"); free(b);
    }
    return 0;
}
'''
MIB = 1 << 20


def arh(paths, tail=3):
    """An ARH1 index of {path: (offset, stored, expanded, flags)}: a double-array trie whose leaves hold the last `tail` characters in the suffix table"""
    ids = {p: i for i, p in enumerate(paths)}; strings = bytearray(b'\0'); nodes = {0: [None, -1]}; free = 128
    def place(at, group):   # the children of node `at` lie at base ^ character
        nonlocal free
        base = free; free += 128; nodes[at][0] = base
        for c in sorted({p[0] for p, _ in group}):
            k = base ^ ord(c); sub = [(p[1:], full) for p, full in group if p[0] == c]; nodes[k] = [None, at]
            if len(sub) == 1 and len(sub[0][0]) <= tail or not all(p for p, _ in sub):
                assert len(sub) == 1
                nodes[k][0] = -len(strings); strings.extend(sub[0][0].encode() + b'\0' + struct.pack('<I', ids[sub[0][1]]))
            else: place(k, sub)
    place(0, [(p, p) for p in paths])
    table = b''.join(struct.pack('<ii', *(nodes.get(i) or (0, -1))) for i in range(free))
    mask = bytes.fromhex('12345678'); enc = lambda b: bytes(x ^ mask[i & 3] for i, x in enumerate(b[:len(b) & ~3])) + b[len(b) & ~3:]
    pad = -len(strings) % 4; so = 48; no = so + len(strings) + pad; fo = no + len(table)
    head = struct.pack('<4s9I8x', b'arh1', len(strings), free, so, len(strings), no, len(table), fo, len(paths), int.from_bytes(mask, 'little') ^ 0xf3f35353)
    return head + enc(bytes(strings)) + b'\0' * pad + enc(table) + b''.join(struct.pack('<Q4I', *paths[p], i) for p, i in ids.items()), fo


PATHS = {'/bdat/gb/evt/a.bdat': (0, 100, 0, 0), '/bdat/gb/evt/b.bdat': (112, 50, 200, 2), '/bdat/gb/menu.bdat': (224, 60, 300, 2), '/chr/en/x.bin': (336, 40, 0, 0)}


class ArcOverlay(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(); cls.addClassCleanup(cls.tmp.cleanup); cls.root = Path(cls.tmp.name)
        (cls.root / 'check.c').write_text(CHECK_C); cls.check = cls.root / 'check'
        subprocess.run([*shlex.split(os.environ.get('CC', 'cc')), '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-I', str(REPO / 'dm/host'), str(cls.root / 'check.c'), '-o', str(cls.check)], check=True)
        cls.index, cls.fo = arh(PATHS); (cls.root / 'bf.arh').write_bytes(cls.index)
        for name, data in {'one/bdat/gb/evt/b.bdat': b'B' * 20, 'one/bdat/gb/menu.bdat': b'plain', 'one/bf/bdat/gb/menu.bdat': b'this archive only', 'one/bdat/gb/new.bdat': b'not in the archive',
                           'one/chr/en/x.bin': b'', 'two/bdat/gb/evt/b.bdat': b'lost', 'two/bdat/gb/evt/a.bdat': b'A' * 5}.items():
            p = cls.root / name; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(data)

    def run_check(self, folders, *reads, name='bf', index='bf.arh', size=400):
        out = self.root / 'out.arh'; roots = ':'.join((self.root / f).as_posix() for f in folders)
        r = subprocess.run([str(self.check), str(self.root / index), str(size), name, roots, str(out), *map(str, reads)], capture_output=True, text=True, check=True).stdout.splitlines()
        entries = [struct.unpack_from('<Q4I', out.read_bytes(), self.fo + 24 * i) for i in range(len(PATHS))] if ' patched 0 ' not in r[0] else None
        return r[0], entries, [(int(a), int(b), bytes.fromhex(c)) for a, b, c in ((x + ' ').split(' ')[1:4] for x in r[1:])]

    def test_entries_point_at_the_mods_files(self):
        head, e, reads = self.run_check(['one', 'two'], MIB, 1000)
        self.assertRegex(head, r' patched 3 why - ')
        self.assertEqual(e[3], (336, 40, 0, 0, 3))   # an empty mod file changes nothing
        ok, n, data = reads[0]; self.assertTrue(ok)
        for i, want in ((0, b'A' * 5), (1, b'B' * 20), (2, b'this archive only')):   # the first folder wins, and the archive's own file over the plain path
            off, size, raw, flags, ident = e[i]
            self.assertEqual((size, raw, flags, ident, off % 16), (len(want), 0, 0, i, 0)); self.assertGreaterEqual(off, MIB)
            self.assertEqual(data[off - MIB:off - MIB + size], want)
        self.assertEqual((self.root / 'out.arh').read_bytes()[:self.fo], self.index[:self.fo])

    def test_another_archive_takes_the_plain_path(self):
        _, e, reads = self.run_check(['one'], MIB, 1000, name='bf_dlc')
        off, size, *_ = e[2]; self.assertEqual(reads[0][2][off - MIB:off - MIB + size], b'plain')

    def test_reads_inside_across_and_past_the_files(self):
        _, e, r = self.run_check(['two'], MIB + 1, 3, MIB, 5, MIB + 4, 40, MIB + 5, 2, MIB + 4000, 8, MIB - 8, 16)
        self.assertEqual(sorted(x[0] for x in e if x[0] >= MIB), [MIB, MIB + 16])
        whole = self.run_check(['two'], MIB, 4096)[2][0][2]; self.assertEqual(len(whole), 32)
        self.assertEqual([x[2] for x in r], [whole[1:4], whole[:5], whole[4:], whole[5:7], b'', b'\0' * 8 + whole[:8]])

    def test_no_file_of_the_archive_and_damaged_indexes(self):
        (self.root / 'none').mkdir(exist_ok=True); self.assertRegex(self.run_check(['none'])[0], 'files 0 patched 0 why - ')
        bad = {'magic': b'arh2' + self.index[4:], 'short': self.index[:40], 'cut': self.index[:self.fo + 10], 'count': self.index[:8] + b'\xff' * 4 + self.index[12:]}
        no = struct.unpack_from('<I', self.index, 20)[0]; bad['trie'] = self.index[:no] + bytes(x ^ 0x5a for x in self.index[no:self.fo]) + self.index[self.fo:]
        for k, d in bad.items():
            with self.subTest(k):
                (self.root / 'bad.arh').write_bytes(d); head = self.run_check(['one'], index='bad.arh')[0]
                self.assertIn(' patched 0 ', head); self.assertNotIn('why -', head)


if __name__ == '__main__':
    unittest.main()
