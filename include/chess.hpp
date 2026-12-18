#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <stop_token>
#include <vector>

namespace chess {
struct Move {
    int from = 0;
    int to = 0;
    char promotion = 0;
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

struct SearchLimits {
    int maxDepth = 8;
    int moveTimeMs = 1000;
    std::uint64_t maxNodes = 0; // Zero leaves the search uncapped.
    std::stop_token stop{};
};

struct SearchResult {
    Move bestMove{};
    int score = 0; // Centipawns, from the side-to-move perspective at the root.
    int completedDepth = 0;
    std::uint64_t nodes = 0;
    int elapsedMs = 0;
    bool hasMove = false;
    struct Iteration {
        int depth = 0;
        std::uint64_t nodes = 0;
        int elapsedMs = 0;
        int score = 0;
        std::vector<Move> principalVariation;
    };
    std::vector<Iteration> iterations;
    std::vector<Move> principalVariation;
};

SearchResult searchBestMove(const Position& position, SearchLimits limits = {});
} // namespace chess
