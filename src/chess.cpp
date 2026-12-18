#include "chess.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <random>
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
int centerDistance(int file, int rank) {
    return std::abs(2 * file - 7) + std::abs(2 * rank - 7);
}
int positionalValue(char piece, int sq, int nonPawnMaterial) {
    const bool white = isWhite(piece);
    const int file = fileOf(sq);
    const int rank = white ? rankOf(sq) : 7 - rankOf(sq);
    const int center = 14 - centerDistance(file, rank);
    switch (std::tolower(static_cast<unsigned char>(piece))) {
    case 'p': return rank * 8 + center * 3;
    case 'n': return center * 18;
    case 'b': return center * 9;
    case 'r': return (rank == 6 ? 18 : 0) + center * 2;
    case 'q': return center * 4;
    case 'k': return nonPawnMaterial > 2600 ? -center * 10 : center * 14;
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
constexpr int kMateScore = 30000;
constexpr int kMateThreshold = 29000;
constexpr int kInfinity = 32000;
constexpr int kMaxPly = 128;
constexpr std::size_t kTranspositionSize = 1U << 18;

std::uint64_t nextRandom(std::uint64_t& state) {
    state += 0x9e3779b97f4a7c15ULL;
    std::uint64_t value = state;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31);
}

struct ZobristKeys {
    std::array<std::array<std::uint64_t, 12>, 64> pieces{};
    std::array<std::uint64_t, 16> castling{};
    std::array<std::uint64_t, 65> enPassant{};
    std::array<std::uint64_t, 101> halfmove{};
    std::uint64_t blackToMove = 0;

    ZobristKeys() {
        std::uint64_t state = 0x6a09e667f3bcc909ULL;
        for (auto& squareKeys : pieces) for (auto& key : squareKeys) key = nextRandom(state);
        for (auto& key : castling) key = nextRandom(state);
        for (auto& key : enPassant) key = nextRandom(state);
        for (auto& key : halfmove) key = nextRandom(state);
        blackToMove = nextRandom(state);
    }
};

std::uint64_t positionHash(const Position& p) {
    static const ZobristKeys keys;
    std::uint64_t hash = 0;
    for (int sq = 0; sq < 64; ++sq) {
        char piece = p.board[static_cast<std::size_t>(sq)];
        if (!piece) continue;
        int type = 0;
        switch (std::tolower(static_cast<unsigned char>(piece))) {
        case 'p': type = 0; break; case 'n': type = 1; break; case 'b': type = 2; break;
        case 'r': type = 3; break; case 'q': type = 4; break; case 'k': type = 5; break;
        default: continue;
        }
        if (isWhite(piece)) type += 6;
        hash ^= keys.pieces[static_cast<std::size_t>(sq)][static_cast<std::size_t>(type)];
    }
    hash ^= keys.castling[static_cast<std::size_t>(p.castling & 15)];
    hash ^= keys.enPassant[static_cast<std::size_t>(p.enPassant < 0 ? 64 : p.enPassant)];
    hash ^= keys.halfmove[static_cast<std::size_t>(std::clamp(p.halfmoveClock, 0, 100))];
    if (!p.whiteToMove) hash ^= keys.blackToMove;
    return hash;
}

bool sameMove(Move a, Move b) { return a.from == b.from && a.to == b.to && a.promotion == b.promotion; }

bool isCapture(const Position& p, Move move) {
    return p.board[static_cast<std::size_t>(move.to)] != 0 ||
        (std::tolower(static_cast<unsigned char>(p.board[static_cast<std::size_t>(move.from)])) == 'p' && move.to == p.enPassant);
}

char capturedPiece(const Position& p, Move move) {
    if (p.board[static_cast<std::size_t>(move.to)]) return p.board[static_cast<std::size_t>(move.to)];
    if (move.to == p.enPassant && std::tolower(static_cast<unsigned char>(p.board[static_cast<std::size_t>(move.from)])) == 'p')
        return p.whiteToMove ? 'p' : 'P';
    return 0;
}

enum class Bound : std::uint8_t { Exact, Lower, Upper };
struct TableEntry {
    std::uint64_t key = 0;
    Move bestMove{};
    int score = 0;
    int depth = -1;
    Bound bound = Bound::Exact;
    bool valid = false;
};

int scoreToTable(int score, int ply) {
    if (score > kMateThreshold) return score + ply;
    if (score < -kMateThreshold) return score - ply;
    return score;
}
int scoreFromTable(int score, int ply) {
    if (score > kMateThreshold) return score - ply;
    if (score < -kMateThreshold) return score + ply;
    return score;
}

struct SearchContext {
    explicit SearchContext(SearchLimits requested)
        : limits(requested), table(kTranspositionSize),
          deadline(std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max(1, requested.moveTimeMs))) {}

    SearchLimits limits;
    std::vector<TableEntry> table;
    std::chrono::steady_clock::time_point deadline;
    std::uint64_t nodes = 0;
    bool stopped = false;
    int history[2][64][64]{};
    Move killers[kMaxPly][2]{};

    bool visitNode() {
        ++nodes;
        if ((limits.maxNodes && nodes >= limits.maxNodes) || limits.stop.stop_requested() ||
            ((nodes & 255U) == 0U && std::chrono::steady_clock::now() >= deadline)) stopped = true;
        return stopped;
    }

    int moveOrder(const Position& p, Move move, Move ttMove, bool hasTtMove, int ply) const {
        if (hasTtMove && sameMove(move, ttMove)) return 2'000'000;
        char victim = capturedPiece(p, move);
        if (victim) return 1'000'000 + pieceValue(victim) * 16 - pieceValue(p.board[static_cast<std::size_t>(move.from)]);
        if (move.promotion) return 900'000 + pieceValue(move.promotion);
        if (ply < kMaxPly && sameMove(move, killers[ply][0])) return 800'000;
        if (ply < kMaxPly && sameMove(move, killers[ply][1])) return 700'000;
        return history[p.whiteToMove ? 1 : 0][move.from][move.to];
    }

    void orderMoves(const Position& p, std::vector<Move>& moves, Move ttMove, bool hasTtMove, int ply) const {
        std::stable_sort(moves.begin(), moves.end(), [&](Move a, Move b) {
            return moveOrder(p, a, ttMove, hasTtMove, ply) > moveOrder(p, b, ttMove, hasTtMove, ply);
        });
    }

    void recordQuietCutoff(const Position& p, Move move, int depth, int ply) {
        if (ply < kMaxPly) {
            if (!sameMove(move, killers[ply][0])) { killers[ply][1] = killers[ply][0]; killers[ply][0] = move; }
        }
        int& score = history[p.whiteToMove ? 1 : 0][move.from][move.to];
        score = std::min(1000000, score + depth * depth);
    }

    int quiescence(const Position& p, int alpha, int beta, int ply, int qply) {
        if (visitNode()) return 0;
        const bool checked = inCheck(p, p.whiteToMove);
        auto moves = legalMoves(p);
        if (moves.empty()) return checked ? -kMateScore + ply : 0;
        if (p.halfmoveClock >= 100) return 0;
        int standPat = evaluate(p);
        if (!checked) {
            if (standPat >= beta) return standPat;
            alpha = std::max(alpha, standPat);
        }
        if (qply >= 16) {
            if (!checked) return standPat;
            int best = -kInfinity;
            for (Move move : moves) best = std::max(best, -evaluate(makeMove(p, move)));
            return best;
        }
        if (!checked) {
            moves.erase(std::remove_if(moves.begin(), moves.end(), [&](Move move) {
                return !isCapture(p, move) && !move.promotion;
            }), moves.end());
        }
        orderMoves(p, moves, {}, false, ply);
        for (Move move : moves) {
            int score = -quiescence(makeMove(p, move), -beta, -alpha, ply + 1, qply + 1);
            if (stopped) return 0;
            if (score >= beta) return score;
            alpha = std::max(alpha, score);
        }
        return alpha;
    }

    int negamax(const Position& p, int depth, int alpha, int beta, int ply) {
        if (visitNode()) return 0;
        if (depth <= 0) return quiescence(p, alpha, beta, ply, 0);

        auto moves = legalMoves(p);
        if (moves.empty()) return inCheck(p, p.whiteToMove) ? -kMateScore + ply : 0;
        if (p.halfmoveClock >= 100) return 0;

        const int originalAlpha = alpha;
        const int originalBeta = beta;
        const std::uint64_t key = positionHash(p);
        TableEntry& entry = table[static_cast<std::size_t>(key & (table.size() - 1U))];
        Move ttMove{};
        bool hasTtMove = false;
        if (entry.valid && entry.key == key) {
            ttMove = entry.bestMove;
            hasTtMove = true;
            if (entry.depth >= depth) {
                const int ttScore = scoreFromTable(entry.score, ply);
                if (entry.bound == Bound::Exact) return ttScore;
                if (entry.bound == Bound::Lower) alpha = std::max(alpha, ttScore);
                else beta = std::min(beta, ttScore);
                if (alpha >= beta) return ttScore;
            }
        }

        orderMoves(p, moves, ttMove, hasTtMove, ply);
        int bestScore = -kInfinity;
        Move bestMove = moves.front();
        for (Move move : moves) {
            int score = -negamax(makeMove(p, move), depth - 1, -beta, -alpha, ply + 1);
            if (stopped) return 0;
            if (score > bestScore) { bestScore = score; bestMove = move; }
            alpha = std::max(alpha, score);
            if (alpha >= beta) {
                if (!isCapture(p, move) && !move.promotion) recordQuietCutoff(p, move, depth, ply);
                break;
            }
        }

        if (!entry.valid || entry.key != key || depth >= entry.depth) {
            entry.key = key;
            entry.bestMove = bestMove;
            entry.score = scoreToTable(bestScore, ply);
            entry.depth = depth;
            entry.bound = bestScore <= originalAlpha ? Bound::Upper : bestScore >= originalBeta ? Bound::Lower : Bound::Exact;
            entry.valid = true;
        }
        return bestScore;
    }

    int rootSearch(const Position& p, std::vector<Move>& moves, int depth, Move& bestMove) {
        const std::uint64_t key = positionHash(p);
        TableEntry& entry = table[static_cast<std::size_t>(key & (table.size() - 1U))];
        Move ttMove = entry.valid && entry.key == key ? entry.bestMove : Move{};
        bool hasTtMove = entry.valid && entry.key == key;
        orderMoves(p, moves, ttMove, hasTtMove, 0);
        int alpha = -kInfinity;
        constexpr int beta = kInfinity;
        int bestScore = -kInfinity;
        bestMove = moves.front();
        for (Move move : moves) {
            if (std::chrono::steady_clock::now() >= deadline) { stopped = true; break; }
            int score = -negamax(makeMove(p, move), depth - 1, -beta, -alpha, 1);
            if (stopped) break;
            if (score > bestScore) { bestScore = score; bestMove = move; }
            alpha = std::max(alpha, score);
        }
        if (!stopped) {
            entry.key = key; entry.bestMove = bestMove; entry.score = scoreToTable(bestScore, 0);
            entry.depth = depth; entry.bound = Bound::Exact; entry.valid = true;
        }
        return bestScore;
    }

    std::vector<Move> principalVariation(const Position& root, int depth) const {
        std::vector<Move> line;
        Position position = root;
        for (int ply = 0; ply < depth; ++ply) {
            const std::uint64_t key = positionHash(position);
            const TableEntry& entry = table[static_cast<std::size_t>(key & (table.size() - 1U))];
            if (!entry.valid || entry.key != key) break;
            const auto moves = legalMoves(position);
            const auto found = std::find_if(moves.begin(), moves.end(), [&](Move move) {
                return sameMove(move, entry.bestMove);
            });
            if (found == moves.end()) break;
            line.push_back(*found);
            position = makeMove(position, *found);
        }
        return line;
    }
};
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
int evaluate(const Position& p) {
    int score = 0;
    int nonPawnMaterial = 0;
    for (char piece : p.board) {
        if (!piece) continue;
        const char type = static_cast<char>(std::tolower(static_cast<unsigned char>(piece)));
        if (type != 'p' && type != 'k') nonPawnMaterial += pieceValue(piece);
    }
    for (int sq = 0; sq < 64; ++sq) {
        const char piece = p.board[static_cast<std::size_t>(sq)];
        if (!piece) continue;
        const int sign = isWhite(piece) ? 1 : -1;
        score += sign * (pieceValue(piece) + positionalValue(piece, sq, nonPawnMaterial));
    }

    // Reward a small pawn shield and discourage a king whose nearby escape squares are attacked.
    for (bool white : {true, false}) {
        const auto king = std::find(p.board.begin(), p.board.end(), white ? 'K' : 'k');
        if (king == p.board.end()) continue;
        const int kingSquare = static_cast<int>(king - p.board.begin());
        const int file = fileOf(kingSquare);
        const int rank = rankOf(kingSquare);
        const int forward = white ? 1 : -1;
        int safety = 0;
        for (int df = -1; df <= 1; ++df) {
            const int shieldFile = file + df;
            const int shieldRank = rank + forward;
            if (inside(shieldFile, shieldRank) &&
                p.board[static_cast<std::size_t>(shieldRank * 8 + shieldFile)] == (white ? 'P' : 'p')) {
                safety += 14;
            }
        }
        for (int df = -1; df <= 1; ++df) for (int dr = -1; dr <= 1; ++dr) {
            if ((!df && !dr) || !inside(file + df, rank + dr)) continue;
            if (isSquareAttacked(p, (rank + dr) * 8 + file + df, !white)) safety -= 8;
        }
        score += (white ? 1 : -1) * safety;
    }
    return p.whiteToMove ? score : -score;
}

SearchResult searchBestMove(const Position& p, SearchLimits limits) {
    const auto started = std::chrono::steady_clock::now();
    limits.maxDepth = std::clamp(limits.maxDepth, 1, 64);
    limits.moveTimeMs = std::max(1, limits.moveTimeMs);
    SearchContext context(limits);
    SearchResult result;
    auto moves = legalMoves(p);
    if (moves.empty()) return result;

    result.bestMove = moves.front();
    result.hasMove = true;
    result.score = evaluate(p);
    for (int depth = 1; depth <= limits.maxDepth; ++depth) {
        Move iterationBest = result.bestMove;
        int score = context.rootSearch(p, moves, depth, iterationBest);
        if (context.stopped) break;
        result.bestMove = iterationBest;
        result.score = score;
        result.completedDepth = depth;
        SearchResult::Iteration iteration;
        iteration.depth = depth;
        iteration.nodes = context.nodes;
        iteration.elapsedMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count());
        iteration.score = score;
        iteration.principalVariation = context.principalVariation(p, depth);
        result.iterations.push_back(iteration);
        result.principalVariation = iteration.principalVariation;
        if (std::abs(score) >= kMateThreshold) break;
    }
    result.nodes = context.nodes;
    result.elapsedMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count());
    return result;
}
} // namespace chess
