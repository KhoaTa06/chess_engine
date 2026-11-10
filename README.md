# Chess Engine

A standard chess engine that lets a person play against the computer. The project has a playable terminal baseline and a dependency-free C++ test suite.

## Project plan

### Initial decisions

- **Language:** C++20, chosen for native performance and broad compiler support.
- **Build system:** CMake, with no third-party runtime dependencies planned.
- **Rules:** Standard chess only.
- **First way to play:** A terminal interface. A player can choose a side, enter moves in coordinate notation (for example, `e2e4`), and receive the engine's reply.
- **Later interoperability:** Add the Universal Chess Interface (UCI) so the engine can be used with existing chess GUI applications.
- **Board representation:** A 64-square array for the first correct, understandable implementation, with explicit state for side to move, castling rights, and en-passant target. Keep move application copy-based initially; optimize representation only if profiling calls for it.

### Implementation phases

1. **Project foundation** — Set up the CMake executable, source/include layout, compiler warnings, and a repeatable build. Keep the first setup portable across Windows, macOS, and Linux.
2. **Chess rules and position state** — Parse and display positions; generate pseudo-legal moves and filter out moves that leave the moving side's king in check. Support captures, castling, en passant, and all promotion choices. Detect check, checkmate, stalemate, repetition, and the fifty-move draw rule.
3. **Rule validation** — Add focused tests for special moves and game-ending conditions, then compare move-generation counts (perft) against known positions at increasing depths. Correctness is a prerequisite for search.
4. **Playable terminal game** — Add human move input, clear error messages, board display, side selection, and a game loop that reports checkmate and draws. This is the first complete human-versus-engine milestone, initially with a simple move choice.
5. **Search and evaluation** — Replace the simple move choice with iterative-deepening negamax using alpha-beta pruning. Start evaluation with material and piece-square tables; add quiescence search for tactical stability, move ordering, and a Zobrist-hash transposition table. Add depth or time controls so users can choose playing strength and response time.
6. **Strength improvements** — Use search measurements and tactical positions to tune move ordering, evaluation, and time management. Consider killer/history heuristics and aspiration windows after the baseline search is reliable.
7. **UCI support** — Implement the UCI command loop and position/move parsing so users can play through a compatible chess GUI. Keep the terminal game available for quick standalone play.

### Search approach

The first serious search will use **negamax with alpha-beta pruning**. Iterative deepening supplies a usable best move while time remains. Quiescence search extends unstable capture sequences, move ordering helps alpha-beta cut off earlier, and a transposition table avoids re-searching repeated positions. The initial evaluator will be handcrafted (material plus piece-square tables); more advanced evaluation can wait until the move generator and baseline search are dependable.

### Scope and priorities

The priorities are legal chess, a complete human-versus-engine game, and a search that can be improved in measurable steps. Chess variants, networking, opening books, and neural-network evaluation are outside the initial scope.

## Current implementation

- Legal move generation covers standard moves, castling, en passant, and all four promotions. The engine recognizes checkmate and stalemate.
- The terminal game lets a human play White against the engine as Black. Enter coordinate moves such as `e2e4` or promotion moves such as `e7e8q`; type `quit` to leave.
- The engine uses material evaluation and a small alpha-beta search. This is a functional baseline; iterative deepening, quiescence search, move ordering, and a transposition table remain planned improvements.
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

If CMake is already on `PATH`, the build steps reduce to `cmake -S . -B build` and `cmake --build build`. You play White; enter moves in coordinate notation such as `e2e4`, or `e7e8q` to promote a pawn. Type `quit` to exit.

## Setup files

`.gitignore` excludes common CMake, compiler, IDE, and operating-system artifacts. `.editorconfig` sets shared text-file conventions. `CMakeLists.txt` establishes the C++20 project settings, compiler warnings, executable, library, and test target. Rule coverage and search strength will grow in the phases above.
