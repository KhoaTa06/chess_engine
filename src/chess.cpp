#include "chess.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <sstream>

namespace chess {
namespace {
bool isWhite(char p) { return p >= 'A' && p <= 'Z'; }
bool ours(char p, bool white) { return p != 0 && isWhite(p) == white; }
int fileOf(int s) { return s % 8; }
int rankOf(int s) { return s / 8; }
bool inside(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }
int pieceValue(char p) {
    switch (std::tolower(static_cast<unsigned char>(p))) {
    case 'p': return 100; case 'n': return 320; case 'b': return 330;
    case 'r': return 500; case 'q': return 900; case 'k': return 20000;
    default: return 0;
    }
}
int square(const std::string& text) {
    if (text.size() != 2 || text[0] < 'a' || text[0] > 'h' || text[1] < '1' || text[1] > '8') return -1;
    return (text[1] - '1') * 8 + text[0] - 'a';
}
void addIfNotKingCapture(const Position& p, std::vector<Move>& moves, int from, int to, char promotion = 0) {
    const char target = p.board[static_cast<std::size_t>(to)];
    if (target && std::tolower(static_cast<unsigned char>(target)) == 'k') return;
    moves.push_back({from, to, promotion});
}
int search(const Position& p, int depth, int alpha, int beta) {
    auto moves = legalMoves(p);
    if (moves.empty()) return inCheck(p, p.whiteToMove) ? -100000 - depth : 0;
    if (depth == 0) return evaluate(p);
    int best = std::numeric_limits<int>::min();
    for (Move move : moves) {
        int score = -search(makeMove(p, move), depth - 1, -beta, -alpha);
        best = std::max(best, score);
        alpha = std::max(alpha, score);
        if (alpha >= beta) break;
    }
    return best;
}
} // namespace

Position initialPosition() {
    Position p;
    constexpr char back[] = "rnbqkbnr";
    for (int f = 0; f < 8; ++f) {
        p.board[static_cast<std::size_t>(f)] = static_cast<char>(std::toupper(back[f]));
        p.board[static_cast<std::size_t>(8 + f)] = 'P';
        p.board[static_cast<std::size_t>(48 + f)] = 'p';
        p.board[static_cast<std::size_t>(56 + f)] = back[f];
    }
    return p;
}

std::optional<Position> fromFen(const std::string& fen) {
    std::istringstream input(fen);
    std::string placement, active, castling, ep, halfmove, fullmove;
    if (!(input >> placement >> active >> castling >> ep >> halfmove >> fullmove)) return std::nullopt;
    Position p;
    int rank = 7, file = 0;
    for (char c : placement) {
        if (c == '/') { if (file != 8 || rank == 0) return std::nullopt; --rank; file = 0; }
        else if (c >= '1' && c <= '8') { file += c - '0'; if (file > 8) return std::nullopt; }
        else if (std::string("pnbrqkPNBRQK").find(c) != std::string::npos) {
            if (file >= 8) return std::nullopt;
            p.board[static_cast<std::size_t>(rank * 8 + file++)] = c;
        } else return std::nullopt;
    }
    if (rank != 0 || file != 8 || (active != "w" && active != "b")) return std::nullopt;
    p.whiteToMove = active == "w";
    p.castling = 0;
    if (castling != "-") for (char c : castling) {
        int bit = c == 'K' ? 1 : c == 'Q' ? 2 : c == 'k' ? 4 : c == 'q' ? 8 : 0;
        if (!bit || (p.castling & bit)) return std::nullopt;
        p.castling |= bit;
    }
    p.enPassant = ep == "-" ? -1 : square(ep);
    if (ep != "-" && p.enPassant < 0) return std::nullopt;
    try {
        std::size_t used = 0;
        p.halfmoveClock = std::stoi(halfmove, &used);
        if (used != halfmove.size() || p.halfmoveClock < 0) return std::nullopt;
        p.fullmoveNumber = std::stoi(fullmove, &used);
        if (used != fullmove.size() || p.fullmoveNumber < 1) return std::nullopt;
    } catch (...) { return std::nullopt; }
    if (std::count(p.board.begin(), p.board.end(), 'K') != 1 || std::count(p.board.begin(), p.board.end(), 'k') != 1) return std::nullopt;
    return p;
}

std::string toFen(const Position& p) {
    std::string fen;
    for (int r = 7; r >= 0; --r) {
        int empty = 0;
        for (int f = 0; f < 8; ++f) {
            char c = p.board[static_cast<std::size_t>(r * 8 + f)];
            if (!c) ++empty;
            else { if (empty) fen += static_cast<char>('0' + empty), empty = 0; fen += c; }
        }
        if (empty) fen += static_cast<char>('0' + empty);
        if (r) fen += '/';
    }
    fen += p.whiteToMove ? " w " : " b ";
    if (!p.castling) fen += '-';
    else { if (p.castling & 1) fen += 'K'; if (p.castling & 2) fen += 'Q'; if (p.castling & 4) fen += 'k'; if (p.castling & 8) fen += 'q'; }
    fen += ' ';
    if (p.enPassant < 0) fen += '-';
    else { fen += static_cast<char>('a' + fileOf(p.enPassant)); fen += static_cast<char>('1' + rankOf(p.enPassant)); }
    fen += ' ' + std::to_string(p.halfmoveClock) + ' ' + std::to_string(p.fullmoveNumber);
    return fen;
}

bool isSquareAttacked(const Position& p, int sq, bool byWhite) {
    const int f = fileOf(sq), r = rankOf(sq);
    const int pawnRank = r + (byWhite ? -1 : 1);
    for (int df : {-1, 1}) if (inside(f + df, pawnRank) && p.board[static_cast<std::size_t>(pawnRank * 8 + f + df)] == (byWhite ? 'P' : 'p')) return true;
    constexpr int knights[8][2] = {{1,2},{2,1},{2,-1},{1,-2},{-1,-2},{-2,-1},{-2,1},{-1,2}};
    for (const auto& d : knights) if (inside(f + d[0], r + d[1]) && p.board[static_cast<std::size_t>((r+d[1])*8+f+d[0])] == (byWhite ? 'N' : 'n')) return true;
    for (int df=-1; df<=1; ++df) for (int dr=-1; dr<=1; ++dr) {
        if (!df && !dr) continue;
        int nf=f+df, nr=r+dr, distance=1;
        while (inside(nf,nr)) {
            char c=p.board[static_cast<std::size_t>(nr*8+nf)];
            if (c) {
                if (ours(c,byWhite)) {
                    char t=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if ((distance==1 && t=='k') || ((df==0 || dr==0) ? (t=='r'||t=='q') : (t=='b'||t=='q'))) return true;
                }
                break;
            }
            nf+=df; nr+=dr; ++distance;
        }
    }
    return false;
}

bool inCheck(const Position& p, bool white) {
    auto it=std::find(p.board.begin(),p.board.end(),white?'K':'k');
    return it==p.board.end() || isSquareAttacked(p,static_cast<int>(it-p.board.begin()),!white);
}

Position makeMove(const Position& position, Move m) {
    Position p=position;
    char piece=p.board[static_cast<std::size_t>(m.from)];
    char captured=p.board[static_cast<std::size_t>(m.to)];
    bool pawn=std::tolower(static_cast<unsigned char>(piece))=='p';
    if (pawn && m.to==p.enPassant && !captured) p.board[static_cast<std::size_t>(m.to+(p.whiteToMove?-8:8))]=0;
    p.board[static_cast<std::size_t>(m.from)]=0;
    p.board[static_cast<std::size_t>(m.to)]=m.promotion ? (p.whiteToMove?m.promotion:static_cast<char>(std::tolower(static_cast<unsigned char>(m.promotion)))) : piece;
    if (piece=='K') { p.castling &= ~3; if(m.from==4&&m.to==6){p.board[7]=0;p.board[5]='R';} if(m.from==4&&m.to==2){p.board[0]=0;p.board[3]='R';} }
    if (piece=='k') { p.castling &= ~12; if(m.from==60&&m.to==62){p.board[63]=0;p.board[61]='r';} if(m.from==60&&m.to==58){p.board[56]=0;p.board[59]='r';} }
    if(m.from==0||m.to==0)p.castling&=~2;
    if(m.from==7||m.to==7)p.castling&=~1;
    if(m.from==56||m.to==56)p.castling&=~8;
    if(m.from==63||m.to==63)p.castling&=~4;
    p.enPassant=-1;
    if(pawn&&std::abs(m.to-m.from)==16)p.enPassant=(m.from+m.to)/2;
    p.halfmoveClock=(pawn||captured|| (pawn && m.to==position.enPassant))?0:p.halfmoveClock+1;
    if(!p.whiteToMove)++p.fullmoveNumber;
    p.whiteToMove=!p.whiteToMove;
    return p;
}

std::vector<Move> legalMoves(const Position& p) {
    std::vector<Move> pseudo;
    auto add=[&](int from,int to,char promotion=0){addIfNotKingCapture(p,pseudo,from,to,promotion);};
    constexpr int dirs[8][2]={{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}};
    for(int s=0;s<64;++s) {
        char pc=p.board[static_cast<std::size_t>(s)]; if(!ours(pc,p.whiteToMove))continue;
        int f=fileOf(s),r=rankOf(s); char t=static_cast<char>(std::tolower(static_cast<unsigned char>(pc)));
        if(t=='p') {
            int step=p.whiteToMove?1:-1,nr=r+step;
            auto pawn=[&](int to){if(nr==0||nr==7)for(char pr:std::array<char,4>{'Q','R','B','N'})add(s,to,pr);else add(s,to);};
            if(inside(f,nr)&&!p.board[static_cast<std::size_t>(nr*8+f)]) {pawn(nr*8+f); if(r==(p.whiteToMove?1:6)&&!p.board[static_cast<std::size_t>((r+2*step)*8+f)])add(s,(r+2*step)*8+f);}
            for(int df:{-1,1})if(inside(f+df,nr)){int to=nr*8+f+df;char dest=p.board[static_cast<std::size_t>(to)];if((dest&&!ours(dest,p.whiteToMove))||(to==p.enPassant&&dest==0))pawn(to);}
        } else if(t=='n') {
            constexpr int nd[8][2]={{1,2},{2,1},{2,-1},{1,-2},{-1,-2},{-2,-1},{-2,1},{-1,2}};
            for(const auto& d:nd)if(inside(f+d[0],r+d[1])){int to=(r+d[1])*8+f+d[0];if(!ours(p.board[static_cast<std::size_t>(to)],p.whiteToMove))add(s,to);}
        } else if(t=='k') {
            for(const auto& d:dirs)if(inside(f+d[0],r+d[1])){int to=(r+d[1])*8+f+d[0];if(!ours(p.board[static_cast<std::size_t>(to)],p.whiteToMove))add(s,to);}
            if(!inCheck(p,p.whiteToMove)){int home=p.whiteToMove?4:60,rook=p.whiteToMove?'R':'r',ks=p.whiteToMove?1:4,qs=p.whiteToMove?2:8;
                if(s==home&&(p.castling&ks)&&!p.board[static_cast<std::size_t>(home+1)]&&!p.board[static_cast<std::size_t>(home+2)]&&p.board[static_cast<std::size_t>(home+3)]==rook&&!isSquareAttacked(p,home+1,!p.whiteToMove)&&!isSquareAttacked(p,home+2,!p.whiteToMove))add(s,home+2);
                if(s==home&&(p.castling&qs)&&!p.board[static_cast<std::size_t>(home-1)]&&!p.board[static_cast<std::size_t>(home-2)]&&!p.board[static_cast<std::size_t>(home-3)]&&p.board[static_cast<std::size_t>(home-4)]==rook&&!isSquareAttacked(p,home-1,!p.whiteToMove)&&!isSquareAttacked(p,home-2,!p.whiteToMove))add(s,home-2);
            }
        } else {
            for(const auto& d:dirs){bool diagonal=d[0]&&d[1];if(t=='b'&&!diagonal)continue;if(t=='r'&&diagonal)continue;
                for(int n=1;n<8;++n){int nf=f+d[0]*n,nr=r+d[1]*n;if(!inside(nf,nr))break;int to=nr*8+nf;char dest=p.board[static_cast<std::size_t>(to)];if(ours(dest,p.whiteToMove))break;add(s,to);if(dest)break;}
            }
        }
    }
    std::vector<Move> legal;
    for(Move m:pseudo)if(!inCheck(makeMove(p,m),p.whiteToMove))legal.push_back(m);
    return legal;
}

std::optional<Move> parseMove(const std::string& text,const std::vector<Move>& moves) {
    if(text.size()!=4&&text.size()!=5)return std::nullopt;
    int from=square(text.substr(0,2)),to=square(text.substr(2,2));if(from<0||to<0)return std::nullopt;
    char promo=text.size()==5?static_cast<char>(std::toupper(static_cast<unsigned char>(text[4]))):0;
    for(Move m:moves)if(m.from==from&&m.to==to&&(!m.promotion||m.promotion==promo))return m;
    return std::nullopt;
}
std::string moveToString(Move m){std::string s; s+=static_cast<char>('a'+fileOf(m.from));s+=static_cast<char>('1'+rankOf(m.from));s+=static_cast<char>('a'+fileOf(m.to));s+=static_cast<char>('1'+rankOf(m.to));if(m.promotion)s+=static_cast<char>(std::tolower(static_cast<unsigned char>(m.promotion)));return s;}
unsigned long long perft(const Position& p,int depth){if(depth==0)return 1;unsigned long long nodes=0;for(Move m:legalMoves(p))nodes+=perft(makeMove(p,m),depth-1);return nodes;}
int evaluate(const Position& p){int score=0;for(char c:p.board)if(c)score+=(isWhite(c)?1:-1)*pieceValue(c);return p.whiteToMove?score:-score;}
Move chooseMove(const Position& p,int depth){auto moves=legalMoves(p);if(moves.empty())return {};Move best=moves.front();int bestScore=std::numeric_limits<int>::min();for(Move m:moves){int score=-search(makeMove(p,m),std::max(0,depth-1),-100001,100001);if(score>bestScore){bestScore=score;best=m;}}return best;}
} // namespace chess
