"""One mods folder for several games: every .nup of a folder has <folder>/mods (NspDirect.gameHome, ModRuntime.modsRoot), and a mod is one game's (ModStore.list by
mod.json's title_id, ModRuntime.mods for a mod.json of before it had one). ModRuntime, ModStore and ModImporter on the JVM, with the app's own .nup reader (Nup)
and made-up .nup headers without a game in them."""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
MAIN = REPO / 'android/app/src/main/java'
JAVA = MAIN / 'dev/peanuts'
SRCS = [JAVA / 'mods' / f'{n}.java' for n in ('ModRuntime', 'ModStore', 'ModImporter', 'ModShaders', 'ModPort', 'PortInstall', 'Sarc', 'Msbt', 'Bntx', 'Bflan', 'Bflyt')] \
    + [JAVA / 'build/Compressed.java', JAVA / 'build/NspDirect.java']

STUBS = {
    'dev/nxnative/android/BuildConfig.java': '''package dev.nxnative.android;
public final class BuildConfig {
    public static final String NX_PROFILES = "", NX_DMSH_VK_CHAIN = "", NX_DMSH_VK_ABI = "", NX_DMSH_VK_ABI_COMPAT = "";
}
''',
    'android/content/Context.java': 'package android.content;\npublic class Context { public java.io.File getFilesDir() { return null; } }\n',
    'dev/peanuts/PeanutsPrefs.java': 'package dev.peanuts;\npublic final class PeanutsPrefs { public static java.io.File buildGameDir(android.content.Context c, String id) { return null; } }\n',
    'dev/peanuts/build/Importer.java': 'package dev.peanuts.build;\npublic final class Importer { public static final String CLASS = "none"; static String lastError() { return ""; } }\n',
    'dev/peanuts/mods/SharedFolder.java': '''package dev.peanuts.mods;
import java.io.File;
import java.util.List;
public final class SharedFolder {   // each argument is one command, its words apart by "|"; one line of answer each
    public static void main(String[] args) throws Exception {
        for (String cmd : args) {
            String[] a = cmd.split("\\\\|");
            File home = new File(a[1]), root = ModRuntime.modsRoot(home);
            switch (a[0]) {
                case "import": { ModImporter.Result r = ModImporter.importFrom(new File(a[3]), root, a[2], a[4], null); System.out.println(r.ok ? r.modName : r.error); break; }
                case "list": {   // as the game's Mods page and the quick menu show them: <folder>=on or off
                    StringBuilder b = new StringBuilder();
                    for (ModStore.Mod m : ModRuntime.mods(home, a[2])) b.append(m.dir.getName()).append(m.enabled ? "=on " : "=off ");
                    System.out.println(b.toString().trim());
                    break;
                }
                case "start": {   // every line GameActivity.start makes of the mods, their paths from the mods folder on
                    StringBuilder b = new StringBuilder(String.valueOf(ModRuntime.romfsOverlayEnv(null, home, a[2], null, null)));
                    for (File f : ModRuntime.cheatsDirs(home, a[2], null)) b.append(" cheats=").append(f.getPath());
                    for (String l : ModRuntime.addOnOverlayEnv(home, a[2], null)) b.append(' ').append(l);
                    for (String l : ModRuntime.sdcardEnv(home, a[2], null)) if (!l.startsWith("DM_SDCARD=")) b.append(' ').append(l);
                    System.out.println(b.toString().replace(root.getPath() + File.separator, "").replace(File.separatorChar, '/'));
                    break;
                }
                case "strays": {   // as Mod Manager shows them, a[2]: the games the app knows in the folder, apart by ",": <folder>=<whose>
                    StringBuilder b = new StringBuilder();
                    for (ModStore.Mod m : ModRuntime.strays(home, List.of(a[2].split(",")))) b.append(m.dir.getName()).append('=').append(m.titleId).append(' ');
                    System.out.println(b.toString().trim());
                    break;
                }
                case "variant": System.out.println(ModStore.variantId(a[2], ModStore.enabledCodeMods(ModRuntime.mods(home, a[2])))); break;
                case "claim": {   // before a start or a list of the game's mods (ModsSection.claim), a[3]: the variant ids that have a pack, apart by ",": the mods whose game Play asks for
                    StringBuilder b = new StringBuilder();
                    for (ModStore.Mod m : ModRuntime.claimBuilt(home, a[2], List.of(a.length > 3 ? a[3].split(",") : new String[0])::contains)) b.append(m.dir.getName()).append(' ');
                    System.out.println(b.toString().trim());
                    break;
                }
                case "unclaimed": System.out.println(ModRuntime.unclaimed(home, a[2]).size()); break;
                case "games": System.out.println(String.join(" ", new java.util.TreeSet<>(ModRuntime.games(home)))); break;
                case "game": ModStore.setGame(root, a[3], a[2]); System.out.println("game"); break;
                case "build": System.out.println(ModStore.needsBuild(ModRuntime.mods(home, a[2]))); break;
                case "set": ModStore.setEnabled(root, a[2], a[3], Boolean.parseBoolean(a[4])); System.out.println("set"); break;
                case "order": ModStore.setOrder(root, a[2], List.of(a).subList(3, a.length)); System.out.println("order"); break;
                case "same": System.out.println(ModStore.sameGame(a[1], a[2])); break;
                default: throw new IllegalArgumentException(cmd);
            }
        }
    }
}
''',
}

ZELDA, XENO = '01007EF00011E000', '010074F013262000'
OLD = '{\n  "name": "%s",\n  "version": "",\n  "enabled": %s,\n  "order": %d,\n  "kind": "%s"\n}\n'   # mod.json as the app wrote it before title_id


def nup(path, *packages):
    """A .nup of packages (title ID, kind: 0 base, 1 update, 2 add-on) with one empty folder each and no files"""
    n = len(packages)
    end = 0x30 + 0x40 * n + 0x18
    toc = b'TOC\x01' + struct.pack('<IQQQQ', n, 1, 0, end, 0) + bytes(8)
    for tid, kind in packages:
        toc += struct.pack('<QIIIIBB', int(tid, 16), 0, 0, 0xFFFFFFFF, 0xFFFFFFFF, kind, 0) + bytes(0x26)
    toc += bytes(0x18)
    assert len(toc) == end
    size = (0x80 + end + 15) & ~15
    head = b'NUP\x01' + struct.pack('<HHQQ', 0x80, 0, 0x80, end) + bytes(0x20) + struct.pack('<QQII', size, size, n, 0)
    path.write_bytes((head.ljust(0x80, b'\0') + toc).ljust(size, b'\0'))


@unittest.skipUnless(shutil.which('javac') and shutil.which('java'), 'no JDK')
class SharedFolderTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='mods_shared_')
        cls.root = Path(cls.tmp.name)
        cls.classes = cls.root / 'classes'
        for name, text in STUBS.items():
            f = cls.root / 'stub' / name
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(text, encoding='utf-8')
        # the launcher's Nup with only what it reaches, the stubs before the app's own classes
        subprocess.run(['javac', '-encoding', 'UTF-8', '-nowarn', '-proc:none', '-sourcepath', os.pathsep.join([str(cls.root / 'stub'), str(MAIN)]), '-d', str(cls.classes),
                        str(MAIN / 'dev/nxnative/android/Nup.java'), str(cls.root / 'stub/dev/peanuts/mods/SharedFolder.java')] + [str(s) for s in SRCS],
                       check=True, capture_output=True, text=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.home = Path(tempfile.mkdtemp(dir=self.root, prefix='games_'))

    def run_all(self, *cmds):
        """Each command ('list|<title>' ...) on this test's folder, in one JVM: their answers"""
        args = []
        for c in cmds:
            verb, rest = c.split('|', 1)
            args.append(f'{verb}|{self.home}|{rest}')
        r = subprocess.run(['java', '-cp', str(self.classes), 'dev.peanuts.mods.SharedFolder', *args], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout.splitlines()

    def download(self, *files):
        d = Path(tempfile.mkdtemp(dir=self.root, prefix='download_'))
        for f in files:
            (d / f).parent.mkdir(parents=True, exist_ok=True)
            (d / f).write_text(f)
        return d

    def old_mod(self, name, on=True, order=0, kind='files', files=('romfs/a.bin',)):
        """A mod as an app before title_id installed it"""
        for f in files:
            p = self.home / 'mods' / name / f
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(f)
        (self.home / 'mods' / name / 'mod.json').write_text(OLD % (name, str(on).lower(), order, kind), newline='\n')

    def manifest(self, name): return (self.home / 'mods' / name / 'mod.json').read_text()

    # ---- several games in one folder ----

    def test_a_mod_is_listed_on_and_started_for_the_game_it_was_added_to_only(self):
        nup(self.home / 'Zelda.nup', (ZELDA, 0), (ZELDA, 1))
        nup(self.home / 'Xeno.nup', (XENO, 0))
        mod = self.download('romfs/Msg/id.bin', 'cheats/0123456789ABCDEF.txt')
        both = self.download('romfs/Msg/id.bin')
        out = self.run_all(f'import|{ZELDA}|{mod}|Bahasa', f'list|{ZELDA}', f'start|{ZELDA}', f'list|{XENO}', f'start|{XENO}',
                           f'import|{XENO.lower()}|{both}|Bahasa', f'list|{ZELDA}', f'list|{XENO}', f'start|{ZELDA}', f'start|{XENO}',
                           f'set|{XENO}|Bahasa (2)|false', f'list|{ZELDA}', f'list|{XENO}', f'set|{XENO}|Bahasa|false', f'list|{ZELDA}')
        self.assertEqual(out[:5], ['Bahasa', 'Bahasa=on', 'DM_ROMFS_OVERLAY=Bahasa/romfs cheats=Bahasa/cheats', '', 'null'])
        self.assertEqual(out[5:10], ['Bahasa (2)', 'Bahasa=on', 'Bahasa (2)=on', 'DM_ROMFS_OVERLAY=Bahasa/romfs cheats=Bahasa/cheats', 'DM_ROMFS_OVERLAY=Bahasa (2)/romfs'])
        self.assertEqual(out[10:], ['set', 'Bahasa=on', 'Bahasa (2)=off', 'set', 'Bahasa=on'], "a switch reaches its own game's mods only")
        self.assertIn(f'"title_id": "{ZELDA}"', self.manifest('Bahasa'))
        self.assertIn(f'"title_id": "{XENO}"', self.manifest('Bahasa (2)'))

    def test_an_old_mod_beside_several_games_is_none_of_theirs_until_mod_manager_gives_it_one(self):
        nup(self.home / 'Zelda.nup', (ZELDA, 0))
        nup(self.home / 'Xeno.nup', (XENO, 0))
        self.old_mod('Old', files=('romfs/a.bin', 'cheats/b.txt', 'aoc/2/romfs/c.bin', 'sdcard/d/e.bin'))
        self.old_mod('Code', order=1, kind='code', files=('exefs/main', 'romfs/a.bin'))
        before = self.manifest('Old')
        out = self.run_all(*(f'{c}|{t}' for t in (ZELDA, XENO) for c in ('list', 'start', 'build')), f'strays|{ZELDA},{XENO}', f'strays|{ZELDA}')
        self.assertEqual(out, ['', 'null', 'false'] * 2 + ['Old=null Code=null'] * 2, 'no game lists or starts it, Mod Manager has it')
        self.assertEqual(self.manifest('Old'), before, 'looking at it writes nothing')
        out = self.run_all(f'game|{ZELDA.lower()}|Old', f'list|{ZELDA}', f'start|{ZELDA}', f'list|{XENO}', f'start|{XENO}', f'strays|{ZELDA},{XENO}')
        self.assertEqual(out[1:], ['Old=on', 'DM_ROMFS_OVERLAY=Old/romfs cheats=Old/cheats DM_AOC_OVERLAY_2=Old/aoc/2/romfs DM_SDCARD_OVERLAY=Old/sdcard', '', 'null', 'Code=null'])
        self.assertIn(f'"title_id": "{ZELDA}"', self.manifest('Old'))
        self.assertTrue((self.home / 'mods/Old/romfs/a.bin').is_file(), 'the folder stays where it is')

    # ---- a code mod without a game, whose build with mods may be there: the game must not start without it on the save made with it (#514) ----

    def code_mod_of_one_game(self):
        """Zelda alone in its folder with a code mod of before title_id, beside a files mod and one that is off: the id of its build with mods"""
        nup(self.home / 'Zelda.nup', (ZELDA, 0))
        self.old_mod('Files')
        self.old_mod('Code', order=4, kind='code', files=('exefs/main', 'romfs/a.bin'))
        self.old_mod('Off', on=False, order=7, kind='code', files=('exefs/main',))
        return self.run_all(f'variant|{ZELDA}')[0]

    def test_a_code_mod_stays_the_game_s_that_was_built_with_it(self):
        built = self.code_mod_of_one_game()
        self.assertRegex(built, f'^{ZELDA}-mod-')
        before = self.manifest('Code')
        self.assertEqual(self.run_all(f'claim|{ZELDA}|{built}', f'unclaimed|{ZELDA}'), ['', '0'])
        self.assertEqual(self.manifest('Code'), before, 'one game in the folder: as before, nothing is written')
        nup(self.home / 'Xeno.nup', (XENO, 0))
        # the other game starts first: it neither takes the mod nor is it asked about it
        out = self.run_all(f'claim|{XENO}|{built}', f'unclaimed|{XENO}', f'list|{XENO}', f'claim|{ZELDA}|{built}', f'unclaimed|{ZELDA}', f'variant|{ZELDA}', f'build|{ZELDA}')
        self.assertEqual(out, ['', '0', '', '', '0', built, 'true'])
        self.assertEqual(self.manifest('Code'), before.replace('"kind": "code"\n', f'"kind": "code",\n  "title_id": "{ZELDA}"\n'), 'the game is written, the switch and the place stay')
        self.assertNotIn('title_id', self.manifest('Files') + self.manifest('Off'), 'only the mods the build was made from')

    def test_a_code_mod_without_a_build_stops_every_game_until_one_is_chosen(self):
        self.code_mod_of_one_game()
        nup(self.home / 'Xeno.nup', (XENO, 0))
        before = self.manifest('Code')
        out = self.run_all(f'claim|{ZELDA}', f'claim|{XENO}', f'unclaimed|{ZELDA}', f'unclaimed|{XENO}')
        self.assertEqual(out, ['Code', 'Code', '1', '1'])
        self.assertEqual(self.manifest('Code'), before)
        out = self.run_all(f'game|{ZELDA}|Code', f'claim|{ZELDA}', f'claim|{XENO}', f'build|{ZELDA}', f'build|{XENO}')
        self.assertEqual(out, ['game', '', '', 'true', 'false'])

    def test_a_code_mod_two_games_were_built_with_is_asked_about(self):
        """Before title_id every game of the folder started with the mod, so each may have a build with it: whose save is the mod's, only the player knows"""
        zelda = self.code_mod_of_one_game()
        nup(self.home / 'Xeno.nup', (XENO, 0))
        out = self.run_all(f'claim|{ZELDA}|{zelda},{zelda.replace(ZELDA, XENO)}', f'claim|{XENO}|{zelda},{zelda.replace(ZELDA, XENO)}')
        self.assertEqual(out, ['Code', 'Code'])

    # ---- a game of the folder that is not built yet ----

    def test_the_mods_of_a_game_without_a_build_are_no_strays(self):
        nup(self.home / 'Zelda.nup', (ZELDA, 0), (f'{int(ZELDA, 16) + 0x1001:016X}', 2))
        nup(self.home / 'Xeno.nup', (XENO, 0))
        mod = self.download('romfs/a.bin')
        out = self.run_all(f'import|{XENO}|{mod}|Mod', f'strays|{ZELDA}', f'games|{ZELDA}', f'strays|{ZELDA},{XENO}')
        self.assertEqual(out[1:], [f'Mod={XENO}', f'{XENO} {ZELDA} 01007EF00011F001', ''], 'its file says it is there')
        manager = (JAVA / 'ui/ModManager.java').read_text(encoding='utf-8')
        read = manager[manager.index('private static Found read(Context c) {'):]
        read = read[:read.index('\n    }\n')]
        self.assertIn('ModRuntime.games(h.getKey())', read, 'the games of the files in the folder')
        self.assertIn('if (!e.built) { unbuilt.add(e); continue; }', read, "and the list's without a build")
        self.assertIn('if (!s.waits) r.view.addView(choose', manager, 'no other game is offered for a mod that has its own')

    def test_a_mod_takes_the_builds_of_its_own_game_with_it(self):
        """Mod Manager deletes a mod of a game without a page from another game's section (askDelete), and moves one between games: the builds with mods to
        look through are the mod's own game's (sweepVariants, test_mod_hardening)"""
        section = (JAVA / 'settings/ModsSection.java').read_text(encoding='utf-8')
        delete = section[section.index('private void startDelete('):section.index('"peanuts-mod-delete"')]
        self.assertIn('owner = m.titleId;', delete)
        self.assertIn('if (code && owner != null && !owner.equalsIgnoreCase(id)) sweepVariants(app, owner, gameHome);', delete)
        self.assertLess(delete.index('ModStore.remove('), delete.index('sweepVariants('))
        manager = (JAVA / 'ui/ModManager.java').read_text(encoding='utf-8')
        give = manager[manager.index('private static void give('):manager.index('"peanuts-mod-game"')]
        self.assertIn('String was = m.titleId;', give)
        self.assertIn('if (m.hasCode() && ModsSection.building(was)) {', give, 'not while the game it leaves is built with it')
        self.assertLess(give.index('ModStore.setGame('), give.index('if (m.hasCode() && was != null) ModsSection.sweepVariants(app, was, e.home);'))

    def test_a_mod_moves_to_another_game_of_the_folder_as_it_was(self):
        nup(self.home / 'Zelda.nup', (ZELDA, 0))
        nup(self.home / 'Xeno.nup', (XENO, 0))
        a, b, c = (self.download(f'romfs/{n}.bin') for n in 'abc')
        out = self.run_all(f'import|{ZELDA}|{a}|A', f'import|{XENO}|{b}|B', f'import|{XENO}|{c}|C', f'set|{ZELDA}|A|false', f'game|{XENO}|A', f'list|{ZELDA}', f'list|{XENO}',
                           f'strays|{ZELDA},{XENO}', f'strays|{ZELDA}')
        self.assertEqual(out[3:], ['set', 'game', '', 'B=on C=on A=off', '', f'B={XENO} C={XENO} A={XENO}'], 'off as it was, after the mods the game has; a game the app does not know: its mods are strays')

    def test_a_direct_game_beside_a_nup_is_another_game(self):
        nup(self.home / 'Zelda.nup', (ZELDA, 0))
        (self.home / 'direct').mkdir()
        (self.home / 'direct/nsp-direct.tsv').write_text(f'format\t1\ntitle_id\t{XENO}\nbase\t/x.nsp\n')
        self.old_mod('Old')
        self.assertEqual(self.run_all(f'list|{ZELDA}', f'list|{XENO}', f'strays|{ZELDA},{XENO}'), ['', '', 'Old=null'])

    # ---- one game in its folder: as before ----

    def test_a_folder_of_one_game_is_as_before(self):
        nup(self.home / 'Zelda.nup', (ZELDA, 0), (ZELDA[:-4] + 'F002', 2))
        self.old_mod('Old')
        self.old_mod('Off', on=False, order=1)
        before = self.manifest('Old')
        out = self.run_all(f'list|{ZELDA}', f'start|{ZELDA}', f'strays|{ZELDA}')
        self.assertEqual(out, ['Old=on Off=off', 'DM_ROMFS_OVERLAY=Old/romfs', ''])
        self.assertEqual(self.manifest('Old'), before)
        # a second version of the game, its DLC in a file of its own, a Mac's "._" file, a file still being copied: no other game
        nup(self.home / 'Zelda 1.6.nup', (ZELDA, 0), (ZELDA, 1))
        nup(self.home / 'Zelda DLC.nup', (f'{int(ZELDA, 16) + 0x1001:016X}', 2))
        (self.home / '._Zelda.nup').write_bytes(bytes(200))
        (self.home / 'Copying.nup').write_bytes(b'NUP\x01' + bytes(200))
        new = self.download('romfs/b.bin')
        out = self.run_all(f'list|{ZELDA}', f'import|{ZELDA}|{new}|New', f'list|{ZELDA}', f'start|{ZELDA}', f'order|{ZELDA}|New|Old|Off', f'start|{ZELDA}', f'set|{ZELDA}|Old|false', f'start|{ZELDA}')
        self.assertEqual(out, ['Old=on Off=off', 'New', 'Old=on Off=off New=on', 'DM_ROMFS_OVERLAY=Old/romfs:New/romfs', 'order', 'DM_ROMFS_OVERLAY=New/romfs:Old/romfs', 'set', 'DM_ROMFS_OVERLAY=New/romfs'])

    def test_a_dump_folder_has_its_own_mods(self):
        (self.home / 'base/exefs').mkdir(parents=True)
        self.old_mod('Old')
        self.assertEqual(self.run_all(f'list|{ZELDA}', f'start|{ZELDA}'), ['Old=on', 'DM_ROMFS_OVERLAY=Old/romfs'])

    def test_the_other_programs_of_a_game_start_with_its_mods(self):
        r = subprocess.run(['java', '-cp', str(self.classes), 'dev.peanuts.mods.SharedFolder', *(f'same|{a}|{b}' for a, b in (
            ('01005EA01C0FC000', '01005EA01C0FC001'), ('01005EA01C0FC001', '01005EA01C0FC000'),   # program 1 of a game, either way
            ('010015100B514000', '040015100B514001'),                                             # a Switch 2 Edition's program
            ('0100D0E00E51E001', '0100D0E00E51E003'),                                             # two games of a collection's .nup
            (ZELDA, XENO), (ZELDA.lower(), ZELDA)))], capture_output=True, text=True, check=True)
        self.assertEqual(r.stdout.split(), ['true', 'true', 'true', 'false', 'false', 'true'])


if __name__ == '__main__':
    unittest.main()
