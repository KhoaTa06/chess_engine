"""Exercise the public diagnostics with the five GraphChess reference suites."""
import subprocess
import sys
import unittest

ENGINE = sys.argv.pop(1)


def run(*args):
    return subprocess.check_output([ENGINE, *args], text=True, timeout=120)


def status(fen, *moves):
    lines = run('status', '--fen', fen, '--moves', *moves)
    return dict(line.partition(' ')[::2] for line in lines.splitlines())


class Rules(unittest.TestCase):
    def test_perft(self):
        cases = [
            ('rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -', [20, 400, 8902, 197281, 4865609]),
            ('r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -', [48, 2039, 97862, 4085603]),
            ('8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -', [14, 191, 2812, 43238, 674624]),
            ('r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1', [6, 264, 9467, 422333]),
            ('rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8', [44, 1486, 62379, 2103487]),
        ]
        for fen, counts in cases:
            for depth, expected in enumerate([1, *counts]):
                with self.subTest(fen=fen, depth=depth):
                    self.assertEqual(run('perft', str(depth), '--fen', fen).splitlines()[0], f'nodes {expected}')

    def test_divide(self):
        lines = run('perft', '3', '--divide').splitlines()
        self.assertEqual(sum(int(line.split(': ')[1]) for line in lines if ': ' in line), 8902)
        self.assertIn('nodes 8902', lines)

    def test_special_moves(self):
        self.assertIn('e1g1:O-O', status('r3k2r/8/8/8/8/8/8/R3K2R w KQkq -')['san'].split())
        self.assertNotIn('e1g1', status('4kr2/8/8/8/8/8/8/R3K2R w KQ -')['legal'].split())
        self.assertNotIn('g5f6', status('7k/8/8/r4pPK/8/8/8/8 w - f6')['legal'].split())
        self.assertIn('e5d6:exd6', status('7k/8/8/3pP3/4K3/8/8/8 w - d6')['san'].split())
        for fen, source, targets in [('k6r/6P1/8/8/8/8/8/K7 w - -', 'g7', ['g8','h8']),
                                     ('k7/8/8/8/8/8/6p1/K6R b - -', 'g2', ['g1','h1'])]:
            moves = status(fen)['legal'].split()
            self.assertTrue(all(source + target + piece in moves for target in targets for piece in 'qrbn'))

    def test_algebraic_notation(self):
        knights = status('4k3/8/8/8/8/8/8/1N2KN2 w - -')['san'].split()
        self.assertIn('b1d2:Nbd2', knights)
        self.assertIn('f1d2:Nfd2', knights)
        self.assertIn('g6g7:Qg7#', status('7k/8/5KQ1/8/8/8/8/8 w - -')['san'].split())

    def test_results(self):
        self.assertEqual(status('7k/6Q1/5K2/8/8/8/8/8 b - - 100 1')['result'], '1-0')
        self.assertEqual(status('7k/5Q2/6K1/8/8/8/8/8 b - -')['result'], '1/2-1/2')
        self.assertEqual(status('7k/8/8/8/8/8/4B3/K7 w - -')['result'], '1/2-1/2')
        self.assertEqual(status('7k/8/8/8/8/8/4R3/K7 w - - 100 1')['result'], '1/2-1/2')
        self.assertIn('result 1/2-1/2', run('status', '--moves', *(['g1f3','g8f6','f3g1','f6g8'] * 2)))


if __name__ == '__main__':
    unittest.main()
