"""Home while the game folders are read, against the sources: a ring and the words beside the date, never a line over the games (it pushed the covers down
while it showed and let them jump up after it)."""
import unittest
from pathlib import Path

UI = Path(__file__).resolve().parents[2] / 'android/app/src/main/java/dev/peanuts/ui'


class HomeScanMark(unittest.TestCase):
    def setUp(self):
        self.lib = (UI / 'Library.java').read_text(encoding='utf-8')

    def part(self, start, end):
        i = self.lib.index(start)
        return self.lib[i:self.lib.index(end, i)]

    def test_it_sits_in_the_clocks_row(self):
        clock = self.part('private static void clock(FrameLayout frame, View bar)', 'private static final String SCAN_TAG')
        self.assertLess(clock.index('box.addView(date'), clock.index('box.addView(scanMark(c)'), 'after the date')
        self.assertIn('current.showScan(frame)', clock, 'a scan that began before the clock was there')

    def test_it_loads_and_stays_small(self):
        mark = self.part('private static View scanMark(Context c)', 'private void showScan(')
        self.assertIn('ring.setIndeterminate(true)', mark)
        self.assertIn('HomeBar.labels(c) ? View.VISIBLE : View.GONE', mark, 'a narrow screen: the ring alone')

    def test_it_follows_every_drawing(self):
        render = self.part('    private void render() {', '        SetupPage.leave(box);')
        self.assertIn('showScan(frame());', render)
        self.assertIn('withEndAction(() -> m.setVisibility(View.GONE))', self.part('private void showScan(', 'MainActivity.buildHome'), 'no ring turns unseen')

    def test_no_line_over_the_games(self):
        render = self.part('    private void render() {', 'Motion.fadeIn(note)')
        self.assertNotIn('Looking in', render)
        self.assertEqual(self.lib.count('"Looking in "'), 1)


if __name__ == '__main__':
    unittest.main()
