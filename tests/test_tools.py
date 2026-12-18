import math
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from experiments import normalized_san, read_epd, statistics


class ToolTests(unittest.TestCase):
    def test_score_and_elo(self):
        balanced = statistics(3, 4, 3)
        self.assertEqual(balanced['score'], 0.5)
        self.assertEqual(balanced['elo_difference'], 0)
        self.assertAlmostEqual(balanced['score_se'], math.sqrt(0.025))
        self.assertLess(balanced['elo_ci95_low'], 0)
        self.assertGreater(balanced['elo_ci95_high'], 0)
        self.assertAlmostEqual(statistics(3, 0, 1)['elo_difference'], 400 * math.log10(3))

    def test_endpoint_intervals_remain_uncertain(self):
        winning = statistics(10, 0, 0)
        losing = statistics(0, 0, 10)
        self.assertEqual(winning['elo_difference'], math.inf)
        self.assertEqual(losing['elo_difference'], -math.inf)
        self.assertTrue(math.isfinite(winning['elo_ci95_low']))
        self.assertTrue(math.isfinite(losing['elo_ci95_high']))
        self.assertEqual(winning['ci_method'], 'wilson_endpoint')
        with self.assertRaises(ValueError):
            statistics(0, 0, 0)

    def test_epd_accepts_san_and_uci_notation(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'suite.epd'
            path.write_text('# comment\n7k/8/5KQ1/8/8/8/8/8 w - - bm Qg7# g6g7; id "mate";\n')
            entry = read_epd(path, True)[0]
            self.assertEqual(entry['id'], 'mate')
            self.assertEqual(entry['bm'], ['Qg7#', 'g6g7'])
            self.assertEqual(normalized_san('0-0+'), 'O-O')

if __name__ == '__main__':
    unittest.main()
