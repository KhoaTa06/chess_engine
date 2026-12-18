"""Compare both interfaces with decisions recorded from the original Ghoul."""
import re
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from uci_client import UCIClient

UCI, TERMINAL = sys.argv[1:3]
del sys.argv[1:3]


class Interfaces(unittest.TestCase):
    def test_original_opening_replies(self):
        with UCIClient(UCI) as engine:
            for move, nodes in [('e2e4', 1196), ('d2d4', 1188), ('b1c3', 1142)]:
                reply = engine.analyze('startpos moves ' + move, depth=3)
                self.assertEqual((reply['bestmove'], reply['depth'], reply['nodes'], reply['score']),
                                 ('a7a6', 3, nodes, 0))
                out = subprocess.check_output([TERMINAL, '--depth', '3', '--time-ms', '30000'],
                                              input=move + '\nquit\n', text=True, timeout=10)
                self.assertIn('Engine plays a7a6.', out)
                self.assertRegex(out, rf'Search: depth 3, {nodes} nodes, \d+ ms, score 0 cp')

    def test_original_tactics(self):
        cases = [
            ('7k/8/5KQ1/8/8/8/8/8 w - -', 'g6g7', 'mate', 1, 1, 51),
            ('k7/8/8/2p5/3Q4/8/8/7K b - -', 'c5d4', 'cp', 100, 3, 81),
            ('7k/P7/8/8/8/8/8/K7 w - -', 'a7a8q', 'cp', 900, 3, 246),
        ]
        with UCIClient(UCI) as engine:
            for fen, *expected in cases:
                result = engine.analyze('fen ' + fen, depth=3)
                self.assertEqual([result[k] for k in ('bestmove','score_type','score','depth','nodes')], expected)

    def test_limits_and_stop(self):
        with UCIClient(UCI, timeout=5) as engine:
            self.assertEqual(engine.analyze('startpos', nodes=500)['nodes'], 500)
            self.assertNotEqual(engine.analyze('startpos', movetime=40)['bestmove'], '0000')
            for position in ['startpos', 'fen 7k/8/5KQ1/8/8/8/8/8 w - - 0 1']:
                engine.send('position ' + position)
                engine.send('go infinite')
                engine.ready()
                engine.send('stop')
                engine.until(lambda line: line.startswith('bestmove '))
            engine.send('position startpos')
            engine.send('go wtime 2000 btime 2000 winc 10 binc 10')
            engine.until(lambda line: line.startswith('bestmove '))

    def test_failed_position_is_transactional(self):
        with UCIClient(UCI) as engine:
            engine.send('position startpos moves e2e4')
            engine.send('position startpos moves d2d4 e7e5 e1e8')
            with self.assertRaisesRegex(RuntimeError, 'Illegal move'):
                engine.ready()
            engine.send('go depth 3')
            lines = engine.until(lambda line: line.startswith('bestmove '))
            self.assertTrue(any(re.search(r'nodes 1196\b', line) for line in lines))
            self.assertEqual(lines[-1], 'bestmove a7a6')


if __name__ == '__main__':
    unittest.main()
