"""Run Ghoul tactics, speed benchmarks, and paired UCI matches."""
import argparse
import csv
import hashlib
import json
import math
import re
import subprocess
from contextlib import ExitStack
from pathlib import Path

from uci_client import UCIClient

ROOT = Path(__file__).resolve().parents[1]


def elo(score):
    if score <= 0:
        return -math.inf
    if score >= 1:
        return math.inf
    return 400 * math.log10(score / (1 - score))


def statistics(wins, draws, losses):
    games = wins + draws + losses
    if not games:
        raise ValueError('No finished games')
    score = (wins + draws / 2) / games
    se = math.sqrt(score * (1 - score) / games)
    low, high = max(0, score - 1.96 * se), min(1, score + 1.96 * se)
    method = 'normal_score_approximation'
    if score in (0, 1):
        # The requested normal approximation collapses at endpoints. Use Wilson
        # there so an all-win/all-loss sample does not claim zero uncertainty.
        z2 = 1.96 ** 2
        center = (score + z2 / (2 * games)) / (1 + z2 / games)
        radius = 1.96 * math.sqrt(score * (1 - score) / games + z2 / (4 * games ** 2)) / (1 + z2 / games)
        low, high = max(0, center - radius), min(1, center + radius)
        if score == 0:
            low = 0
        else:
            high = 1
        method = 'wilson_endpoint'
    return dict(games=games, wins=wins, draws=draws, losses=losses, score=score, score_se=se,
                elo_difference=elo(score), elo_ci95_low=elo(low), elo_ci95_high=elo(high), ci_method=method)


def read_epd(path, require_bm=False):
    entries = []
    for line_number, line in enumerate(Path(path).read_text().splitlines(), 1):
        line = line.strip()
        if not line or line.startswith('#'):
            continue
        fields = line.split(None, 4)
        if len(fields) < 4:
            raise ValueError(f'{path}:{line_number}: expected four FEN fields')
        operations = fields[4] if len(fields) > 4 else ''
        identifier = re.search(r'(?:^|;)\s*id\s+"([^"]*)"\s*;', operations)
        best = re.search(r'(?:^|;)\s*bm\s+([^;]+);', operations)
        if require_bm and not best:
            raise ValueError(f'{path}:{line_number}: missing bm operation')
        entries.append({'fen': ' '.join(fields[:4]), 'id': identifier.group(1) if identifier else str(line_number),
                        'bm': best.group(1).split() if best else []})
    if not entries:
        raise ValueError('EPD file is empty')
    return entries


def normalized_san(text):
    return text.replace('0', 'O').rstrip('+#?!')


def expected_moves(engine, entry):
    state = status_with_fen(engine, entry['fen'])
    legal = set(state['legal'].split())
    san = {normalized_san(pair.split(':', 1)[1]): pair.split(':', 1)[0] for pair in state['san'].split()}
    result = set()
    for expected in entry['bm']:
        if expected in legal:
            result.add(expected)
        elif normalized_san(expected) in san:
            result.add(san[normalized_san(expected)])
        else:
            raise ValueError(f"{entry['id']}: bm move is illegal or unrecognized: {expected}")
    return result


def status_with_fen(engine, fen):
    completed = subprocess.run([str(Path(engine).resolve()), 'status', '--fen', fen],
                               check=True, capture_output=True, text=True, timeout=10)
    return {line.partition(' ')[0]: line.partition(' ')[2] for line in completed.stdout.splitlines()}


def limits(args):
    if args.depth:
        return {'depth': args.depth}
    if args.movetime_ms:
        return {'movetime': args.movetime_ms}
    return {'nodes': args.nodes}


def write_csv(path, rows):
    if not rows:
        raise ValueError('No output rows')
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open('w', newline='') as file:
        writer = csv.DictWriter(file, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def provenance(args):
    files = {}
    for key in ('engine', 'suite', 'book', 'opponent'):
        path = getattr(args, key, None)
        if path:
            files[key] = {'path': str(path.resolve()), 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}
    arguments = {k: str(v) if isinstance(v, Path) else v for k, v in vars(args).items() if k != 'run'}
    return {'files': files, 'arguments': arguments}


def tactics(args):
    rows = []
    with UCIClient(args.engine, timeout=args.timeout + (args.movetime_ms or 0) / 1000) as engine:
        for entry in read_epd(args.suite, require_bm=True):
            expected = expected_moves(args.engine, entry)
            result = engine.analyze('fen ' + entry['fen'], **limits(args))
            rows.append({'id': entry['id'], 'expected': ' '.join(sorted(expected)),
                         'solved': int(result['bestmove'] in expected), **result})
    write_csv(args.output / 'tactics.csv', rows)
    return {'positions': len(rows), 'solved': sum(r['solved'] for r in rows),
            'nodes': sum(r['nodes'] for r in rows)}


def bench(args):
    entries = read_epd(args.book)
    rows = []
    with UCIClient(args.engine, timeout=args.timeout + (args.movetime_ms or 0) / 1000) as engine:
        for repeat in range(args.repeats):
            for entry in entries:
                result = engine.analyze('fen ' + entry['fen'], **limits(args))
                rows.append({'id': entry['id'], 'repeat': repeat + 1, **result})
    write_csv(args.output / 'bench.csv', rows)
    nodes = sum(r['nodes'] for r in rows)
    wall = sum(r['wall_ms'] for r in rows)
    return {'runs': len(rows), 'nodes': nodes, 'wall_ms': wall, 'wall_nps': nodes * 1000 / wall}


def matches(args):
    try:
        import chess
        import chess.engine
        import chess.pgn
    except ImportError as error:
        raise ValueError('Matches require python-chess. Install requirements.txt first.') from error

    openings = read_epd(args.book)
    rounds = args.rounds or len(openings)
    if rounds > len(openings):
        raise ValueError('Requested more opening pairs than the book contains')
    limit = chess.engine.Limit(depth=args.depth, nodes=args.nodes if not (args.depth or args.movetime_ms) else None,
                               time=args.movetime_ms / 1000 if args.movetime_ms else None)
    rows = []
    # Use distinct engine processes even for self-play. Each opening is played twice.
    with ExitStack() as stack:
        players = {}
        for name, path in [('Ghoul', args.engine), ('Opponent', args.opponent or args.engine)]:
            players[name] = stack.enter_context(chess.engine.SimpleEngine.popen_uci(str(path.resolve()), timeout=args.timeout))
        pgn = stack.enter_context((args.output / 'games.pgn').open('x', encoding='utf-8'))
        for pair, entry in enumerate(openings[:rounds], 1):
            for white, black in [('Ghoul', 'Opponent'), ('Opponent', 'Ghoul')]:
                board = chess.Board(entry['fen'])
                game = chess.pgn.Game()
                game.setup(board)
                game.headers.update(Event='Ghoul paired match', Round=str(len(rows) + 1), White=white, Black=black)
                node = game
                outcome = board.outcome(claim_draw=True)
                while not outcome and len(board.move_stack) < args.max_plies:
                    engine = players[white if board.turn else black]
                    move = engine.play(board, limit, game=game).move
                    if move not in board.legal_moves:
                        raise ValueError(f'Invalid engine reply {move} in {board.fen()}')
                    node = node.add_variation(move)
                    board.push(move)
                    outcome = board.outcome(claim_draw=True)
                result = outcome.result() if outcome else '1/2-1/2'
                reason = outcome.termination.name if outcome else 'PLY_LIMIT'
                game.headers.update(Result=result, Termination=reason)
                print(game, file=pgn, end='\n\n', flush=True)
                winner = None if result == '1/2-1/2' else white if result == '1-0' else black
                rows.append(dict(pair=pair, opening=entry['id'], white=white, black=black,
                                 result=result, termination=reason, plies=len(board.move_stack), winner=winner))
    write_csv(args.output / 'games.csv', rows)
    return statistics(sum(r['winner'] == 'Ghoul' for r in rows), sum(r['winner'] is None for r in rows),
                      sum(r['winner'] == 'Opponent' for r in rows))


def positive(text):
    value = int(text)
    if value < 1:
        raise argparse.ArgumentTypeError('must be positive')
    return value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='command', required=True)
    for func in (tactics, bench, matches):
        sub = commands.add_parser(func.__name__)
        sub.set_defaults(run=func)
        sub.add_argument('--engine', required=True, type=Path, help='Ghoul UCI executable')
        sub.add_argument('--output', required=True, type=Path)
        sub.add_argument('--timeout', type=positive, default=30, help='Seconds to wait for an engine response beyond its time budget')
        group = sub.add_mutually_exclusive_group()
        group.add_argument('--depth', type=positive)
        group.add_argument('--nodes', type=positive, default=10000)
        group.add_argument('--movetime-ms', type=positive)
        if func is tactics:
            sub.add_argument('--suite', type=Path, default=ROOT / 'data/tactics.epd')
        else:
            sub.add_argument('--book', type=Path, default=ROOT / 'data/openings.epd')
        if func is bench:
            sub.add_argument('--repeats', type=positive, default=3)
        if func is matches:
            sub.add_argument('--opponent', type=Path, help='Second UCI executable (defaults to Ghoul self-play)')
            sub.add_argument('--rounds', type=positive, help='Number of paired openings (default: whole book)')
            sub.add_argument('--max-plies', type=positive, default=600, help='Adjudicate as a draw after this many plies')
    args = parser.parse_args()
    if args.depth and args.depth > 64:
        parser.error('Ghoul supports depths up to 64')
    try:
        manifest = provenance(args)
        args.output.mkdir(parents=True, exist_ok=True)
        summary = args.run(args)
        write_csv(args.output / (args.command + '-summary.csv'), [summary])
        (args.output / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
        print(summary)
    except (ValueError, OSError, RuntimeError, subprocess.SubprocessError, TimeoutError) as error:
        parser.exit(1, str(error) + '\n')


if __name__ == '__main__':
    main()
