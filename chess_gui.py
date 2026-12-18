# Displays an interactive chessboard and connects player input to legal moves. With a
# UCI engine attached, the GUI can show the engine's suggested continuation or play its
# chosen move on the displayed board.

"""A small Pygame interface for playing through and visualizing chess positions.

Run with ``python chess_gui.py`` for a playable board, or pass a UCI engine
executable (for example ``python chess_gui.py --engine ./build/chess_engine_uci``) to enable
engine analysis and engine moves.
"""

from __future__ import annotations

import argparse
import sys
import chess
import chess.engine
import pygame


WINDOW_WIDTH = 960
WINDOW_HEIGHT = 720
BOARD_SIZE = 640
SQUARE_SIZE = BOARD_SIZE // 8
BOARD_LEFT = 24
BOARD_TOP = 24
PANEL_LEFT = BOARD_LEFT + BOARD_SIZE + 24
PANEL_WIDTH = WINDOW_WIDTH - PANEL_LEFT - 24

LIGHT_SQUARE = (238, 216, 181)
DARK_SQUARE = (112, 145, 109)
BACKGROUND = (31, 36, 39)
PANEL = (43, 49, 52)
TEXT = (236, 239, 231)
MUTED = (177, 187, 179)
ACCENT = (229, 183, 84)
SELECTED = (240, 207, 75, 105)
LEGAL_DOT = (36, 39, 34, 100)
LAST_MOVE = (235, 205, 78, 95)

PIECE_LABELS = {
    chess.PAWN: "P",
    chess.KNIGHT: "N",
    chess.BISHOP: "B",
    chess.ROOK: "R",
    chess.QUEEN: "Q",
    chess.KING: "K",
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Pygame chess board and UCI engine visualizer")
    parser.add_argument(
        "--engine",
        help="path to a UCI chess engine executable; enables Analyze and Engine move",
    )
    parser.add_argument("--depth", type=int, default=12, help="engine search depth (default: 12)")
    parser.add_argument("--time-ms", type=int, default=1000, help="time per analysis in milliseconds (default: 1000)")
    return parser.parse_args()


def square_rect(square: chess.Square, flipped: bool = False) -> pygame.Rect:
    # Chess ranks start at the bottom; Pygame's y coordinate starts at the top.
    # Flipping reverses both axes so the same mapping works for every drawing.
    file_index = chess.square_file(square)
    rank_index = chess.square_rank(square) if flipped else 7 - chess.square_rank(square)
    if flipped:
        file_index = 7 - file_index
    return pygame.Rect(
        BOARD_LEFT + file_index * SQUARE_SIZE,
        BOARD_TOP + rank_index * SQUARE_SIZE,
        SQUARE_SIZE,
        SQUARE_SIZE,
    )


def draw_button(surface: pygame.Surface, rect: pygame.Rect, label: str, font: pygame.font.Font,
                enabled: bool = True) -> None:
    color = (77, 91, 78) if enabled else (61, 67, 67)
    pygame.draw.rect(surface, color, rect, border_radius=7)
    pygame.draw.rect(surface, (103, 119, 102), rect, width=1, border_radius=7)
    rendered = font.render(label, True, TEXT if enabled else MUTED)
    surface.blit(rendered, rendered.get_rect(center=rect.center))


def main() -> int:
    args = parse_args()
    if args.depth < 1 or args.time_ms < 1:
        print("--depth and --time-ms must be at least 1", file=sys.stderr)
        return 2

    pygame.init()
    pygame.display.set_caption("Chess Engine Visualizer")
    screen = pygame.display.set_mode((WINDOW_WIDTH, WINDOW_HEIGHT))
    clock = pygame.time.Clock()
    font = pygame.font.SysFont("dejavusans", 22)
    small_font = pygame.font.SysFont("dejavusans", 16)
    piece_font = pygame.font.SysFont("dejavusans", 42, bold=True)
    title_font = pygame.font.SysFont("dejavusans", 25, bold=True)

    # python-chess owns the position, turn, legal moves, and move history.
    # Selection and highlights are UI state separate from the chess rules.
    board = chess.Board()
    selected: chess.Square | None = None
    legal_targets: set[chess.Square] = set()
    flipped = False
    engine = None
    engine_error = ""
    engine_status = "No engine connected"
    best_move: chess.Move | None = None
    evaluation = "—"
    move_list_scroll = 0

    if args.engine:
        try:
            # Start the executable and let python-chess handle the UCI protocol.
            engine = chess.engine.SimpleEngine.popen_uci(args.engine)
            engine_status = f"Engine ready · depth {args.depth}"
        except (OSError, chess.engine.EngineError) as error:
            engine_error = str(error)
            engine_status = "Could not start engine"

    panel_rect = pygame.Rect(PANEL_LEFT, 24, PANEL_WIDTH, WINDOW_HEIGHT - 48)
    analyze_button = pygame.Rect(PANEL_LEFT + 16, 500, (PANEL_WIDTH - 40) // 2, 42)
    engine_move_button = pygame.Rect(analyze_button.right + 8, 500, (PANEL_WIDTH - 40) // 2, 42)
    undo_button = pygame.Rect(PANEL_LEFT + 16, 552, (PANEL_WIDTH - 40) // 2, 42)
    reset_button = pygame.Rect(undo_button.right + 8, 552, (PANEL_WIDTH - 40) // 2, 42)

    def run_analysis(play_best: bool = False) -> None:
        # Both engine buttons share this search; one also applies its result.
        nonlocal engine_status, best_move, evaluation, selected, legal_targets
        if engine is None:
            engine_status = "Start with --engine PATH to connect a UCI engine"
            return
        try:
            # This call waits for the search to finish before the UI continues.
            info = engine.analyse(board, chess.engine.Limit(depth=args.depth, time=args.time_ms / 1000))
            # The principal variation (pv) is the engine's preferred continuation.
            best_move = info.get("pv", [None])[0]
            score = info.get("score")
            if score is not None:
                # Normalize to White's perspective and convert centipawns to pawns.
                # Mate scores get their own label instead of a numeric evaluation.
                white_score = score.white().score(mate_score=10000)
                if score.white().is_mate():
                    evaluation = f"Mate in {score.white().mate()}"
                else:
                    evaluation = f"{white_score / 100:+.2f}"
            engine_status = f"Best: {best_move.uci() if best_move else 'none'} · depth {info.get('depth', args.depth)}"
            # A suggestion leaves the displayed board in place. When playing it, check it
            # against this board and discard highlights that belonged to the previous turn.
            if play_best and best_move in board.legal_moves:
                board.push(best_move)
                selected = None
                legal_targets = set()
                best_move = None
                engine_status = "Engine move played"
        except Exception as error:  # Keep UI usable if a UCI engine exits unexpectedly.
            engine_status = f"Engine error: {error}"

    running = True
    while running:
        screen.fill(BACKGROUND)

        # Board and the most recent move.
        for square in chess.SQUARES:
            rect = square_rect(square, flipped)
            file_index, rank_index = chess.square_file(square), chess.square_rank(square)
            light = (file_index + rank_index) % 2 == 1
            pygame.draw.rect(screen, LIGHT_SQUARE if light else DARK_SQUARE, rect)

        if board.move_stack:
            last = board.peek()
            for square in (last.from_square, last.to_square):
                overlay = pygame.Surface((SQUARE_SIZE, SQUARE_SIZE), pygame.SRCALPHA)
                overlay.fill(LAST_MOVE)
                screen.blit(overlay, square_rect(square, flipped).topleft)

        # Transparent overlays preserve the square colors beneath highlights.
        # Rings mark captures; dots mark moves to empty squares.
        for target in legal_targets:
            rect = square_rect(target, flipped)
            overlay = pygame.Surface((SQUARE_SIZE, SQUARE_SIZE), pygame.SRCALPHA)
            piece_here = board.piece_at(target)
            if piece_here:
                pygame.draw.circle(overlay, (50, 53, 44, 120), (SQUARE_SIZE // 2, SQUARE_SIZE // 2), SQUARE_SIZE // 2 - 5, 5)
            else:
                pygame.draw.circle(overlay, LEGAL_DOT, (SQUARE_SIZE // 2, SQUARE_SIZE // 2), 10)
            screen.blit(overlay, rect.topleft)

        if selected is not None:
            overlay = pygame.Surface((SQUARE_SIZE, SQUARE_SIZE), pygame.SRCALPHA)
            overlay.fill(SELECTED)
            screen.blit(overlay, square_rect(selected, flipped).topleft)

        # Best-move arrow from the last engine analysis.
        if best_move is not None and best_move in board.legal_moves:
            start = square_rect(best_move.from_square, flipped).center
            end = square_rect(best_move.to_square, flipped).center
            pygame.draw.line(screen, ACCENT, start, end, 8)
            direction = pygame.Vector2(end) - pygame.Vector2(start)
            if direction.length_squared():
                direction.scale_to_length(24)
                tip = pygame.Vector2(end)
                base = tip - direction
                perpendicular = pygame.Vector2(-direction.y, direction.x).normalize() * 12
                pygame.draw.polygon(screen, ACCENT, [tip, base + perpendicular, base - perpendicular])

        # Draw lettered pieces last so they remain visible above the overlays.
        for square, piece in board.piece_map().items():
            rect = square_rect(square, flipped)
            color = (248, 247, 239) if piece.color == chess.WHITE else (37, 43, 45)
            edge = (73, 83, 70) if piece.color == chess.WHITE else (219, 222, 208)
            center = rect.center
            pygame.draw.circle(screen, color, center, 27)
            pygame.draw.circle(screen, edge, center, 27, 2)
            label = piece_font.render(PIECE_LABELS[piece.piece_type], True, edge)
            screen.blit(label, label.get_rect(center=center))

        # Coordinates follow the board orientation.
        for display_file in range(8):
            file_index = 7 - display_file if flipped else display_file
            label = small_font.render(chess.FILE_NAMES[file_index], True, TEXT)
            screen.blit(label, (BOARD_LEFT + display_file * SQUARE_SIZE + SQUARE_SIZE - 18,
                                BOARD_TOP + BOARD_SIZE - 20))
        for display_rank in range(8):
            rank_index = display_rank if flipped else 7 - display_rank
            label = small_font.render(str(rank_index + 1), True, TEXT)
            screen.blit(label, (BOARD_LEFT + 5, BOARD_TOP + display_rank * SQUARE_SIZE + 4))

        # Information panel.
        pygame.draw.rect(screen, PANEL, panel_rect, border_radius=12)
        screen.blit(title_font.render("Chess Visualizer", True, TEXT), (PANEL_LEFT + 16, 42))
        turn = "White to move" if board.turn else "Black to move"
        screen.blit(font.render(turn, True, ACCENT), (PANEL_LEFT + 16, 82))
        if board.is_checkmate():
            status = "Checkmate"
        elif board.is_stalemate():
            status = "Draw · stalemate"
        elif board.is_check():
            status = "Check"
        elif board.is_game_over():
            status = "Game over · draw"
        else:
            status = "Position"
        screen.blit(small_font.render(status, True, MUTED), (PANEL_LEFT + 16, 112))

        screen.blit(small_font.render("ENGINE", True, MUTED), (PANEL_LEFT + 16, 145))
        for i, line in enumerate(engine_status.splitlines() or [engine_status]):
            screen.blit(small_font.render(line[:36], True, TEXT), (PANEL_LEFT + 16, 168 + i * 20))
        if engine_error:
            screen.blit(small_font.render(engine_error[:38], True, (230, 139, 125)), (PANEL_LEFT + 16, 190))
        screen.blit(small_font.render("Evaluation (White)", True, MUTED), (PANEL_LEFT + 16, 220))
        screen.blit(font.render(evaluation, True, TEXT), (PANEL_LEFT + 16, 243))

        screen.blit(small_font.render("MOVE HISTORY", True, MUTED), (PANEL_LEFT + 16, 286))
        history: list[str] = []
        # SAN notation depends on the position before each move (e.g. checks or
        # ambiguous knight moves), so replay on a copy without changing the board.
        replay = board.root()
        for move in board.move_stack:
            history.append(replay.san(move))
            replay.push(move)
        visible_rows = 9
        # Each history row contains two plies: one White move and one Black move.
        first_ply = move_list_scroll * 2
        for row in range(visible_rows):
            move_number = first_ply // 2 + row + 1
            white_index = (move_number - 1) * 2
            black_index = white_index + 1
            if white_index >= len(history):
                break
            y = 312 + row * 20
            screen.blit(small_font.render(f"{move_number}.", True, MUTED), (PANEL_LEFT + 16, y))
            screen.blit(small_font.render(history[white_index], True, TEXT), (PANEL_LEFT + 54, y))
            if black_index < len(history):
                screen.blit(small_font.render(history[black_index], True, TEXT), (PANEL_LEFT + 126, y))

        draw_button(screen, analyze_button, "Analyze", small_font, engine is not None)
        draw_button(screen, engine_move_button, "Engine move", small_font, engine is not None)
        draw_button(screen, undo_button, "Undo", small_font, bool(board.move_stack))
        draw_button(screen, reset_button, "Reset", small_font)
        screen.blit(small_font.render("Click pieces and squares to move", True, MUTED),
                    (PANEL_LEFT + 16, 612))
        screen.blit(small_font.render("F: flip board   ↑/↓: history", True, MUTED),
                    (PANEL_LEFT + 16, 636))
        screen.blit(small_font.render("U: undo   R: reset", True, MUTED),
                    (PANEL_LEFT + 16, 660))

        pygame.display.flip()

        # Process window events, keyboard shortcuts, and clicks once per frame.
        for event in pygame.event.get():
            if event.type == pygame.QUIT:
                running = False
            elif event.type == pygame.KEYDOWN:
                if event.key == pygame.K_ESCAPE:
                    running = False
                elif event.key == pygame.K_f:
                    flipped = not flipped
                elif event.key == pygame.K_r:
                    board.reset()
                    selected = None
                    legal_targets = set()
                    best_move = None
                    evaluation = "—"
                elif event.key == pygame.K_u and board.move_stack:
                    board.pop()
                    selected = None
                    legal_targets = set()
                    best_move = None
                elif event.key == pygame.K_UP:
                    move_list_scroll = max(0, move_list_scroll - 1)
                elif event.key == pygame.K_DOWN:
                    max_scroll = max(0, (len(board.move_stack) // 2) - visible_rows + 1)
                    move_list_scroll = min(max_scroll, move_list_scroll + 1)
            elif event.type == pygame.MOUSEBUTTONDOWN and event.button == 1:
                position = event.pos
                if analyze_button.collidepoint(position):
                    run_analysis()
                elif engine_move_button.collidepoint(position):
                    run_analysis(play_best=True)
                elif undo_button.collidepoint(position) and board.move_stack:
                    board.pop()
                    selected = None
                    legal_targets = set()
                    best_move = None
                elif reset_button.collidepoint(position):
                    board.reset()
                    selected = None
                    legal_targets = set()
                    best_move = None
                    evaluation = "—"
                elif (BOARD_LEFT <= position[0] < BOARD_LEFT + BOARD_SIZE and
                      BOARD_TOP <= position[1] < BOARD_TOP + BOARD_SIZE):
                    # Invert the drawing coordinates to find the clicked square.
                    display_file = (position[0] - BOARD_LEFT) // SQUARE_SIZE
                    display_rank = (position[1] - BOARD_TOP) // SQUARE_SIZE
                    file_index = 7 - display_file if flipped else display_file
                    rank_index = display_rank if flipped else 7 - display_rank
                    square = chess.square(file_index, rank_index)
                    if selected is not None:
                        # A second click proposes a move from the selected square.
                        move = chess.Move(selected, square)
                        piece = board.piece_at(selected)
                        # Promotion defaults to a queen; there is no choice dialog.
                        if piece and piece.piece_type == chess.PAWN and chess.square_rank(square) in (0, 7):
                            move = chess.Move(selected, square, promotion=chess.QUEEN)
                        if move in board.legal_moves:
                            # Validate first: push() updates the board but does not
                            # itself reject illegal moves. It also records undo history.
                            board.push(move)
                            selected = None
                            legal_targets = set()
                            best_move = None
                            engine_status = "Position changed · analyze to inspect"
                        elif board.piece_at(square) and board.piece_at(square).color == board.turn:
                            # Clicking another friendly piece changes the selection.
                            selected = square
                            legal_targets = {m.to_square for m in board.legal_moves if m.from_square == square}
                        else:
                            selected = None
                            legal_targets = set()
                    elif board.piece_at(square) and board.piece_at(square).color == board.turn:
                        selected = square
                        legal_targets = {m.to_square for m in board.legal_moves if m.from_square == square}

        # Cap the frame rate so the idle window does not use a full CPU core.
        clock.tick(60)

    if engine is not None:
        # Close the engine subprocess before releasing Pygame resources.
        engine.quit()
    pygame.quit()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
