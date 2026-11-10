#include "chess.hpp"

#include <iostream>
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

int main() {
    chess::Position position=chess::initialPosition();
    std::unordered_map<std::string,int> repetitions;
    ++repetitions[repetitionKey(position)];
    std::cout << "Chess Engine — you are White. Enter moves like e2e4; type quit to exit.\n";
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
            chess::Move move=chess::chooseMove(position,2);
            std::cout<<"Engine plays "<<chess::moveToString(move)<<".\n";
            position=chess::makeMove(position,move);
        }
        ++repetitions[repetitionKey(position)];
    }
}
