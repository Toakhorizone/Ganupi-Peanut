"""Settings › Library › Build folder › Move (GanupiMove): the whole Ganupi folder goes along, not only new builds. The file side on the JVM
(android/app/src/jvmtest's MoveFilesJvmTest; skipped without a JDK): a game is whole in one of the two places whatever stops the move, and a second run goes
on from there. Against the sources: what a move takes, the order that keeps it safe, and the places that ask for it."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SRC = REPO / 'android/app/src/main/java/dev'
A = SRC / 'nxnative/android'


def read(rel):
    return (SRC / rel).read_text(encoding='utf-8')


@unittest.skipUnless(shutil.which('javac') and shutil.which('java'), 'no JDK')
class Jvm(unittest.TestCase):
    def test_jvm(self):
        with tempfile.TemporaryDirectory(prefix='ganupimove_') as t:
            subprocess.run(['javac', '-encoding', 'UTF-8', '-Xlint:all', '-Werror', '-d', t, str(A / 'MoveFiles.java'),
                            str(REPO / 'android/app/src/jvmtest/java/dev/nxnative/android/MoveFilesJvmTest.java')], check=True)
            r = subprocess.run(['java', '-cp', t, 'dev.nxnative.android.MoveFilesJvmTest', str(Path(t) / 'files')], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertRegex(r.stdout, r'^ok \d+')


class Move(unittest.TestCase):
    move = read('nxnative/android/GanupiMove.java')

    def test_everything_goes(self):
        files = self.move.split('private static void files(', 1)[1]
        for what in ('MoveFiles.move(g, dst, stage', 'Game.relocate(c, one);', 'home(c, p, bar, stop, stage, r);', 'follow(c, p);'):
            self.assertIn(what, files)
        self.assertIn('DefaultSaves.follow(a, from, there(p, new File(from)).getPath()', self.move, 'the saves go last, copied and compared as Saves folder does')
        self.assertIn('SavesFolder.moveOut(from, to)', self.move, 'then the old ones that are the same go')
        for name in ('GanupiHome.DRIVERS', 'GanupiHome.FILE', 'others(c, p.home)'):
            self.assertIn(name, self.move.split('private static void home(', 1)[1])

    def test_nothing_runs_meanwhile(self):
        self.assertIn('static boolean busy(Context c) { return GanupiMove.running || active(c); }', read('nxnative/android/BuildFolders.java'))
        self.assertIn('if (BuildFolders.active(c)) throw new IOException("a game or a build started meanwhile");', self.move, 'asked again before an old copy is deleted')
        home = read('nxnative/android/GanupiHome.java')
        self.assertIn('!GanupiMove.resume(a)', home, 'a move that runs or was cut off: nothing else is set up in the folder')
        self.assertIn('synchronized (GanupiHome.class) { n = BuildFolders.gather', home)

    def test_the_new_place_is_kept(self):
        self.assertIn('dev.peanuts.PeanutsPrefs.ganupiDir(c)', read('nxnative/android/GanupiHome.java').split('public static File home(Context c) {', 1)[1][:200])

    def test_free_space_before_the_first_build(self):
        check = (REPO / 'android/app/src/ondevice/java/dev/nxnative/android/DumpCheck.java').read_text(encoding='utf-8')
        self.assertIn('File probe = MoveFiles.existing(r.work);', check, "a game's first build: its folder in built is not made yet, and StatFs throws for a path that is not there")

    def test_where_it_is_asked(self):
        ui = read('peanuts/ui/LibraryFolders.java')
        self.assertEqual(ui.count('GanupiMove.ask('), 3, 'Move, another build folder, Make default')
        self.assertIn('b.setNegativeButton("Move"', ui)
        self.assertIn('"Only new builds"', self.move)


if __name__ == '__main__':
    unittest.main()
