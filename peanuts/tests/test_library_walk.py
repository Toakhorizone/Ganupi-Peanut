"""The library's walk with mods beside the games (issue #46): a game folder that also holds the update and DLC folders and a Mods folder, the way Eden is
set up. A mod for Eden is a folder with exefs/ (patches, sometimes its own main.npdm) and romfs/; the walk took one as a dump folder, and a dump wins over
an NSP of the same title, so Breath of the Wild's base became "!!!BOTW Optimizer, dump folder". dev.peanuts.ui.LibraryWalk runs here on the JVM (javac/java
only, the pattern of test_compressed.py) over a made-up tree: empty files with game-like names, no game data. The source check says the scanner walks with it.

The dump folders are found in every layout upstream's DumpLayout reads (igawa6's review of #249): the dump tools' base/ and updates/<version>/, the console's
as OunceCake serves it (base/program/0/), an update alone, and one version's folder (exefs/ at its top)."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
UI = REPO / 'android/app/src/main/java/dev/peanuts/ui'
SRC = [UI / 'LibraryWalk.java', UI / 'OunceGames.java']   # GANUPI: OunceGames

RUNNER = r'''package dev.peanuts.ui;
import java.io.File;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.Map;
public final class LibraryWalkTest {
    public static void main(String[] a) {
        File root = new File(a[0]);
        Map<Long, Map<String, String>> builds = new LinkedHashMap<>();   // the game's builds: <version>=<main's build ID> arguments
        for (int i = 1; i < a.length; i++) { String[] kv = a[i].split("=", 2); builds.put(Long.parseLong(kv[0]), Collections.singletonMap("main", kv[1])); }
        int cut = root.getPath().length() + 1;
        LibraryWalk.walk(root, 0, new LibraryWalk.Sink() {
            public void dump(File d) { if (OunceGames.is(d)) System.out.println("ounce " + OunceGames.launcherId(d) + " " + d.getPath().substring(cut).replace('\\', '/') + " " + OunceGames.name(d)); System.out.println("dump " + LibraryWalk.versionOf(LibraryWalk.mainBuildId(d), builds) + " " + d.getPath().substring(cut).replace('\\', '/')); }
            public void file(File f) { if (OunceGames.small(f)) System.out.println("small " + f.getPath().substring(cut).replace('\\', '/')); System.out.println("file " + f.getPath().substring(cut).replace('\\', '/')); }
        });
    }
}
'''

# Main's build ID in a dump (GitHub issue #370): game.tsv keeps its first 16 bytes; the NSO header has 32 at 0x40
V190, V0, OTHER = '0123456789abcdef0123456789abcdef', 'fedcba9876543210fedcba9876543210', '00112233445566778899aabbccddeeff'
BUILDS = {1114112: V190.upper(), 0: V0}   # as game.tsv may write them; the walk compares in lower case


def nso(build):
    h = bytearray(0x100)
    h[:4] = b'NSO0'
    h[0x40:0x50] = bytes.fromhex(build)
    h[0x50:0x60] = bytes(range(16))
    return bytes(h)

BOTW = 'The Legend of Zelda Breath of the Wild [01007EF00011E000][v0].nsp'
BOTW_UPDATE = 'Updates/The Legend of Zelda_ Breath of the Wild 1.9.0 [01007EF00011E800][v1114112][UPD].nsp'

# The reporter's layout (issue #46), the games as empty files, every mod in one of the layouts Eden and Atmosphere use
TREE = [
    BOTW,
    'Metroid Dread [010093801237C000][v0].xci',
    BOTW_UPDATE,
    'DLC/Some Game Pass [0100A61018681001][v0].nsp',
    'Saves/01007EF00011E000/game_data.sav',
    # Eden's load/ layout, under a folder per game: the mod's own main.npdm (a heap change) beside its RomFS
    'Mods/The Legend of Zelda Breath of the Wild/!!!BOTW Optimizer/exefs/main.npdm',
    'Mods/The Legend of Zelda Breath of the Wild/!!!BOTW Optimizer/romfs/Pack/Bootup.pack',
    # the same, under the title ID
    'Mods/01007EF00011E000/60 FPS/exefs/0123456789abcdef.ips',
    # a mod that replaces the game's code too
    'Mods/0100A61018680000/Full Code Mod/exefs/main',
    'Mods/0100A61018680000/Full Code Mod/exefs/main.npdm',
    # a mod put straight into the game folder: patches only
    'Loose Mod/exefs/main.npdm',
    'Loose Mod/exefs/patch.pchtxt',
    'Loose Mod/romfs/Actor/x.bin',
    # Atmosphere's layout copied as it is
    'atmosphere/contents/01007EF00011E000/exefs/main.npdm',
    # real dump folders: the dump tools' layout, and one version's folder (exefs/ and romfs/ at its top, played with a pack made elsewhere)
    'Kart/base/exefs/main',
    'Kart/base/exefs/main.npdm',
    'Kart/base/romfs/data.bin',
    'Kart/updates/65536/exefs/main',
    'One Version/exefs/main',
    'One Version/exefs/main.npdm',
    'One Version/exefs/sdk',
    'One Version/romfs/data.bin',
    # one version's folder for a title that ships no separate sdk module (carries rtld instead)
    'One Version No Sdk/exefs/main',
    'One Version No Sdk/exefs/main.npdm',
    'One Version No Sdk/exefs/rtld',
    'One Version No Sdk/romfs/data.bin',
    # mods loose in the game folder that bring a whole main of their own (igawa6's review of #249): no sdk and no rtld, so no dump
    'Loose Code Mod/exefs/main',
    'Loose Code Mod/exefs/main.npdm',
    'Loose Code Mod/exefs/subsdk9',
    'Loose Code Mod/romfs/Actor/x.bin',
    # Eden's load/<title ID>/<mod>/ copied without its load folder
    '01007EF00011E000/60 FPS Code/exefs/main',
    '01007EF00011E000/60 FPS Code/exefs/main.npdm',
    # a mod that loads its own code module beside the game's (subsdk9 and its main.npdm)
    'Plugin Mod/exefs/main.npdm',
    'Plugin Mod/exefs/subsdk9',
    # the console's layout as OunceCake serves it: each version's package at program/0/ (the walk did not see it before)
    'Ounce/base/program/0/exefs/main',
    'Ounce/base/program/0/exefs/main.npdm',
    'Ounce/base/program/0/romfs/data.bin',
    'Ounce/updates/65536/program/0/exefs/main',
    'Ounce/updates/65536/program/0/control/control.nacp',
    # the same with a data content at the program's index: the program's package one level down
    'Ounce Data/base/program/0/program/exefs/main',
    'Ounce Data/base/program/0/program/romfs/data.bin',
    'Ounce Data/base/program/0/data/romfs/x.bin',
    # an update alone that carries the whole game (it was listed as its version's folder, Update Only/updates/196608)
    'Update Only/updates/196608/exefs/main',
    'Update Only/updates/196608/exefs/main.npdm',
    'Update Only/updates/196608/romfs/data.bin',
]

# GANUPI: Ounce2NX's games (owner 2026-12-25): a small NSP, and beside it the memory card's folder switch with the game's files. Beside an NSP at the top, and
# one in a folder at the walk's last level; a folder switch that holds other games is walked as before
OUNCE = {
    'Donkey Kong Bananza [01001CD475D56000].nsp': b'PFS0',
    'switch/ounce2nx/card-id': b'',
    'switch/ounce2nx/games/bananza/game.ini': b'# Written by a tool\nname = Donkey Kong Bananza\ntitle_id = 0x01001cd475d56000\noption = up:fsr1 off Upscaling: FSR 1\n',
    'switch/ounce2nx/games/bananza/updates/458752/exefs/main': b'',
    'switch/ounce2nx/games/bananza/updates/458752/exefs/main.npdm': b'',
    'switch/ounce2nx/games/bananza/updates/458752/romfs.o2n-pack/0': b'',
    'switch/ounce2nx/games/no code yet/game.ini': b'name = Half copied\n',
    'switch/other/Some Game [0100000000010000].nsp': b'PFS0',
    # another port, which keeps its games under a name of its own: in its place, and its whole folder put among Ounce2NX's games (as the owner did)
    'Mario Kart World [01001CE75E3C2000][Base].nsp': b'PFS0',
    'switch/kart_port/Config.nro': b'',
    'switch/kart_port/games/mkw/base/exefs/main': b'',
    'switch/kart_port/games/mkw/base/exefs/main.npdm': b'',
    'switch/kart_port/games/mkw/base/romfs/romfs.img.o2n-parts-hybrid/0': b'',
    'switch/ounce2nx/games/kart_port/games/mkw/base/exefs/main': b'',
    'switch/ounce2nx/games/kart_port/games/mkw/base/exefs/main.npdm': b'',
    'Switch 2/Racing/Fast Fusion.nsp': b'PFS0',
    'Switch 2/Racing/switch/ounce2nx/games/fast-fusion/updates/262144/exefs/main': b'',
    'Switch 2/Racing/switch/ounce2nx/games/fast-fusion/updates/262144/exefs/main.npdm': b'',
}
OUNCE_DUMPS = {'switch/ounce2nx/games/bananza': ('01001CD475D56000', 'Donkey Kong Bananza'), 'Switch 2/Racing/switch/ounce2nx/games/fast-fusion': ('null', ''),
               'switch/kart_port/games/mkw': ('null', ''), 'switch/ounce2nx/games/kart_port/games/mkw': ('null', '')}

DUMPS = ['Kart', 'One Version', 'One Version No Sdk', 'Ounce', 'Ounce Data', 'Update Only']

# The mains with an NSO header (the others are empty files): the issue's layout, one version's folder updated to 1.9.0 on a PC; an OunceCake base of the
# base game; a base of a build the game's profile does not list
MAINS = {'One Version/exefs/main': V190, 'Ounce/base/program/0/exefs/main': V0, 'Ounce Data/base/program/0/program/exefs/main': OTHER}
VERSIONS = {'One Version': 1114112, 'One Version No Sdk': -1, 'Ounce': 0, 'Ounce Data': -1, 'Kart': -1, 'Update Only': -1}


@unittest.skipUnless(shutil.which('javac') and shutil.which('java'), 'no JDK')
class Walk(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='library_walk_')
        base = Path(cls.tmp.name)
        cls.classes = base / 'classes'
        cls.classes.mkdir()
        runner = base / 'LibraryWalkTest.java'
        runner.write_text(RUNNER, encoding='utf-8')
        subprocess.run(['javac', '-Xlint:all', '-Werror', '-encoding', 'UTF-8', '-d', str(cls.classes), *map(str, SRC), str(runner)], check=True)
        cls.root = base / 'switch'
        for p in TREE:
            f = cls.root / p
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(nso(MAINS[p]) if p in MAINS else b'')
        for p, b in OUNCE.items():
            f = cls.root / p
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_bytes(b)
        r = subprocess.run(['java', '-Dfile.encoding=UTF-8', '-Dstdout.encoding=UTF-8', '-cp', str(cls.classes), 'dev.peanuts.ui.LibraryWalkTest', str(cls.root),
                            *(f'{v}={m}' for v, m in BUILDS.items())], capture_output=True, text=True, encoding='utf-8', check=True)
        lines = r.stdout.splitlines()
        cls.versions = {l.split(' ', 2)[2]: int(l.split(' ', 2)[1]) for l in lines if l.startswith('dump ')}
        cls.ounce = {p: cls.versions.pop(p) for p in OUNCE_DUMPS if p in cls.versions}
        cls.dumps = list(cls.versions)
        cls.small = [l[6:] for l in lines if l.startswith('small ')]
        cls.lines = lines
        cls.files = [l[5:] for l in lines if l.startswith('file ')]

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_mods_are_no_dumps(self):
        self.assertEqual(sorted(self.dumps), DUMPS, 'only the real dump folders, each once, as the dump and not one of its versions')

    def test_the_version_from_main(self):
        """A dump folder without an updates/<version> folder takes the version of its main's build (GitHub issue #370: one version's folder updated to 1.9.0
        was the base game's version, and the sheet said Wrong version); a main of no listed build, an empty file or none: -1, the base's version stays"""
        self.assertEqual(self.versions, VERSIONS)

    def test_the_folder_switch_beside_an_nsp(self):
        """GANUPI: each game in switch/ounce2nx/games is a dump folder, wherever the NSP beside the folder is found, with the ID of the small NSP that belongs to
        it and the name of its game.ini; nothing else of ounce2nx/ is walked, and a game without its code is none"""
        self.assertEqual(sorted(self.ounce), sorted(OUNCE_DUMPS))
        for p, (nsp, name) in OUNCE_DUMPS.items(): self.assertIn(f'ounce {nsp} {p} {name}', self.lines)
        self.assertEqual(len([l for l in self.lines if l.startswith('ounce ')]), len(OUNCE_DUMPS), 'each once')
        self.assertEqual([f for f in self.files if 'ounce2nx' in f or 'kart_port' in f], [])
        self.assertIn('switch/other/Some Game [0100000000010000].nsp', self.files)
        self.assertIn('Donkey Kong Bananza [01001CD475D56000].nsp', self.small)
        self.assertNotIn('Metroid Dread [010093801237C000][v0].xci', self.small)

    def test_the_folder_switch_as_a_game_folder(self):
        r = subprocess.run(['java', '-cp', str(self.classes), 'dev.peanuts.ui.LibraryWalkTest', str(self.root / 'switch')], capture_output=True, text=True, encoding='utf-8', check=True)
        self.assertEqual(sorted(l.split(' ', 2)[2].strip() for l in r.stdout.splitlines() if l.startswith('ounce ')),
                         ['kart_port/games/mkw', 'ounce2nx/games/bananza Donkey Kong Bananza', 'ounce2nx/games/kart_port/games/mkw'])

    def test_a_small_nsp_by_its_name(self):
        """A port without a game.ini: its NSPs belong to the game whose name they have, or have in front (the settings' NSP)"""
        out = Path(self.tmp.name) / 'Named.java'
        out.write_text('package dev.peanuts.ui; public final class Named { public static void main(String[] a) { for (int i = 1; i < a.length; i++) System.out.println(OunceGames.named(a[i], a[0])); } }')
        subprocess.run(['javac', '-encoding', 'UTF-8', '-cp', str(self.classes), '-d', str(self.classes), str(out)], check=True)
        names = ['Mario Kart World', 'Mario Kart World Config', 'Mario Kart World [01001CE75E3C2000][Base].nsp', 'mario kart  world', 'Mario Kart Worldwide', 'Mario Kart 8 Deluxe', '']
        r = subprocess.run(['java', '-cp', str(self.classes), 'dev.peanuts.ui.Named', 'Mario Kart World', *names], capture_output=True, text=True, check=True)
        self.assertEqual(r.stdout.split(), ['true', 'true', 'true', 'true', 'false', 'false', 'false'])

    def test_nothing_from_a_mods_folder(self):
        self.assertEqual([f for f in self.files if f.lower().startswith(('mods/', 'atmosphere/'))], [])

    def test_the_games_are_still_found(self):
        for p in (BOTW, 'Metroid Dread [010093801237C000][v0].xci', BOTW_UPDATE, 'DLC/Some Game Pass [0100A61018681001][v0].nsp'):
            self.assertIn(p, self.files)


class Source(unittest.TestCase):
    def test_whole_code_requires_sdk_or_rtld(self):
        """One version's folder counts as a dump only with sdk or rtld beside main (LibraryWalk.wholeCode): every title ships rtld even when it has no
        separate sdk module, while a loose code mod brings at most main, main.npdm and subsdk9."""
        tsvs = sorted((REPO / 'dm/games').glob('*/game.tsv'))
        self.assertTrue(tsvs)
        for tsv in tsvs:
            mods = [l.split('\t')[1].split() for l in tsv.read_text(encoding='utf-8').splitlines() if l.startswith('modules\t')]
            self.assertEqual(len(mods), 1, tsv.parent.name)
            self.assertIn('main', mods[0], tsv.parent.name)
        walk = (UI / 'LibraryWalk.java').read_text(encoding='utf-8')
        self.assertIn('new File(exefs, "main").isFile() && new File(exefs, "main.npdm").isFile()', walk)
        self.assertIn('(new File(exefs, "sdk").isFile() || new File(exefs, "rtld").isFile())', walk)

    def test_the_layouts_are_upstreams(self):
        """The walk finds a version's package where upstream's DumpLayout does (root, versions): the same three places, the same version folders"""
        walk = (UI / 'LibraryWalk.java').read_text(encoding='utf-8')
        up = (REPO / 'android/app/src/main/java/dev/nxnative/android/DumpLayout.java').read_text(encoding='utf-8')
        for line in ('for (String r : new String[] {"", "program/0", "program/0/program"}) {',
                     'if (new File(d, "exefs").isDirectory() || new File(d, "romfs").isDirectory()) return d;',
                     r'u.getName().matches("\\d+") && new File(root(u), "exefs/main").isFile()'):
            self.assertTrue(line in up, 'upstream changed: ' + line)
            self.assertTrue(line in walk, 'walk: ' + line)
        self.assertTrue('new File(root(new File(dump, "base")), "exefs/main").isFile()' in up, 'upstream changed: the base')
        self.assertTrue('new File(root(new File(d, "base")), "exefs/main").isFile()' in walk, 'walk: the base')

    def test_the_scanner_walks_with_it(self):
        s = (UI / 'LibraryScanner.java').read_text(encoding='utf-8')
        self.assertIn('LibraryWalk.walk(root, 0,', s)
        # GANUPI: Ounce2NX's folders after everything else (a .nup of the same game stays the one that is played), their small NSPs no games of their own
        self.assertIn('if (OunceGames.is(d)) ounce.add(d); else out.addAll(LibraryScanner.this.dump(d));', s)
        self.assertLess(s.index('walk(root, sources, seen, ounce);'), s.index('ounceSources(ounce, sources);'))
        self.assertIn('if (s.kind != BASE || !s.needsImport()) return false;', s)
        self.assertIn('String game = ounceNsps.get(s.titleId);', s)
        self.assertIn('OunceGames.small(s.file)) for (Map.Entry<String, String> p : portNames.entrySet()) if (OunceGames.named(', s)
        self.assertNotIn('boolean isDump(File', s, 'one dump rule, LibraryWalk\'s')
        self.assertNotIn('listFiles();', s.split('LibraryWalk.walk(')[0].split('// ---- The walk ----')[-1], 'no walk of its own')
        # a dump folder with no updates/<version> takes its main's build's version (GitHub issue #370)
        self.assertIn('if (v == 0) v = Math.max(0, LibraryWalk.versionOf(LibraryWalk.mainBuildId(d), profileBuilds(id)));', s)
        self.assertIn('Method buildMap = profileClass.getDeclaredMethod("buildMap");', s)
        self.assertIn('Map<Long, Map<String, String>> buildMap() {', (REPO / 'android/app/src/main/java/dev/nxnative/android/Profile.java').read_text(encoding='utf-8'))

    def test_probe_cache_versioned(self):
        """Probe cache keys carry a version suffix so stale pre-v2 (64-title truncated) caches re-probe once after an update"""
        s = (UI / 'LibraryScanner.java').read_text(encoding='utf-8')
        self.assertIn('private static final String PROBE_CACHE_VER = "|v2";', s)
        self.assertIn('String key = f.getPath() + "|" + f.length() + "|" + f.lastModified() + PROBE_CACHE_VER;', s)
        self.assertIn('if (!k.endsWith(PROBE_CACHE_VER)) { cacheDirty = true; continue; }', s)


if __name__ == '__main__':
    unittest.main()
