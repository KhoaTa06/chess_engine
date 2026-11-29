#include "chess.hpp"

#include <csignal>
#include <cctype>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#ifdef _WIN32
#include <windows.h>
#endif

namespace {
volatile std::sig_atomic_t interrupted = 0;

void handleInterrupt(int) { interrupted = 1; }

struct Ply {
    bool white = true;
    std::string san;
    std::string analysis;
};

std::string dateToday() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d");
    return out.str();
}

void show(const chess::Position& p) {
    for (int rank = 7; rank >= 0; --rank) {
        std::cout << rank + 1 << "  ";
        for (int file = 0; file < 8; ++file) {
            const char piece = p.board[static_cast<std::size_t>(rank * 8 + file)];
            std::cout << (piece ? piece : '.') << ' ';
        }
        std::cout << '\n';
    }
    std::cout << "\n   a b c d e f g h\n\n";
}

std::string san(const chess::Position& before, chess::Move move) {
    const char movingPiece = before.board[static_cast<std::size_t>(move.from)];
    const char type = static_cast<char>(std::toupper(static_cast<unsigned char>(movingPiece)));
    const bool pawn = type == 'P';
    const bool capture = before.board[static_cast<std::size_t>(move.to)] != 0 ||
        (pawn && move.to == before.enPassant);
    std::string text;
    if (type == 'K' && std::abs(move.to - move.from) == 2) {
        text = move.to > move.from ? "O-O" : "O-O-O";
    } else {
        if (!pawn) text += type;
        if (!pawn) {
            const auto legal = chess::legalMoves(before);
            bool anotherSameFile = false;
            bool anotherSameRank = false;
            bool ambiguous = false;
            for (chess::Move alternative : legal) {
                if (alternative.from == move.from || alternative.to != move.to ||
                    before.board[static_cast<std::size_t>(alternative.from)] != movingPiece) continue;
                ambiguous = true;
                if (alternative.from % 8 == move.from % 8) anotherSameFile = true;
                if (alternative.from / 8 == move.from / 8) anotherSameRank = true;
            }
            if (ambiguous) {
                if (!anotherSameFile) text += static_cast<char>('a' + move.from % 8);
                else if (!anotherSameRank) text += static_cast<char>('1' + move.from / 8);
                else {
                    text += static_cast<char>('a' + move.from % 8);
                    text += static_cast<char>('1' + move.from / 8);
                }
            }
        } else if (capture) {
            text += static_cast<char>('a' + move.from % 8);
        }
        if (capture) text += 'x';
        text += static_cast<char>('a' + move.to % 8);
        text += static_cast<char>('1' + move.to / 8);
        if (move.promotion) {
            text += '=';
            text += static_cast<char>(std::toupper(static_cast<unsigned char>(move.promotion)));
        }
    }
    const chess::Position after = chess::makeMove(before, move);
    if (chess::inCheck(after, after.whiteToMove)) {
        text += chess::legalMoves(after).empty() ? '#' : '+';
    }
    return text;
}

std::string quotePgn(std::string value) {
    std::string escaped;
    for (char ch : value) {
        if (ch == '\\' || ch == '"') escaped += '\\';
        if (ch != '\n' && ch != '\r') escaped += ch;
    }
    return escaped;
}

std::string pgn(const std::vector<Ply>& plies, int gameNumber, const std::string& date,
                const std::string& result, const std::string& termination) {
    std::ostringstream out;
    out << "[Event \"Chess Engine Game " << gameNumber << "\"]\n"
        << "[Site \"Local\"]\n"
        << "[Date \"" << date << "\"]\n"
        << "[Round \"" << gameNumber << "\"]\n"
        << "[White \"Human\"]\n"
        << "[Black \"Chess Engine\"]\n"
        << "[Result \"" << result << "\"]\n"
        << "[Termination \"" << quotePgn(termination) << "\"]\n\n";
    bool first = true;
    for (std::size_t i = 0; i < plies.size(); ++i) {
        const Ply& ply = plies[i];
        if (ply.white) {
            if (!first) out << ' ';
            out << (i / 2 + 1) << ". " << ply.san;
            first = false;
        } else {
            out << ' ' << ply.san;
        }
        if (!ply.analysis.empty()) out << " {" << ply.analysis << '}';
    }
    if (!plies.empty()) out << ' ';
    out << result << '\n';
    return out.str();
}

void writeCheckpoint(const std::filesystem::path& path, const std::string& contents) {
    const std::filesystem::path temporary = path.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) throw std::runtime_error("Cannot write game checkpoint: " + temporary.string());
        output << contents;
        output.flush();
        if (!output) throw std::runtime_error("Cannot finish game checkpoint: " + temporary.string());
    }
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        throw std::runtime_error("Cannot replace game checkpoint: " + path.string());
    }
#else
    std::filesystem::rename(temporary, path);
#endif
}

std::string csvCell(const std::string& value) {
    std::string escaped = "\"";
    for (char ch : value) {
        if (ch == '"') escaped += '"';
        escaped += ch;
    }
    return escaped + '"';
}

std::string pvText(const std::vector<chess::Move>& line) {
    std::string text;
    for (chess::Move move : line) {
        if (!text.empty()) text += ' ';
        text += chess::moveToString(move);
    }
    return text;
}

void appendAnalysis(const std::filesystem::path& path, int engineMove,
                    const chess::SearchResult& search) {
    std::ofstream output(path, std::ios::app);
    if (!output) throw std::runtime_error("Cannot append analysis data: " + path.string());
    for (const auto& iteration : search.iterations) {
        output << engineMove << ',' << iteration.depth << ',' << iteration.nodes << ','
               << iteration.elapsedMs << ',' << iteration.score << ','
               << csvCell(pvText(iteration.principalVariation)) << '\n';
    }
    output.flush();
    if (!output) throw std::runtime_error("Cannot finish analysis data: " + path.string());
}

void print(const chess::Position& position) {
    show(position);
}
} // namespace

int main(int argc, char* argv[]) {
    chess::SearchLimits searchLimits;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--help" || option == "-h") {
                std::cout << "Usage: chess_engine [--depth N] [--time-ms N]\n"
                             "  --depth N    Maximum search depth (1-64, default 8)\n"
                             "  --time-ms N  Search time per engine move in milliseconds (default 1000)\n";
                return 0;
            }
            if (option != "--depth" && option != "--time-ms") {
                std::cerr << "Unknown option: " << option << "\nUse --help for usage.\n";
                return 2;
            }
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << option << '\n';
                return 2;
            }
            const int value = std::stoi(argv[++i]);
            if (option == "--depth") {
                if (value < 1 || value > 64) { std::cerr << "Depth must be between 1 and 64.\n"; return 2; }
                searchLimits.maxDepth = value;
            } else {
                if (value < 1 || value > 600000) { std::cerr << "Time must be between 1 and 600000 ms.\n"; return 2; }
                searchLimits.moveTimeMs = value;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Invalid option value: " << error.what() << '\n';
        return 2;
    }

    std::signal(SIGINT, handleInterrupt);
    const std::string date = dateToday();
    const std::filesystem::path gamesDirectory = "games";
    std::filesystem::create_directories(gamesDirectory);
    int gameNumber = 1;
    std::filesystem::path gamePath;
    std::filesystem::path analysisPath;
    do {
        const std::string stem = std::to_string(gameNumber) + '-' + date;
        gamePath = gamesDirectory / (stem + "-game.txt");
        analysisPath = gamesDirectory / (stem + "-analysis.csv");
        ++gameNumber;
    } while (std::filesystem::exists(gamePath));
    --gameNumber;
    {
        std::ofstream analysis(analysisPath, std::ios::trunc);
        if (!analysis) throw std::runtime_error("Cannot create analysis data: " + analysisPath.string());
        analysis << "engine_move,depth,nodes,elapsed_ms,score_cp,principal_variation_coordinate\n";
    }

    chess::Position position = chess::initialPosition();
    std::unordered_map<std::string, int> repetitions;
    std::vector<Ply> plies;
    const auto repetitionKey = [](const chess::Position& current) {
        std::istringstream fen(chess::toFen(current));
        std::string board, side, rights, ep;
        fen >> board >> side >> rights >> ep;
        return board + ' ' + side + ' ' + rights + ' ' + ep;
    };
    ++repetitions[repetitionKey(position)];

    std::string result = "*";
    std::string termination = "unterminated";
    std::cout << "Chess Engine — you are White. Enter moves like e2e4; type quit to exit.\n"
              << "Engine limits: depth " << searchLimits.maxDepth << ", " << searchLimits.moveTimeMs << " ms per move.\n"
              << "Games and search data are saved under " << gamesDirectory.string() << ".\n";
    while (!interrupted) {
        print(position);
        if (position.halfmoveClock >= 100 || repetitions[repetitionKey(position)] >= 3) {
            std::cout << (position.halfmoveClock >= 100 ? "Draw by the fifty-move rule.\n" : "Draw by threefold repetition.\n");
            result = "1/2-1/2";
            termination = position.halfmoveClock >= 100 ? "fifty-move rule" : "threefold repetition";
            break;
        }
        const auto moves = chess::legalMoves(position);
        if (moves.empty()) {
            if (chess::inCheck(position, position.whiteToMove)) {
                const bool whiteWon = !position.whiteToMove;
                result = whiteWon ? "1-0" : "0-1";
                termination = "checkmate";
                std::cout << "Checkmate. " << (whiteWon ? "White" : "Black") << " wins.\n";
            } else {
                result = "1/2-1/2";
                termination = "stalemate";
                std::cout << "Stalemate. Draw.\n";
            }
            break;
        }
        if (position.whiteToMove) {
            std::cout << "Your move: " << std::flush;
            std::string input;
            if (!(std::cin >> input)) break;
            if (input == "quit") break;
            const auto move = chess::parseMove(input, moves);
            if (!move) { std::cout << "Illegal move or invalid notation. Use e2e4 or e7e8q.\n"; continue; }
            plies.push_back({true, san(position, *move), {}});
            position = chess::makeMove(position, *move);
        } else {
            const chess::SearchResult search = chess::searchBestMove(position, searchLimits);
            if (!search.hasMove) break;
            std::cout << "Search: depth " << search.completedDepth << ", " << search.nodes << " nodes, "
                      << search.elapsedMs << " ms, score " << search.score << " cp.\n";
            std::cout << "Principal variation:";
            for (chess::Move move : search.principalVariation) std::cout << ' ' << chess::moveToString(move);
            std::cout << "\nEngine plays " << chess::moveToString(search.bestMove) << ".\n";
            appendAnalysis(analysisPath, static_cast<int>(plies.size() / 2 + 1), search);
            plies.push_back({false, san(position, search.bestMove),
                "search depth " + std::to_string(search.completedDepth) + ", score " +
                std::to_string(search.score) + " cp, PV: " + pvText(search.principalVariation)});
            position = chess::makeMove(position, search.bestMove);
        }
        ++repetitions[repetitionKey(position)];
        writeCheckpoint(gamePath, pgn(plies, gameNumber, date, result, termination));
    }

    if (interrupted || result == "*" || !std::cin) {
        result = "0-1";
        termination = "game interrupted; engine awarded the win";
        std::cout << "Game interrupted. The engine is recorded as the winner.\n";
    }
    writeCheckpoint(gamePath, pgn(plies, gameNumber, date, result, termination));
    std::cout << "Saved PGN game: " << gamePath.string() << '\n'
              << "Saved search data: " << analysisPath.string() << '\n';
}
