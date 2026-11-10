# Chess Engine

A standard chess engine that lets a person play against the computer.

## Project plan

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
5. **Search baseline complete** — Iterative deepening, quiescence search, move ordering with killer/history heuristics, a Zobrist-hash transposition table, and per-move depth/time limits are implemented. Material is still the only evaluation feature.
6. **Next: improve evaluation and tune strength** — Add piece-square tables, then measure and tune evaluation and time management; consider aspiration windows.
7. **Later: UCI** — Add the Universal Chess Interface so chess GUI applications can use the engine.

### Search approach

The first serious search will use **negamax with alpha-beta pruning**. Iterative deepening supplies a usable best move while time remains. Quiescence search extends unstable capture sequences, move ordering helps alpha-beta cut off earlier, and a transposition table avoids re-searching repeated positions. The initial evaluator will be handcrafted (material plus piece-square tables); more advanced evaluation can wait until the move generator and baseline search are dependable.

### Scope and priorities

The priorities are legal chess, a complete human-versus-engine game, and a search that can be improved in measurable steps. Chess variants, networking, opening books, and neural-network evaluation are outside the initial scope.

## Current implementation

- Legal move generation covers standard moves, castling, en passant, and all four promotions. The engine recognizes checkmate and stalemate.
- The terminal game lets a human play White against the engine as Black. Enter coordinate moves such as `e2e4` or promotion moves such as `e7e8q`; type `quit` to leave.
- The engine uses iterative-deepening negamax with alpha-beta pruning, quiescence search, TT/capture/promotion/killer/history move ordering, and a Zobrist-keyed transposition table. Material is currently the only evaluation term.
- Search limits are set at launch with `--depth N` (default 8) and `--time-ms N` (default 1000 per engine move). Completed depth, node count, elapsed time, and score are printed before the engine move.
- The game detects the fifty-move condition and threefold repetitions.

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

## Setup files

`.gitignore` excludes common CMake, compiler, IDE, and operating-system artifacts. `.editorconfig` sets shared text-file conventions. `CMakeLists.txt` establishes the C++20 project settings, compiler warnings, executable, and chess library. Rule coverage and search strength will grow in the phases above.
