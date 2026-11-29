# Game Review: Engine Decisions in Games 2 and 3

Games are taken from the saved PGNs and search CSVs in `games/`. Game 1 is intentionally excluded. The search scores below are from Black (the engine)'s perspective: positive values favor the engine, and 100 centipawns are approximately one pawn. Scores are the engine's estimates, not proofs by themselves.

## Game 3: 42...Bc3! — create a material-winning threat

**Game:** `games/3-2026-11-28-game.txt`  
**Search data:** `games/3-2026-11-28-analysis.csv`, engine move 42  
**Position and played continuation:** `41. Be6 Rg3 42. Ke1 Bc3 43. Bf5 Rxg2 44. Be4 Rxd2`

Black's bishop moved from d4 to c3. This is a quiet move rather than a check, but the bishop on c3 attacks White's rook on d2. Black has created a concrete threat that White must address. In the game, White played `43. Bf5` and left the rook there. Black used the rook to take the g2 pawn, then captured White's rook with `44...Rxd2`; the bishop remained on the board.

At depth 8, the engine recorded a score of **+9.32 pawns** for Black and this principal variation:

```text
42...Bc3 43.Kd1 Bxd2 44.Kxd2 Rg2+ 45.Kd1 Kd4 46.Bf5
```

The line shows the material idea even against a different reply: Black's bishop takes the rook, White's king recaptures the bishop, and Black's rook gives check while the king becomes active. Trading a bishop for a rook wins the exchange for Black. In the actual game, White did not take that line; the engine's next recorded search instead anticipated `43...Rxg2 44.Be4 Rxd2`.

**Why this is a useful presentation move:** It illustrates a move whose point is a threatened follow-up, not an immediate capture or check. In graph terms, `42...Bc3` is the root edge; White's responses create branches, and the principal variation follows one branch far enough to show how the material advantage is obtained. The CSV also shows how the score settled as search depth increased: at depth 1 it was +7.06, and at depth 8 it was +9.32 for Black.

## Game 3: 47...Bd4! — a quiet move with a mating continuation

**Game:** `games/3-2026-11-28-game.txt`  
**Search data:** `games/3-2026-11-28-analysis.csv`, engine move 47  
**Position and played continuation:** `47. Bc8 Bd4 48. Bd7 Rf2#`

Black moved its bishop from c3 to d4. The move is not check, but it sets up the rook's route to f2. At depth 3, the engine returned a score of **+29,997 centipawns**, its mate score, and the principal variation:

```text
47...Bd4 48.Be6 Rf2#
```

The game followed a different White reply: `48. Bd7`. Black still played `48...Rf2#`, checkmate. The recorded line and the game therefore show the same mating idea after two different White replies. The move's point is not an immediate material gain; it is that the bishop move leaves White unable to prevent the rook mate in the engine's searched line.

**Why this is a useful presentation move:** The move looks less forcing than a check, yet the search found a mating continuation three plies from the position: Black's setup move, White's reply, and Black's mate. A small search tree can show `47...Bd4` branching to `48.Be6` (the recorded principal variation) and `48.Bd7` (the actual game), with `...Rf2#` ending both lines.

## Game 2 note

Game 2 ended in a human win (`1-0`). Its saved search scores increasingly favored White late in the game, and the record does not provide as clear a positive engine example as Game 3. It is better used as a discussion of the engine's limitations than presented as evidence of a successful deep tactic.

## Graph-theory framing for these examples

- A node is a chess position; a directed edge is a legal move.
- The played game is one path through the larger search tree.
- The principal variation is the engine's current best path through that tree.
- Search depth counts plies from the current position. The move-47 mate variation has three plies.
- A position can have many candidate replies, so the engine uses evaluation and alpha-beta pruning to focus its search.
- The score and principal variation describe what this engine found at the recorded depth and time limit; they do not establish perfect play beyond that search.
