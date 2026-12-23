"""Deleting a game leaves nothing of it in the app's own folders but its saves, its play time and its mods (GameTraces, on the JVM; skipped without a JDK).
The log of a mod's shaders (files/mod_shaders/<title ID>.log) used to stay."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
JAVA = REPO / 'android/app/src/main/java/dev'


class GameTraces(unittest.TestCase):
    @unittest.skipUnless(shutil.which('javac') and shutil.which('java'), 'no JDK')
    def test_jvm(self):
        with tempfile.TemporaryDirectory(prefix='gametraces_') as t:
            subprocess.run(['javac', '-encoding', 'UTF-8', '-Xlint:all', '-Werror', '-d', t, str(JAVA / 'nxnative/android/GameTraces.java'),
                            str(REPO / 'android/app/src/jvmtest/java/dev/nxnative/android/GameTracesJvmTest.java')], check=True)
            r = subprocess.run(['java', '-cp', t, 'dev.nxnative.android.GameTracesJvmTest', str(Path(t) / 'files')], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertRegex(r.stdout, r'^ok \d+')

    def test_the_log_folder_is_the_one_written(self):
        self.assertIn('"mod_shaders/" + titleId', (JAVA / 'peanuts/mods/ModShaders.java').read_text(encoding='utf-8'))
        self.assertIn('"mod_shaders"', (JAVA / 'nxnative/android/GameTraces.java').read_text(encoding='utf-8'))


if __name__ == '__main__':
    unittest.main()
