# Engine Strategies

This guide describes the methods implemented in the engine, how they work, and why they help. Scores are measured in centipawns (100 cp is approximately one pawn) and are reported from the side-to-move perspective at the root of a search.

## Board representation and legal moves

### 64-square mailbox board

The board is an array of 64 characters. `a1` is index 0, files increase from left to right, and ranks increase by groups of eight. Uppercase pieces are White and lowercase pieces are Black. Position state also stores whose turn it is, castling rights, the en-passant target, the fifty-move counter, and the full-move number.

**Benefit:** The representation is direct and easy to explain. A square index can be converted to a file and rank with remainder and integer division by eight. It is less compact than bitboards, but is a good fit for a small, inspectable class project.

### Pseudo-legal generation followed by king-safety filtering

The move generator first makes moves allowed by each piece's movement pattern. It then applies each candidate and discards it if the moving side's king is attacked. Castling checks the king's starting, crossing, and destination squares. En passant and all four promotion choices are included.

**Benefit:** Piece movement and the rule that a king cannot remain in check are handled as two understandable steps. Generating only legal moves means the search does not need to reason about illegal replies.

### Copy-based move application

`makeMove` copies a position and changes the copy, including captures, castling rook movement, en passant, promotion, castling rights, clocks, and side to move.

**Benefit:** Search branches cannot accidentally corrupt their parent position. This favors clarity over the speed of make/unmake move systems.

## Search

### Negamax with alpha-beta pruning

Negamax uses the fact that a position that is good for one player is equally bad for the other. Each recursive call searches from the current side's perspective, and the score is negated when control changes. Alpha-beta bounds track the best score already available to each side; once a branch cannot improve the result, the remaining replies are skipped.

**Benefit:** It searches many fewer positions than checking every possible line to the same depth, while returning the same minimax choice for the explored tree.

### Iterative deepening and time limits

The engine searches depth 1, then 2, and continues up to the requested maximum. It keeps the result from the last fully completed depth and stops when its move timer expires. A partially completed iteration is not used as the final answer.

**Benefit:** The engine has a usable move even when a deeper iteration runs out of time. The sequence of completed depths also gives a useful record of how analysis changed as the search looked farther ahead.

### Quiescence search

At the nominal depth limit, the engine continues searching captures and promotions until the position is quieter, with a maximum extension length. When in check, it searches every legal evasion instead of accepting a static score.

**Benefit:** A search is less likely to stop immediately before an obvious exchange and incorrectly evaluate a hanging piece as safe.

### Move ordering, killer moves, and history heuristic

Moves are searched in a promising order: a transposition-table move first, then captures (using a victim/attacker value estimate), promotions, killer moves, and historically successful quiet moves. A quiet move that causes an alpha-beta cutoff is stored as a killer at that search depth and increases its history score.

**Benefit:** Alpha-beta pruning is most effective when strong candidate moves are considered first. Ordering changes search effort, not the legal set of moves.

### Zobrist hashing and transposition table

Zobrist hashing combines deterministic random keys for pieces on squares, side to move, castling rights, en-passant target, and the fifty-move clock. A fixed-size table stores the position hash, searched depth, best move, score, and whether that score is exact or a bound. Mate scores are adjusted when stored so their distance remains correct when reused at another ply.

**Benefit:** Different move orders often reach the same position. Reusing a sufficiently deep result can avoid repeating that work and the saved best move also improves move ordering.

## Position evaluation

### Material count

Pieces use approximate values: pawn 100, knight 320, bishop 330, rook 500, queen 900, and king 20,000. The king's value prevents material accounting from treating it like a capturable trade; legal move generation prevents king captures.

**Benefit:** Material provides a clear baseline for comparing exchanges and promotions.

### Piece-square bonuses

The evaluator adds simple handcrafted positional bonuses: pawn advancement and centralization, knight and bishop centralization, rook activity on the seventh rank, modest queen centralization, and a king preference that changes from shelter in the middlegame to centralization when little non-pawn material remains.

**Benefit:** Two positions with equal material can receive different scores when one has more active or advanced pieces. The rules are transparent enough to discuss and graph, but their weights are preliminary and should be tuned against example positions or games.

### King safety

The evaluator rewards friendly pawns immediately in front of the king and penalizes attacked neighboring squares. In addition, the search itself detects checkmate and searches tactical replies, so a material gain that allows forced mate can be rejected when the mate lies within the explored line.

**Benefit:** The static evaluation reflects basic king shelter, while tree search can recognize concrete threats. A finite-depth engine cannot guarantee finding a mating danger beyond its search horizon; a score should be presented together with its depth and principal variation.

## Search records for analysis

After each engine move, the companion CSV in `games/` records one row per completed iterative-deepening depth: engine move number, depth, cumulative nodes, elapsed milliseconds, score in centipawns, and principal variation in coordinate notation. This can be graphed as depth versus nodes/time, or as depth versus evaluation. The console also prints the final principal variation. Coordinate moves in the PV are easy to replay, though SAN/PGN is more readable for a game score.

The PGN game file stores the moves in SAN and adds the engine's final depth, score, and principal variation as a PGN comment after its move. The records are useful evidence for an analysis, but the search score is an evaluation, not a proof that a move is objectively best.
