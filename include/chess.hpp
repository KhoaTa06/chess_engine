#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace chess {
struct Move {
    int from = 0;
    int to = 0;
    char promotion = 0;
    friend bool operator==(const Move&, const Move&) = default;
};

struct Position {
    std::array<char, 64> board{}; // a1 is square 0; uppercase pieces are White
    bool whiteToMove = true;
    int castling = 15; // White king/queen side, Black king/queen side
    int enPassant = -1;
    int halfmoveClock = 0;
    int fullmoveNumber = 1;
};

Position initialPosition();
std::optional<Position> fromFen(const std::string& fen);
std::string toFen(const Position& position);
bool isSquareAttacked(const Position& position, int square, bool byWhite);
bool inCheck(const Position& position, bool white);
std::vector<Move> legalMoves(const Position& position);
Position makeMove(const Position& position, Move move);
std::optional<Move> parseMove(const std::string& text, const std::vector<Move>& legal);
std::string moveToString(Move move);
unsigned long long perft(const Position& position, int depth);
int evaluate(const Position& position);
Move chooseMove(const Position& position, int depth = 2);
} // namespace chess
