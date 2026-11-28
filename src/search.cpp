// search.cpp
#include "search.h"
#include "helper.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>

struct scoredMove {
    Move move;
    int score; 
};

static bool higherScore(const scoredMove& first, const scoredMove& second) {
    return first.score > second.score;
}


const int Search::middlegameTables[6][64] = {
    // Pawn table
    {
        0,  0,  0,  0,  0,  0,  0,  0,
        50, 50, 50, 50, 50, 50, 50, 50,
        10, 10, 20, 30, 30, 20, 10, 10,
        5,  5, 10, 25, 25, 10,  5,  5,
        0,  0,  0, 20, 20,  0,  0,  0,
        5, -5,-10,  0,  0,-10, -5,  5,
        5, 10, 10,-20,-20, 10, 10,  5,
        0,  0,  0,  0,  0,  0,  0,  0
    },

    // Knight table
    {
        -50,-40,-30,-30,-30,-30,-40,-50,
        -40,-20,  0,  0,  0,  0,-20,-40,
        -30,  0, 10, 15, 15, 10,  0,-30,
        -30,  5, 15, 20, 20, 15,  5,-30,
        -30,  0, 15, 20, 20, 15,  0,-30,
        -30,  5, 10, 15, 15, 10,  5,-30,
        -40,-20,  0,  5,  5,  0,-20,-40,
        -50,-20,-30,-30,-30,-30,-20,-50,
    },

    // Bishop table
    {
        -20,-10,-10,-10,-10,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5, 10, 10,  5,  0,-10,
        -10,  5,  5, 10, 10,  5,  5,-10,
        -10,  0, 10, 10, 10, 10,  0,-10,
        -10, 10, 10, 10, 10, 10, 10,-10,
        -10,  5,  0,  0,  0,  0,  5,-10,
        -20,-10,-10,-10,-10,-10,-10,-20,
    },

    // rook table
    {
        0,  0,  0,  0,  0,  0,  0,  0,
        5, 10, 10, 10, 10, 10, 10,  5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        -5,  0,  0,  0,  0,  0,  0, -5,
        0,  0,  0,  5,  5,  0,  0,  0
    },

    // queen table
    {
        -20,-10,-10, -5, -5,-10,-10,-20,
        -10,  0,  0,  0,  0,  0,  0,-10,
        -10,  0,  5,  5,  5,  5,  0,-10,
        -5,  0,  5,  5,  5,  5,  0, -5,
        0,  0,  5,  5,  5,  5,  0, -5,
        -10,  5,  5,  5,  5,  5,  0,-10,
        -10,  0,  5,  0,  0,  0,  0,-10,
        -20,-10,-10, -5, -5,-10,-10,-20
    },

    // king table
    {
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -30,-40,-40,-50,-50,-40,-40,-30,
        -20,-30,-30,-40,-40,-30,-30,-20,
        -10,-20,-20,-20,-20,-20,-20,-10,
        20, 20,  0,  0,  0,  0, 20, 20,
        20, 30, 25,  -20,  0, 10, 30, 20
    }
};

// endgame tables. the evaluation blends from the middlegame table to these by
// game phase. only pawns and the king change role in the endgame; the other
// pieces use their middlegame table throughout.

// pawn table for the endgame: advancing matters far more than the centre,
// since every pawn is a potential queen once the pieces are gone
const int Search::pawnEndgameTable[64] = {
      0,  0,  0,  0,  0,  0,  0,  0,
     90, 90, 90, 90, 90, 90, 90, 90,
     60, 60, 60, 60, 60, 60, 60, 60,
     35, 35, 35, 35, 35, 35, 35, 35,
     20, 20, 20, 20, 20, 20, 20, 20,
     10, 10, 10, 10, 10, 10, 10, 10,
      0,  0,  0,  0,  0,  0,  0,  0,
      0,  0,  0,  0,  0,  0,  0,  0
};

// king table for the endgame: the king should centralise once the board
// empties out
const int Search::kingEndgameTable[64] = {
    -50,-40,-30,-20,-20,-30,-40,-50,
    -30,-20,-10,  0,  0,-10,-20,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 30, 40, 40, 30,-10,-30,
    -30,-10, 20, 30, 30, 20,-10,-30,
    -30,-30,  0,  0,  0,  0,-30,-30,
    -50,-30,-30,-30,-30,-30,-30,-50
};

int Search::scoreMove(const Chessboard& board, const Move& move) const
{   
    static int orderValues[6] = {100, 300, 320, 500, 900, 0};
    int score = 0;

    int attacker = board.getPiece(move.from);
    int attackerType = attacker % 6;

    // score promotions highest
    if (move.promotion != EMPTY) {
        int promotionType = move.promotion % 6;
        score += 20000 + orderValues[promotionType];
    }

    if (board.isCapture(move)) {
        int victim = board.getPiece(move.to);
        int victimType;
        if (victim == EMPTY) {
            victimType = 0;
        }
        else {
            victimType = victim % 6;
        }
        
        score += 10000 + 10 * orderValues[victimType] - orderValues[attackerType];
    }
    return score;
}

void Search::orderMoves(const Chessboard &board, Move *moves, int numMoves) const
{
    scoredMove scoredMoves[256];

    // assign a score to each move
    for (int i = 0; i < numMoves; ++i)
    {
        scoredMoves[i].move = moves[i];
        scoredMoves[i].score = scoreMove(board, moves[i]);
    }

    std::stable_sort(scoredMoves, scoredMoves + numMoves, higherScore);

    // copy moves back
    for (int i = 0; i < numMoves; ++i)
    {
        moves[i] = scoredMoves[i].move;
    }
    
}

void Search::moveToFront(Move* moves, int numMoves, const Move& preferredMove) const
{
    if (preferredMove.from >= 64)
    {
        return;
    }

    for (int i = 0; i < numMoves; ++i)
    {
        if (moves[i] == preferredMove)
        {
            Move temporaryMove = moves[0];
            moves[0] = moves[i];
            moves[i] = temporaryMove;

            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Aggressive evaluation
//
// On top of material + piece-square tables, the eval rewards:
//   * attacking the enemy king zone (non-linear, so several attackers count
//     far more than one), weighted more for the engine's own attack
//   * pieces staying close to the enemy king (tropism)
//   * mobility
//   * rooks on open / semi-open files, especially near the enemy king
//   * rooks / queens on the 7th rank
//   * pawn storms against a king castled on the opposite wing
//   * a small "keep pieces on" bonus for the engine side, which avoids
//     simplification and acts as contempt against draws
// All attacking terms fade out with the game phase so endgames are unaffected.
// ---------------------------------------------------------------------------

namespace {

// percentage multipliers for king attack: engine's attack vs opponent's attack
constexpr int OWN_ATTACK_PERCENT = 150;
constexpr int OPP_ATTACK_PERCENT = 100;

// contempt-like bonus for the engine side (scaled by phase)
constexpr int AGGRESSION_BONUS = 20;

// attack units per king-zone square hit, indexed by piece type (P N B R Q K)
constexpr int ATTACK_WEIGHT[6] = {0, 2, 2, 3, 5, 0};

// how much of the attack to count based on number of attackers (Toga style):
// a single attacker is worth nothing, three or more nearly the full amount
constexpr int ATTACKER_SCALE[8] = {0, 0, 50, 75, 88, 94, 97, 99};

// non-linear safety table (Chess Programming Wiki, King Safety)
constexpr int SAFETY_TABLE[100] = {
      0,   0,   1,   2,   3,   5,   7,   9,  12,  15,
     18,  22,  26,  30,  35,  39,  44,  50,  56,  62,
     68,  75,  82,  85,  89,  97, 105, 113, 122, 131,
    140, 150, 169, 180, 191, 202, 213, 225, 237, 248,
    260, 272, 283, 295, 307, 319, 330, 342, 354, 366,
    377, 389, 401, 412, 424, 436, 448, 459, 471, 483,
    494, 500, 500, 500, 500, 500, 500, 500, 500, 500,
    500, 500, 500, 500, 500, 500, 500, 500, 500, 500,
    500, 500, 500, 500, 500, 500, 500, 500, 500, 500,
    500, 500, 500, 500, 500, 500, 500, 500, 500, 500
};

// tropism: centipawns per step closer to the enemy king (P N B R Q K)
constexpr int TROPISM_WEIGHT[6] = {0, 2, 1, 1, 3, 0};

// mobility: centipawns per safe square above/below a typical count
constexpr int MOBILITY_WEIGHT[6] = {0, 4, 4, 2, 1, 0};
constexpr int MOBILITY_CENTER[6] = {0, 4, 6, 7, 13, 0};

constexpr int ROOK_OPEN_FILE      = 25;
constexpr int ROOK_SEMI_OPEN_FILE = 12;
constexpr int ROOK_NEAR_KING_FILE = 12;   // extra if the (semi-)open file is next to the enemy king
constexpr int ON_SEVENTH          = 20;

// pawn storm bonus by relative rank (index = relative rank 1..8)
constexpr int PAWN_STORM[9] = {0, 0, 0, 0, 6, 12, 20, 0, 0};

// game phase weights by piece type (max phase = 24)
constexpr int PHASE_WEIGHT[6] = {0, 1, 1, 2, 4, 0};
constexpr int MAX_PHASE = 24;

constexpr uint64_t FILE_A_MASK = 0x0101010101010101ULL;
constexpr uint64_t FILE_H_MASK = 0x8080808080808080ULL;
constexpr uint64_t WHITE_SEVENTH = 0x000000000000FF00ULL;   // rank 7 (square 0 = a8)
constexpr uint64_t BLACK_SEVENTH = 0x00FF000000000000ULL;   // rank 2
constexpr uint64_t WHITE_EIGHTH  = 0x00000000000000FFULL;
constexpr uint64_t BLACK_EIGHTH  = 0xFF00000000000000ULL;

inline int chebyshev(int a, int b)
{
    int df = std::abs(a % 8 - b % 8);
    int dr = std::abs(a / 8 - b / 8);
    return std::max(df, dr);
}

// relative rank (1..8) of a square from colour c's point of view (0 = white)
inline int relativeRank(int square, int c)
{
    return c == 0 ? 8 - square / 8 : square / 8 + 1;
}

} // namespace

int Search::evaluate(const Chessboard &board) const
{
    // returns an evaluation score relative to white
    // the sign of the score will be made correct in the negamax function
    static constexpr int pieceValues[6] = {0, 300, 320, 500, 900, 0};
    // pawns are slightly cheaper in the middlegame, so the engine is more
    // willing to give one up for activity / an attack
    static constexpr int PAWN_MG = 85;
    static constexpr int PAWN_EG = 105;

    uint64_t bitboards[12];
    uint64_t pieces[2] = {0, 0};
    int phase = 0;
    for (int i = 0; i < 12; ++i)
    {
        bitboards[i] = board.getBitboard(i);
        pieces[i / 6] |= bitboards[i];
        phase += popcount(bitboards[i]) * PHASE_WEIGHT[i % 6];
    }
    if (phase > MAX_PHASE) phase = MAX_PHASE;
    const uint64_t occupied = pieces[0] | pieces[1];

    const int pawnValue = (PAWN_MG * phase + PAWN_EG * (MAX_PHASE - phase)) / MAX_PHASE;

    const uint64_t pawnAttacks[2] = {
        ((bitboards[wPawn] & ~FILE_A_MASK) >> 9) | ((bitboards[wPawn] & ~FILE_H_MASK) >> 7),
        ((bitboards[bPawn] & ~FILE_A_MASK) << 7) | ((bitboards[bPawn] & ~FILE_H_MASK) << 9)
    };

    const int kingSquare[2] = {lsbIndex(bitboards[wKing]), lsbIndex(bitboards[bKing])};

    // king zone: squares around the king plus the row in front of that ring
    // (toward the attacker)
    uint64_t kingZone[2] = {0, 0};
    for (int c = 0; c < 2; ++c)
    {
        if (kingSquare[c] >= 64) continue;
        uint64_t ring = board.kingAttacksFrom(kingSquare[c]) | (1ULL << kingSquare[c]);
        kingZone[c] = ring | (c == 0 ? ring >> 8 : ring << 8);
    }

    int material = 0;      // material + piece-square tables (white relative)
    int activity[2] = {0, 0};  // mobility, tropism, rook files, 7th rank, storm (per side, mg)
    int attackScore[2] = {0, 0};  // king attack per attacking side

    for (int c = 0; c < 2; ++c)
    {
        const int sign = c == 0 ? 1 : -1;
        const int them = 1 - c;
        const int enemyKing = kingSquare[them];
        const uint64_t mobilityArea = ~pieces[c] & ~pawnAttacks[them];

        int attackers = 0;
        int attackUnits = 0;

        for (int type = 0; type < 6; ++type)
        {
            const int piece = c * 6 + type;
            uint64_t bb = bitboards[piece];

            if (type == 0) material += sign * popcount(bb) * pawnValue;
            else           material += sign * popcount(bb) * pieceValues[type];

            while (bb)
            {
                int square = lsbIndex(bb);
                bb &= bb - 1;

                int pstSquare = c == 0 ? square : (square ^ 56);
                if (type == 0 || type == 5)
                {
                    // pawns and king: blend from the middlegame table to the
                    // endgame table as pieces come off
                    const int* endgameTable = type == 0 ? pawnEndgameTable : kingEndgameTable;
                    material += sign * (middlegameTables[type][pstSquare] * phase
                                      + endgameTable[pstSquare] * (MAX_PHASE - phase)) / MAX_PHASE;
                }
                else
                {
                    material += sign * middlegameTables[type][pstSquare];
                }

                if (type == 0 || type == 5) continue;

                uint64_t attacks = 0;
                if (type == 1) attacks = board.knightAttacksFrom(square);
                if (type == 2 || type == 4) attacks |= board.bishopAttacksFrom(square, occupied);
                if (type == 3 || type == 4) attacks |= board.rookAttacksFrom(square, occupied);

                // mobility
                int mobility = popcount(attacks & mobilityArea);
                activity[c] += (mobility - MOBILITY_CENTER[type]) * MOBILITY_WEIGHT[type];

                if (enemyKing >= 64) continue;

                // king zone attacks
                uint64_t zoneHits = attacks & kingZone[them];
                if (zoneHits)
                {
                    ++attackers;
                    attackUnits += ATTACK_WEIGHT[type] * popcount(zoneHits);
                }

                // tropism
                activity[c] += TROPISM_WEIGHT[type] * (7 - chebyshev(square, enemyKing));

                // rooks: open files, files near the enemy king, 7th rank
                if (type == 3)
                {
                    uint64_t fileMask = FILE_A_MASK << (square % 8);
                    bool noOwnPawns   = !(fileMask & bitboards[c * 6 + 0]);
                    bool noEnemyPawns = !(fileMask & bitboards[them * 6 + 0]);
                    if (noOwnPawns)
                    {
                        activity[c] += noEnemyPawns ? ROOK_OPEN_FILE : ROOK_SEMI_OPEN_FILE;
                        if (std::abs(square % 8 - enemyKing % 8) <= 1)
                            activity[c] += ROOK_NEAR_KING_FILE;
                    }
                }

                if (type == 3 || type == 4)
                {
                    uint64_t seventh = c == 0 ? WHITE_SEVENTH : BLACK_SEVENTH;
                    uint64_t eighth  = c == 0 ? WHITE_EIGHTH  : BLACK_EIGHTH;
                    if (((1ULL << square) & seventh) &&
                        ((bitboards[them * 6 + 5] & eighth) || (bitboards[them * 6 + 0] & seventh)))
                        activity[c] += ON_SEVENTH;
                }
            }
        }

        // pawn storm: only when the kings are on opposite wings
        if (enemyKing < 64 && kingSquare[c] < 64 &&
            std::abs(kingSquare[c] % 8 - enemyKing % 8) >= 3)
        {
            uint64_t pawns = bitboards[c * 6 + 0];
            while (pawns)
            {
                int square = lsbIndex(pawns);
                pawns &= pawns - 1;
                if (std::abs(square % 8 - enemyKing % 8) <= 1)
                    activity[c] += PAWN_STORM[relativeRank(square, c)];
            }
        }

        // convert attack units into a non-linear king attack score
        bool hasQueen = bitboards[c * 6 + 4] != 0;
        int units = attackUnits * ATTACKER_SCALE[std::min(attackers, 7)] / 100;
        if (!hasQueen) units /= 2;
        attackScore[c] = SAFETY_TABLE[std::min(units, 99)];
    }

    // asymmetric weighting: the engine values its own attack more
    const int engine = engineColour == WHITE ? 0 : 1;
    int attack[2];
    for (int c = 0; c < 2; ++c)
        attack[c] = attackScore[c] * (c == engine ? OWN_ATTACK_PERCENT : OPP_ATTACK_PERCENT) / 100;

    int middlegame = (activity[0] - activity[1]) + (attack[0] - attack[1]);
    middlegame += (engine == 0 ? 1 : -1) * AGGRESSION_BONUS;

    return material + middlegame * phase / MAX_PHASE;
}

int Search::negamax(Chessboard& board, int depth, int alpha, int beta)
{
    ++nodes;

    if ((nodes & 2047ULL) == 0 && shouldStop())
    {
        searchStopped = true;
        return 0;
    }

    if (board.isDrawn())
    {
        return 0;
    }

    // depth limit
    if (depth <= 0)
    {
        return quiesce(board, alpha, beta);
    }

    Move moves[256];
    int numMoves;
    board.pseudoMoves(moves, numMoves);

    // sort moves to search promotions/captures first
    orderMoves(board, moves, numMoves);

    int legalMoves = 0;

    for (int i = 0; i < numMoves; ++i)
    {
        board.move(moves[i]);

        bool illegal;

        if (board.getTurn() == WHITE)
        {
            illegal = board.isAttacked(
                board.bKingSquare(),
                WHITE
            );
        }
        else
        {
            illegal = board.isAttacked(
                board.wKingSquare(),
                BLACK
            );
        }

        if (!illegal)
        {
            ++legalMoves;

            int score = -negamax(board, depth - 1, -beta, -alpha);

            if (score > alpha)
            {
                alpha = score;
            }
        }

        board.undo();
        
        if (searchStopped) {
                return 0;
        }        

        if (alpha >= beta) break;
    }

    if (legalMoves == 0)
    {
        bool inCheck;

        if (board.getTurn() == WHITE)
        {
            inCheck = board.isAttacked(
                board.wKingSquare(),
                BLACK
            );
        }
        else
        {
            inCheck = board.isAttacked(
                board.bKingSquare(),
                WHITE
            );
        }

        if (inCheck)
        {
            return -100000 - depth;
        }

        return 0; // stalemate
    }

    return alpha;
}

int Search::quiesce(Chessboard& board, int alpha, int beta) {
    // increment nodes
    ++nodes;

    if ((nodes & 2047ULL) == 0 && shouldStop())
    {
        searchStopped = true;
        return 0;
    }

    if (board.isDrawn())
    {
        return 0;
    }

    // make sure we're not in check first
    bool inCheck;
    if (board.getTurn() == WHITE) {
        inCheck = board.isAttacked(board.wKingSquare(), BLACK);
    }
    else {
        inCheck = board.isAttacked(board.bKingSquare(), WHITE);
    }

    // stand pat
    if (!inCheck) {
        int staticEval;
        if (board.getTurn() == WHITE) {
            staticEval = evaluate(board);
        }
        else {
            staticEval = -evaluate(board);
        }

        if (staticEval >= beta) {
            return staticEval;
        }

        if (staticEval >= alpha) {
            alpha = staticEval;
        }
    }

    Move moves[256];
    int numMoves;
    board.pseudoMoves(moves, numMoves);

    if (!inCheck)
    {
        int tacticalMoves = 0;

        for (int i = 0; i < numMoves; ++i)
        {
            if (board.isCapture(moves[i]) ||
                moves[i].promotion != EMPTY)
            {
                moves[tacticalMoves] = moves[i];
                ++tacticalMoves;
            }
        }

        numMoves = tacticalMoves;
    }

    orderMoves(board, moves, numMoves);

    int legalMoves = 0;

    for (int i = 0; i < numMoves; ++i) {
        if (!inCheck && !board.isCapture(moves[i]) && moves[i].promotion == EMPTY) {
            continue;
        }

        board.move(moves[i]);
        bool illegal;

        if (board.getTurn() == WHITE)
            illegal = board.isAttacked(board.bKingSquare(), WHITE);
        else
            illegal = board.isAttacked(board.wKingSquare(), BLACK);

        if (!illegal)
        {
            ++legalMoves;

            int score = -quiesce(board, -beta, -alpha);

            board.undo();

            if (searchStopped) {
                return 0;
            }

            if (score >= beta)
                return score;

            if (score > alpha)
                alpha = score;
        }
        else
        {
            board.undo();
        }
    }

    if (inCheck && legalMoves == 0) {
        return -100000;
    }

    return alpha;
}

SearchResult Search::searchRoot(Chessboard& board, int depth, const Move& preferredMove) 
{
    static int NEGATIVE_INFINITY = -1000000;
    static int POSITIVE_INFINITY = 1000000;

    Move moves[256];
    int numMoves;

    board.pseudoMoves(moves, numMoves);

    orderMoves(board, moves, numMoves);
    moveToFront(moves, numMoves, preferredMove);

    Move bestMove = {64, 64, EMPTY};
    int alpha = NEGATIVE_INFINITY;
    bool foundMove = false;

    for (int i = 0; i < numMoves; ++i)
    {
        if (shouldStop())
        {
            searchStopped = true;
            break;
        }

        board.move(moves[i]);

        bool illegal;

        if (board.getTurn() == WHITE)
        {
            illegal = board.isAttacked(board.bKingSquare(), WHITE);
        }
        else
        {
            illegal = board.isAttacked(board.wKingSquare(), BLACK);
        }

        int score = 0;

        if (!illegal)
        {
            score = -negamax(board, depth - 1, -POSITIVE_INFINITY, -alpha);
        }

        board.undo();

        if (searchStopped) {
            break;
        }

        if (!illegal && (!foundMove || score > alpha)) {
            alpha = score;
            bestMove = moves[i];
            foundMove = true;
        }

    }

    if (!foundMove)
    {
        return {
            {64, 64, EMPTY}, 0, false};
    }

    return {
        bestMove, alpha, true};
}

Move Search::findBestMove(Chessboard& board, int maximumDepth, int timeLimit)
{
    searchStopped = false;
    nodes = 0;
    engineColour = board.getTurn();
    completedDepth = 0;
    bestScore = 0;

    timeLimitEnabled = timeLimit > 0;

    if (timeLimitEnabled) {
        deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeLimit);
    }

    Move bestMove = {64, 64, EMPTY};

    // generate a fallback move just in case engine can't complete depth 1
    Move fallbackMoves[256];
    int numFallbackMoves;

    board.pseudoMoves(fallbackMoves, numFallbackMoves);

    for (int i = 0; i < numFallbackMoves; ++i)
    {
        board.move(fallbackMoves[i]);

        bool illegal;

        if (board.getTurn() == WHITE)
        {
            // Black just moved
            illegal = board.isAttacked(board.bKingSquare(), WHITE);
        }
        else
        {
            // White just moved
            illegal = board.isAttacked(board.wKingSquare(), BLACK);
        }

        board.undo();

        if (!illegal)
        {
            bestMove = fallbackMoves[i];
            break;
        }
    }

    for (int currentDepth = 1; currentDepth <= maximumDepth; ++currentDepth)
    {
        SearchResult result = searchRoot(board, currentDepth, bestMove);

        if (searchStopped)
            break;

        if (!result.foundMove)
            break;

        bestMove = result.move;
        completedDepth = currentDepth;
        bestScore = result.score;

        /* std::cerr << "Completed depth: " << currentDepth
                  << " score: " << result.score
                  << " nodes: " << nodes
                  << '\n'; */
    }

    return bestMove;
}

int Search::getCompletedDepth() const
{
    return completedDepth;
}

int Search::getBestScore() const
{
    return bestScore;
}

bool Search::shouldStop()
{
    if (stopRequested.load(std::memory_order_relaxed))
        return true;

    return timeLimitEnabled && std::chrono::steady_clock::now() >= deadline;
}

void Search::stop()
{
    stopRequested.store(true, std::memory_order_relaxed);
}

void Search::resetStop()
{
    stopRequested.store(false, std::memory_order_relaxed);
}

uint64_t Search::getNodes() const
{
    return nodes;
}

