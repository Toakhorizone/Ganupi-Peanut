"""The packer's process after a build: Android keeps ":pack" cached with everything the shader translator allocated (910 MB after Ocarina of Time's 42,848 shaders
on a Lenovo TB323FU), while the game started next is what needs the memory. A starting game ends it (dev/peanuts/build/IdlePacker.java), but only a cached one: a
packer that builds holds a foreground service and must never be ended."""
import re
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
APP = REPO / 'android/app/src/main'


class IdlePacker(unittest.TestCase):
    def setUp(self):
        self.src = (APP / 'java/dev/peanuts/build/IdlePacker.java').read_text(encoding='utf-8')

    def test_only_a_cached_process_is_ended(self):
        guard = self.src.index('if (p.importance < ActivityManager.RunningAppProcessInfo.IMPORTANCE_CACHED) return false;')
        self.assertLess(guard, self.src.index('Process.killProcess(p.pid);'), 'the packer that builds is looked at before anything is ended')
        self.assertEqual(self.src.count('killProcess('), 1)

    def test_only_the_packer(self):
        self.assertIn('String want = c.getPackageName() + ":pack";', self.src)
        self.assertIn('if (!want.equals(p.processName)) continue;', self.src)
        manifest = (REPO / 'android/app/src/ondevice/AndroidManifest.xml').read_text(encoding='utf-8')
        self.assertIn('android:process=":pack"', manifest, 'the name the packer runs under')

    def test_looks_stop(self):
        tries = int(re.search(r'TRIES = (\d+)', self.src).group(1))
        self.assertLessEqual(tries, 5, 'a game must not go on looking for the whole session')
        self.assertIn('if (!end(c) && tries > 1)', self.src)

    def test_a_game_start_asks_for_it(self):
        comp = (APP / 'java/dev/peanuts/Companion.java').read_text(encoding='utf-8')
        self.assertIn('IdlePacker.endSoon(ui, held);', comp)


if __name__ == '__main__':
    unittest.main()
