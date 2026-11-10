#include "chess.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void require(bool condition,const std::string& message) { if(!condition) throw std::runtime_error(message); }
bool hasMove(const chess::Position& p,const std::string& text) {
    auto moves=chess::legalMoves(p);
    return chess::parseMove(text,moves).has_value();
}
chess::Position fen(const std::string& text) {
    auto p=chess::fromFen(text);
    if(!p) throw std::runtime_error("Could not parse test FEN: "+text);
    return *p;
}
void testInitialPerft() {
    auto p=chess::initialPosition();
    require(chess::perft(p,0)==1,"initial perft depth 0");
    require(chess::perft(p,1)==20,"initial perft depth 1");
    require(chess::perft(p,2)==400,"initial perft depth 2");
    require(chess::perft(p,3)==8902,"initial perft depth 3");
    require(chess::perft(p,4)==197281,"initial perft depth 4");
}
void testKiwipetePerft() {
    auto p=fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
    auto depthOne=chess::perft(p,1);
    std::string movesText;
    for(auto move:chess::legalMoves(p)) movesText+=chess::moveToString(move)+" ";
    require(depthOne==48,"Kiwipete perft depth 1 got "+std::to_string(depthOne)+" moves: "+movesText);
    auto depthTwo=chess::perft(p,2);
    require(depthTwo==2039,"Kiwipete perft depth 2 got "+std::to_string(depthTwo));
}
void testEnPassantAndCheckEvasionPerft() {
    auto p=fen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
    require(chess::perft(p,1)==14,"perft position 3 depth 1");
    require(chess::perft(p,2)==191,"perft position 3 depth 2");
    require(chess::perft(p,3)==2812,"perft position 3 depth 3");
}
void testCastling() {
    auto p=fen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
    require(hasMove(p,"e1g1")&&hasMove(p,"e1c1"),"both white castles available");
    p=chess::makeMove(p,*chess::parseMove("e1g1",chess::legalMoves(p)));
    require(p.board[5]=='R'&&p.board[7]==0,"king-side rook moved correctly");
    auto attacked=fen("4kr1r/8/8/8/8/8/8/R3K2R w KQ - 0 1");
    require(!hasMove(attacked,"e1g1"),"cannot castle through attacked square");
}
void testEnPassant() {
    auto p=fen("4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    require(hasMove(p,"e5d6"),"en-passant capture available");
    auto move=chess::parseMove("e5d6",chess::legalMoves(p));
    auto next=chess::makeMove(p,*move);
    require(next.board[43]=='P'&&next.board[35]==0,"en-passant removes captured pawn");
    auto pinned=fen("k3r3/8/8/3pP3/8/8/8/4K3 w - d6 0 1");
    require(!hasMove(pinned,"e5d6"),"en-passant cannot expose own king");
}
void testPromotionAndParsing() {
    auto p=fen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
    for(const std::string suffix:{"q","r","b","n"}) require(hasMove(p,"a7a8"+suffix),"promotion option "+suffix);
    require(!chess::parseMove("a7a8",chess::legalMoves(p)),"promotion requires choice");
    require(!chess::parseMove("e2e5",chess::legalMoves(chess::initialPosition())),"illegal move rejected");
    require(!chess::parseMove("e2e4junk",chess::legalMoves(chess::initialPosition())),"trailing notation rejected");
}
void testCheckmateAndStalemate() {
    auto mate=fen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1");
    require(chess::inCheck(mate,false)&&chess::legalMoves(mate).empty(),"checkmate recognized");
    auto stale=fen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1");
    require(!chess::inCheck(stale,false)&&chess::legalMoves(stale).empty(),"stalemate recognized");
}
void testFenRoundTrip() {
    const std::string text="r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 7 12";
    require(chess::toFen(fen(text))==text,"FEN round-trip");
}
void testMoveCountersAndEngineMove() {
    auto p=fen("4k3/8/8/8/8/8/4P3/4K3 w - - 17 9");
    auto move=chess::parseMove("e2e3",chess::legalMoves(p));
    require(move.has_value(),"quiet pawn move exists");
    auto next=chess::makeMove(p,*move);
    require(next.halfmoveClock==0&&next.fullmoveNumber==9,"pawn resets halfmove counter");
    auto blackMove=chess::parseMove("e8d8",chess::legalMoves(next));
    require(blackMove.has_value(),"black king move exists");
    next=chess::makeMove(next,*blackMove);
    require(next.halfmoveClock==1&&next.fullmoveNumber==10,"quiet black move advances clocks");
    auto start=chess::initialPosition();
    auto best=chess::chooseMove(start,2);
    require(chess::parseMove(chess::moveToString(best),chess::legalMoves(start)).has_value(),"engine returns a legal move");
}
}

int main() {
    const std::vector<std::pair<std::string,void(*)()>> tests={
        {"initial perft",testInitialPerft},{"Kiwipete perft",testKiwipetePerft},
        {"en-passant and check-evasion perft",testEnPassantAndCheckEvasionPerft},
        {"castling",testCastling},{"en passant",testEnPassant},
        {"promotion and parsing",testPromotionAndParsing},{"mate and stalemate",testCheckmateAndStalemate},
        {"FEN round-trip",testFenRoundTrip},{"counters and engine move",testMoveCountersAndEngineMove}
    };
    int failures=0;
    for(const auto& [name,test]:tests) { try { test(); std::cout<<"PASS "<<name<<'\n'; } catch(const std::exception& e) { ++failures; std::cerr<<"FAIL "<<name<<": "<<e.what()<<'\n'; } }
    std::cout<<tests.size()-static_cast<std::size_t>(failures)<<"/"<<tests.size()<<" tests passed\n";
    return failures?1:0;
}
