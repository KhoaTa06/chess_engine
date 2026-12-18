# Chess Engine

A standard chess engine that lets a person play against the computer.

## Original project plan

The plan below records the original milestones. The current build also includes the UCI interface and test suite described below.

### Initial decisions

- **Language:** C++20, chosen for native performance and broad compiler support.
- **Build system:** CMake, with no third-party runtime dependencies planned.
- **Rules:** Standard chess only.
- **First way to play:** A terminal interface. A player can choose a side, enter moves in coordinate notation (for example, `e2e4`), and receive the engine's reply.
- **Later interoperability:** Add the Universal Chess Interface (UCI) so the engine can be used with existing chess GUI applications.
- **Board representation:** A 64-square array for the first correct, understandable implementation, with explicit state for side to move, castling rights, and en-passant target. Keep move application copy-based initially; optimize representation only if profiling calls for it.

### Implementation phases

1. **Complete** — CMake executable, source/include layout, compiler warnings, and repeatable build.
2. **Implemented baseline** — Legal standard moves, special moves, checkmate/stalemate, repetition, and fifty-move draw handling. Rule validation is currently deferred.
3. **Deferred** — Tests and perft checks were removed at the user's request. Add them again only if desired.
4. **Playable baseline** — Human-versus-engine terminal game works. Side selection and a few usability improvements remain.
5. **Search baseline complete** — Iterative deepening, quiescence search, move ordering with killer/history heuristics, a Zobrist-hash transposition table, and per-move depth/time limits are implemented.
6. **Evaluation improved; tuning remains** — Handcrafted piece-square bonuses and basic king-safety terms supplement material. Their weights are preliminary and should be tuned against positions and games.
7. **Later: UCI** — Add the Universal Chess Interface so chess GUI applications can use the engine.

### Search approach

The search uses **negamax with alpha-beta pruning**. Iterative deepening supplies a usable best move while time remains. Quiescence search extends unstable capture sequences, move ordering helps alpha-beta cut off earlier, and a transposition table avoids re-searching repeated positions. The evaluator combines material, piece-square bonuses, and basic king safety. See [strategies.md](strategies.md) for explanations and benefits of each core method.

### Scope and priorities

The priorities are legal chess, a complete human-versus-engine game, and a search that can be improved in measurable steps. Chess variants, networking, opening books, and neural-network evaluation are outside the initial scope.

## Current implementation

- Legal move generation covers standard moves, castling, en passant, and all four promotions. The engine recognizes checkmate and stalemate.
- The terminal game lets a human play White against the engine as Black. Enter coordinate moves such as `e2e4` or promotion moves such as `e7e8q`; type `quit` to leave.
- The engine uses iterative-deepening negamax with alpha-beta pruning, quiescence search, TT/capture/promotion/killer/history move ordering, and a Zobrist-keyed transposition table. Evaluation includes material, piece-square bonuses, and simple king-safety terms.
- Search limits are set at launch with `--depth N` (default 8) and `--time-ms N` (default 1000 per engine move). Completed depth, node count, elapsed time, score, and principal variation are printed before the engine move.
- The game detects the fifty-move condition and threefold repetitions.
- Each game is checkpointed in `games/GAME_NUMBER-YYYY-MM-DD-game.txt` as PGN with SAN moves, result tags, and the engine's depth/score/principal variation comments. The next game that day uses the next available number.
- A normal result is recorded for checkmate or draw. On `quit`, end-of-input, or Ctrl+C, the latest accepted moves are saved and the interrupted game is recorded as an engine win (`0-1`). The game file is replaced from a temporary checkpoint after each accepted ply, so an abrupt process termination retains the previous checkpoint. A hard kill during the short checkpoint replacement itself cannot be handled by the program.
- `games/GAME_NUMBER-YYYY-MM-DD-analysis.csv` stores one row per completed search depth, including engine move number, depth, cumulative nodes, elapsed milliseconds, centipawn score, and principal variation. Graph depth against nodes/time or score for a presentation.

## Build and run

In PowerShell on this machine, CMake, Ninja, and GCC are installed but not on `PATH`. Configure and build with their installed paths:

```powershell
$cmakeExe = 'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ninjaExe = 'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'
$compilerExe = 'C:\msys64\ucrt64\bin\g++.exe'

& $cmakeExe -S . -B build -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninjaExe" "-DCMAKE_CXX_COMPILER=$compilerExe"
if ($LASTEXITCODE -ne 0) { throw 'CMake configure failed' }

& $cmakeExe --build build
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

.\build\chess_engine.exe
```

Choose limits at launch, for example:

```powershell
.\build\chess_engine.exe --depth 10 --time-ms 2000
```

If CMake is already on `PATH`, the build steps reduce to `cmake -S . -B build` and `cmake --build build`. You play White; enter moves in coordinate notation such as `e2e4`, or `e7e8q` to promote a pawn. Type `quit` to exit.

## Graphical board and UCI

The build produces two programs. `chess_engine` runs the terminal game. `chess_engine_uci` runs the same Ghoul search through the Universal Chess Interface. Both use Ghoul’s material evaluation, move generation, move ordering, and transposition table.

Install the optional Python packages to use the Pygame board or run matches. From this folder in PowerShell:

```powershell
python -m pip install -r requirements.txt
python chess_gui.py --engine .\build\chess_engine_uci.exe
```

Click a piece and its destination to move. **Analyze** shows Ghoul’s suggested move and its score from White’s perspective. **Engine move** plays the suggestion. The board also supports undo, reset, move history, and flipping. Use `--depth` and `--time-ms` to adjust the analysis limits. Other UCI-compatible chess applications can launch the same executable directly.

## Position inspection and testing

```powershell
.\build\chess_engine_uci.exe status --moves e2e4 e7e5
.\build\chess_engine_uci.exe perft 3 --divide
ctest --test-dir build --output-on-failure
```

`status` prints the resulting FEN, game result, check status, legal moves, and algebraic notation. `perft` counts all legal continuations to a depth. At depth 3 the initial position has 8,902 continuations. Both commands accept `--fen "..."` and a sequence of coordinate moves. Configure CMake with a Python 3 interpreter available to register the automated tests. They use the Python standard library.

## Tactics, benchmarks, and matches

```powershell
python tools/experiments.py tactics --engine build/chess_engine_uci.exe --depth 3 --output results/tactics
python tools/experiments.py bench --engine build/chess_engine_uci.exe --nodes 10000 --output results/bench
python tools/experiments.py matches --engine build/chess_engine_uci.exe --rounds 1 --nodes 1000 --output results/selfplay
```

Each run writes CSV results and a manifest with the settings and file hashes. The tactics suite has nine positions and accepts expected moves in algebraic or coordinate notation. The benchmark uses eight opening positions. For matches, each opening is played with colors reversed. The runner defaults to self-play and accepts `--opponent PATH` for another UCI engine. It saves both games to PGN and records the reason each game ended. Use a fresh output directory for each match.

On Linux or macOS, omit the `.exe` extension. When sharing the folder with Windows, keep a separate build directory for each platform. For example, on Linux:

```sh
cmake -S . -B out/linux -DCMAKE_BUILD_TYPE=Release
cmake --build out/linux
ctest --test-dir out/linux --output-on-failure
python3 chess_gui.py --engine ./out/linux/chess_engine_uci
```
With a multi-configuration CMake generator, use the executable in the selected configuration directory and pass the corresponding configuration to CTest, for example `ctest --test-dir build -C Release`.

The board, experiment tooling, and testing positions were adapted from GraphChess. Its MIT license is included in [licenses/GraphChess-LICENSE](licenses/GraphChess-LICENSE).

## Setup files

`.gitignore` excludes common CMake, compiler, IDE, and operating-system artifacts. `.editorconfig` sets shared text-file conventions. `CMakeLists.txt` establishes the C++20 project settings, compiler warnings, executable, and chess library. [strategies.md](strategies.md) explains the implemented methods and their benefits. Search evaluation and playing strength still need tuning against well-chosen positions and games before any example is presented as a verified tactical insight.
