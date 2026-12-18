#include "analysis.hpp"

#include <algorithm>
#include <charconv>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <syncstream>
#include <thread>

namespace {
using namespace chess;

Position parsePosition(std::istringstream& input) {
    Position p = initialPosition();
    std::string source, token;
    input >> source;
    if (source == "fen") {
        std::string fen;
        while (input >> token && token != "moves") {
            if (!fen.empty()) fen += ' ';
            fen += token;
        }
        p = readPosition(fen);
    } else if (source == "startpos") {
        if (input >> token && token != "moves") throw std::invalid_argument("Expected moves");
    } else throw std::invalid_argument("Expected startpos or fen");
    while (input >> token) replayMove(p, token);
    return p;
}

struct Request {
    SearchLimits limits;
    bool infinite = false;
};

Request parseGo(std::istringstream& input, bool white) {
    Request request;
    auto& limits = request.limits;
    limits.maxDepth = 64;
    limits.moveTimeMs = std::numeric_limits<int>::max();
    int remaining = -1, increment = 0, movesToGo = 30;
    for (std::string key; input >> key;) {
        if (key == "infinite") { request.infinite = true; continue; }
        std::string word;
        input >> word;
        std::uint64_t value = 0;
        auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
        if (error != std::errc() || end != word.data() + word.size()) throw std::invalid_argument("Invalid go " + key);
        const int n = static_cast<int>(std::min<std::uint64_t>(value, std::numeric_limits<int>::max()));
        if (key == "depth" && n >= 1 && n <= 64) limits.maxDepth = n;
        else if (key == "nodes" && value > 0) limits.maxNodes = value;
        else if (key == "movetime") limits.moveTimeMs = std::max(1, n);
        else if (key == "movestogo" && n > 0) movesToGo = n;
        else if (key == "wtime" || key == "btime") { if ((key == "wtime") == white) remaining = n; }
        else if (key == "winc" || key == "binc") { if ((key == "winc") == white) increment = n; }
        else throw std::invalid_argument("Unsupported go limit: " + key);
    }
    if (remaining >= 0) {
        const auto share = static_cast<std::int64_t>(remaining) / movesToGo + increment / 2;
        const int budget = static_cast<int>(std::clamp<std::int64_t>(share, 1, std::max(1, remaining - 5)));
        limits.moveTimeMs = std::min(limits.moveTimeMs, budget);
    }
    return request;
}

void send(const std::string& line) {
    std::osyncstream(std::cout) << line << '\n' << std::flush;
}

void search(Position p, Request request, std::stop_token stop) {
    try {
        request.limits.stop = stop;
        auto result = searchBestMove(p, request.limits);
        const std::string move = result.hasMove ? moveToString(result.bestMove) : "0000";
        std::ostringstream info;
        info << "info depth " << result.completedDepth << " score ";
        if (!result.hasMove && inCheck(p, p.whiteToMove)) info << "mate 0";
        else if (std::abs(result.score) > 29000) {
            const int moves = (30000 - std::abs(result.score) + 1) / 2;
            info << "mate " << (result.score < 0 ? -moves : moves);
        } else info << "cp " << result.score;
        info << " nodes " << result.nodes << " time " << result.elapsedMs
             << " nps " << result.nodes * 1000 / static_cast<unsigned>(std::max(1, result.elapsedMs));
        if (result.hasMove) info << " pv " << move;
        send(info.str());
        // A completed mate search can finish before a GUI ends infinite analysis.
        if (request.infinite) {
            std::mutex mutex;
            std::unique_lock lock(mutex);
            std::condition_variable_any wake;
            wake.wait(lock, stop, [] { return false; });
        }
        send("bestmove " + move);
    } catch (const std::exception& error) {
        send("info string search error " + std::string(error.what()));
        send("bestmove 0000");
    }
}

void runUci() {
    Position position = initialPosition();
    std::jthread worker;
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream input(line);
        std::string cmd;
        input >> cmd;
        try {
            if (cmd == "uci") {
                send("id name Ghoul\nid author Abnormal Ghoul\nuciok");
            } else if (cmd == "isready") {
                send("readyok");
            } else if (cmd == "quit") {
                break;
            } else if (cmd == "stop" || cmd == "position" || cmd == "go" || cmd == "ucinewgame") {
                // Replacing a jthread requests stop and joins before accepting a new search.
                worker = std::jthread{};
                if (cmd == "position") position = parsePosition(input);
                else if (cmd == "ucinewgame") position = initialPosition();
                else if (cmd == "go") {
                    auto request = parseGo(input, position.whiteToMove);
                    worker = std::jthread([position, request](std::stop_token stop) { search(position, request, stop); });
                }
            }
        } catch (const std::exception& error) {
            send("info string error " + std::string(error.what()));
        }
    }
}
}

int main(int argc, char** argv) {
    try {
        if (argc == 1 || (argc == 2 && std::string_view(argv[1]) == "uci")) runUci();
        else if (argc == 2 && std::string_view(argv[1]) == "--help")
            std::cout << "chess_engine_uci [uci | status [--fen FEN] [--moves MOVE ...] | "
                         "perft DEPTH [--divide] [--fen FEN] [--moves MOVE ...]]\n";
        else return analysisCommand(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
