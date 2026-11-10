#include "chess.hpp"

#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>

namespace {
std::string repetitionKey(const chess::Position& position) {
    std::istringstream fen(chess::toFen(position));
    std::string board, side, rights, ep;
    fen >> board >> side >> rights >> ep;
    return board + ' ' + side + ' ' + rights + ' ' + ep;
}
void show(const chess::Position& p) {
    for (int r=7;r>=0;--r) {
        std::cout << r+1 << "  ";
        for (int f=0;f<8;++f) { char piece=p.board[static_cast<std::size_t>(r*8+f)]; std::cout<<(piece?piece:'.')<<' '; }
        std::cout<<'\n';
    }
    std::cout<<"\n   a b c d e f g h\n\n";
}
}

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
                std::cerr << "Missing value for " << option << "\n";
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

    chess::Position position=chess::initialPosition();
    std::unordered_map<std::string,int> repetitions;
    ++repetitions[repetitionKey(position)];
    std::cout << "Chess Engine — you are White. Enter moves like e2e4; type quit to exit.\n"
              << "Engine limits: depth " << searchLimits.maxDepth << ", " << searchLimits.moveTimeMs << " ms per move.\n";
    while (true) {
        show(position);
        if (position.halfmoveClock >= 100 || repetitions[repetitionKey(position)] >= 3) {
            std::cout << (position.halfmoveClock >= 100 ? "Draw by the fifty-move rule.\n" : "Draw by threefold repetition.\n");
            break;
        }
        auto moves=chess::legalMoves(position);
        if (moves.empty()) {
            if (chess::inCheck(position,position.whiteToMove)) std::cout<<"Checkmate. "<<(position.whiteToMove?"Black":"White")<<" wins.\n";
            else std::cout<<"Stalemate. Draw.\n";
            break;
        }
        if (position.whiteToMove) {
            std::cout<<"Your move: ";
            std::string input;
            if (!(std::cin>>input) || input=="quit") break;
            auto move=chess::parseMove(input,moves);
            if (!move) { std::cout<<"Illegal move or invalid notation. Use e2e4 or e7e8q.\n"; continue; }
            position=chess::makeMove(position,*move);
        } else {
            chess::SearchResult result=chess::searchBestMove(position,searchLimits);
            if (!result.hasMove) break;
            chess::Move move=result.bestMove;
            std::cout << "Search: depth " << result.completedDepth << ", " << result.nodes << " nodes, "
                      << result.elapsedMs << " ms, score " << result.score << " cp.\n";
            std::cout<<"Engine plays "<<chess::moveToString(move)<<".\n";
            position=chess::makeMove(position,move);
        }
        ++repetitions[repetitionKey(position)];
    }
}
