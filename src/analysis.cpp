#include "analysis.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <unordered_map>

using namespace chess;

Position readPosition(const std::string& fen) {
    std::istringstream input(fen);
    std::vector<std::string> fields;
    for (std::string word; input >> word;) fields.push_back(word);
    if (fields.size() != 4 && fields.size() != 6) throw std::invalid_argument("Expected four or six FEN fields");
    auto position = fromFen(fields.size() == 4 ? fen + " 0 1" : fen);
    if (!position) throw std::invalid_argument("Invalid FEN");
    int ep = position->enPassant;
    if (ep >= 0) {
        bool white = position->whiteToMove;
        if (ep / 8 != (white ? 5 : 2) || position->board[ep] ||
            position->board[ep + (white ? -8 : 8)] != (white ? 'p' : 'P'))
            throw std::invalid_argument("Invalid FEN en passant target");
    }
    return *position;
}

void replayMove(Position& position, const std::string& text) {
    auto move = parseMove(text, legalMoves(position));
    if (!move || moveToString(*move) != text) throw std::invalid_argument("Illegal move: " + text);
    position = makeMove(position, *move);
}

namespace {
std::string repetitionKey(const Position& position) {
    Position key = position;
    if (key.enPassant >= 0) {
        const auto moves = legalMoves(key);
        bool available = std::any_of(moves.begin(), moves.end(), [&](Move m) {
            return m.to == key.enPassant && (m.from % 8 != m.to % 8) &&
                   key.board[m.from] == (key.whiteToMove ? 'P' : 'p');
        });
        if (!available) key.enPassant = -1;
    }
    key.halfmoveClock = 0;
    key.fullmoveNumber = 1;
    return toFen(key);
}

bool deadMaterial(const Position& p) {
    int knights = 0, bishops = 0, colors = 0;
    for (int sq = 0; sq < 64; ++sq) {
        switch (std::toupper(p.board[sq])) {
        case 0: case 'K': break;
        case 'N': ++knights; break;
        case 'B': ++bishops; colors |= 1 << ((sq / 8 + sq % 8) % 2); break;
        default: return false;
        }
    }
    return knights + bishops <= 1 || (knights == 0 && colors != 3);
}

std::string san(const Position& p, Move m, const std::vector<Move>& legal) {
    const char piece = static_cast<char>(std::toupper(p.board[m.from]));
    const std::string coord = moveToString(m);
    std::string result;
    if (piece == 'K' && std::abs(m.to - m.from) == 2) {
        result = m.to > m.from ? "O-O" : "O-O-O";
    } else {
        const bool capture = p.board[m.to] || (piece == 'P' && coord[0] != coord[2]);
        if (piece == 'P') {
            if (capture) result += coord[0];
        } else {
            result += piece;
            bool ambiguous = false, sameFile = false, sameRank = false;
            for (const auto other : legal) {
                if (other.from == m.from || other.to != m.to || p.board[other.from] != p.board[m.from]) continue;
                ambiguous = true;
                sameFile |= other.from % 8 == m.from % 8;
                sameRank |= other.from / 8 == m.from / 8;
            }
            if (ambiguous && (!sameFile || sameRank)) result += coord[0];
            if (sameFile) result += coord[1];
        }
        if (capture) result += 'x';
        result += coord.substr(2, 2);
        if (m.promotion) { result += '='; result += m.promotion; }
    }
    Position next = makeMove(p, m);
    if (inCheck(next, next.whiteToMove)) result += legalMoves(next).empty() ? '#' : '+';
    return result;
}
}

int analysisCommand(int argc, char** argv) {
    std::string command = argv[1];
    bool counting = command == "perft";
    if (!counting && command != "status") throw std::invalid_argument("Expected status or perft");
    int i = 2, depth = 0;
    if (counting) {
        if (i == argc) throw std::invalid_argument("Missing perft depth");
        std::string value = argv[i++];
        auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), depth);
        if (error != std::errc() || end != value.data() + value.size() || depth < 0)
            throw std::invalid_argument("Expected nonnegative depth");
    }
    Position p = initialPosition();
    std::unordered_map<std::string, int> repetitions;
    bool divide = false;
    int repetitionsHere = 1;
    repetitions[repetitionKey(p)] = 1;
    bool replayed = false, customFen = false;
    while (i < argc) {
        std::string option = argv[i++];
        if (option == "--divide" && counting && !divide) {
            divide = true;
        } else if (option == "--fen" && i < argc && !replayed && !customFen) {
            p = readPosition(argv[i++]);
            customFen = true;
            repetitions = {{repetitionKey(p), 1}};
        } else if (option == "--moves" && !replayed) {
            replayed = true;
            while (i < argc && std::string_view(argv[i]).substr(0, 2) != "--") {
                replayMove(p, argv[i++]);
                repetitionsHere = ++repetitions[repetitionKey(p)];
            }
        } else throw std::invalid_argument("Unknown or misplaced option: " + option);
    }
    if (counting) {
        const auto start = std::chrono::steady_clock::now();
        unsigned long long nodes = 0;
        if (divide) {
            if (depth == 0) throw std::invalid_argument("--divide requires depth of at least 1");
            for (auto m : legalMoves(p)) {
                auto count = perft(makeMove(p, m), depth - 1);
                std::cout << moveToString(m) << ": " << count << '\n';
                nodes += count;
            }
        } else nodes = perft(p, depth);
        const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::cout << "nodes " << nodes << "\nseconds " << seconds << "\nnps "
                  << (seconds > 0 ? static_cast<double>(nodes) / seconds : 0) << '\n';
        return 0;
    }
    const auto legal = legalMoves(p);
    const bool checked = inCheck(p, p.whiteToMove);
    std::string result = "ongoing";
    if (legal.empty() && checked) result = p.whiteToMove ? "0-1" : "1-0";
    else if (legal.empty() || repetitionsHere >= 3 || p.halfmoveClock >= 100 || deadMaterial(p)) result = "1/2-1/2";
    std::cout << "fen " << toFen(p) << "\nresult " << result << "\ncheck " << (checked ? "true" : "false") << "\nlegal";
    for (auto m : legal) std::cout << ' ' << moveToString(m);
    std::cout << "\nsan";
    for (auto m : legal) std::cout << ' ' << moveToString(m) << ':' << san(p, m, legal);
    std::cout << '\n';
    return 0;
}
