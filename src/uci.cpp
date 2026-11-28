#include "uci.h"
#include <iostream>
#include <sstream>
#include <algorithm>

Move UCI::parseMove(const std::string& text)
{
    if (text.size() != 4 && text.size() != 5)
    {
        return {64, 64, EMPTY};
    }

    int fromFile = text[0] - 'a';
    int fromRank = text[1] - '0';
    int toFile = text[2] - 'a';
    int toRank = text[3] - '0';

    if (fromFile < 0 || fromFile > 7 ||
        toFile < 0 || toFile > 7 ||
        fromRank < 1 || fromRank > 8 ||
        toRank < 1 || toRank > 8)
    {
        return {64, 64, EMPTY};
    }

    Move move;

    move.from = (8 - fromRank) * 8 + fromFile;
    move.to = (8 - toRank) * 8 + toFile;
    move.promotion = EMPTY;

    if (text.size() == 5)
    {
        bool white = board.getTurn() == WHITE;

        switch (text[4])
        {
            case 'q':
                move.promotion = white ? wQueen : bQueen;
                break;

            case 'r':
                move.promotion = white ? wRook : bRook;
                break;

            case 'b':
                move.promotion = white ? wBishop : bBishop;
                break;

            case 'n':
                move.promotion = white ? wKnight : bKnight;
                break;

            default:
                return {64, 64, EMPTY};
        }
    }

    return move;
}

std::string UCI::moveToString(const Move& move) const
{
    if (move.from >= 64 || move.to >= 64)
    {
        return "0000";
    }

    std::string text;

    text += static_cast<char>('a' + move.from % 8);
    text += static_cast<char>('8' - move.from / 8);
    text += static_cast<char>('a' + move.to % 8);
    text += static_cast<char>('8' - move.to / 8);

    switch (move.promotion)
    {
        case wQueen:
        case bQueen:
            text += 'q';
            break;

        case wRook:
        case bRook:
            text += 'r';
            break;

        case wBishop:
        case bBishop:
            text += 'b';
            break;

        case wKnight:
        case bKnight:
            text += 'n';
            break;
    }

    return text;
}

void UCI::setPosition(const std::string& command)
{
    std::istringstream input(command);

    std::string token;
    std::string positionType;

    input >> token;        // "position"
    input >> positionType; // "startpos" or "fen"

    if (positionType == "startpos")
    {
        board.reset();
    }
    else if (positionType == "fen")
    {
        std::string fen;
        std::string field;

        for (int i = 0; i < 6; ++i)
        {
            if (!(input >> field))
            {
                std::cerr << "Invalid FEN command\n";
                return;
            }

            if (i > 0)
            {
                fen += ' ';
            }

            fen += field;
        }

        if (!board.loadFEN(fen))
        {
            std::cerr << "Invalid FEN\n";
            return;
        }
    }
    else
    {
        std::cerr << "Invalid position command\n";
        return;
    }

    // there may be no moves after the position
    if (!(input >> token))
    {
        return;
    }

    if (token != "moves")
    {
        std::cerr << "Expected moves after position\n";
        return;
    }

    // apply every move listed after "moves"
    while (input >> token)
    {
        Move move = parseMove(token);

        if (move.from >= 64 || !board.isLegal(move))
        {
            std::cerr << "Invalid UCI move: "
                      << token << '\n';
            return;
        }

        board.move(move);
    }
}

void UCI::go(const std::string& command)
{
    std::istringstream input(command);
    std::string token;

    int wtime = -1;
    int btime = -1;
    int winc = 0;
    int binc = 0;
    int moveTime = -1;
    int depth = 64;
    int movesToGo = 30;

    input >> token; // "go"

    while (input >> token)
    {
        if (token == "depth")
            input >> depth;
        else if (token == "movetime")
            input >> moveTime;
        else if (token == "wtime")
            input >> wtime;
        else if (token == "btime")
            input >> btime;
        else if (token == "winc")
            input >> winc;
        else if (token == "binc")
            input >> binc;
        else if (token == "movestogo")
            input >> movesToGo;
    }

    if (moveTime < 0)
    {
        int remaining =
            board.getTurn() == WHITE ? wtime : btime;

        int increment =
            board.getTurn() == WHITE ? winc : binc;

        if (remaining >= 0)
        {
            moveTime = std::max(1, remaining / movesToGo + increment / 2);

            int reserve = std::max(50, remaining / 20);

            moveTime = std::min(
                moveTime,
                std::max(1, remaining - reserve)
            );
        }
    }

    // stop search before starting new thread
    stopSearch();
    search.resetStop();

    searchThread = std::thread([this, depth, moveTime]()
    {
        auto start = std::chrono::steady_clock::now();

        Move bestMove = search.findBestMove(board, depth, moveTime);

        std::uint64_t nodes = search.getNodes();

        auto elapsed =
                std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        
        std::uint64_t nps = 0;
        if (elapsed > 0) {
            nps = (nodes * 1000ULL) / (static_cast<std::uint64_t>(elapsed));
        }

        std::cout << "info depth " << search.getCompletedDepth()
                << " score cp " << search.getBestScore() 
                << " nodes " << nodes
                << " time " << elapsed
                << " nps " << nps
                << " pv " << moveToString(bestMove)
                << '\n';

        std::cout << "bestmove "
                << moveToString(bestMove)
                << std::endl;
    });
}

void UCI::run()
{
    std::string command;

    while (std::getline(std::cin, command))
    {
        if (command == "uci")
        {
            std::cout << "id name Rashbot\n";
            std::cout << "id author Amrit B.\n";
            std::cout << "uciok" << std::endl;
        }
        else if (command == "isready")
        {
            std::cout << "readyok" << std::endl;
        }
        else if (command == "ucinewgame")
        {
            stopSearch();
            board.reset();
        }
        else if (command.rfind("position ", 0) == 0)
        {
            stopSearch();
            setPosition(command);
        }
        else if (command.rfind("go", 0) == 0)
        {
            go(command);
        }
        else if (command == "bench" || command.rfind("bench ", 0) == 0)
        {
            std::istringstream input(command);
            std::string token;
            int depth = DEFAULT_BENCH_DEPTH;
            input >> token;
            if (!(input >> depth) || depth <= 0) depth = DEFAULT_BENCH_DEPTH;
            bench(depth);
        }
        else if (command == "stop")
        {
            stopSearch();
        }
        else if (command == "quit")
        {
            stopSearch();
            break;
        }
    }

    stopSearch();
}

void UCI::bench(int depth)
{
    // fixed positions: openings, sharp middlegames and endgames
    static const char* BENCH_POSITIONS[] = {
        "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
        "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
        "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
        "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
        "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
        "r1bq1rk1/pppn1ppp/4p3/3pP3/1b1P4/2NB1N2/PPP2PPP/R2QK2R w KQ - 0 9",
        "r2q1rk1/pp2bppp/2n1pn2/3p4/3P4/2PBPN2/PP1N1PPP/R2QK2R w KQ - 0 10",
        "2kr3r/ppp2ppp/2n1bq2/4p3/4P3/2NP1Q2/PPP1BPPP/R4RK1 b - - 0 12",
        "rnbq1rk1/ppp1ppbp/3p1np1/8/2PPP3/2N2N2/PP2BPPP/R1BQK2R b KQ - 3 6",
        "3r2k1/pp3pp1/2p4p/8/3P4/2P4P/PP3PP1/4R1K1 w - - 0 1",
        "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
        "8/5pk1/6p1/8/8/1P6/P4K2/8 w - - 0 1",
        "8/8/8/3k4/8/8/4PP2/6K1 w - - 0 1",
    };
    static const int NUM_POSITIONS = sizeof(BENCH_POSITIONS) / sizeof(BENCH_POSITIONS[0]);

    stopSearch();

    std::uint64_t totalNodes = 0;
    std::int64_t totalMs = 0;

    for (int i = 0; i < NUM_POSITIONS; ++i)
    {
        board.loadFEN(BENCH_POSITIONS[i]);
        search.resetStop();

        auto start = std::chrono::steady_clock::now();
        Move bestMove = search.findBestMove(board, depth, 0);
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start).count();

        totalNodes += search.getNodes();
        totalMs += elapsed;

        std::cout << "Position " << (i + 1) << "/" << NUM_POSITIONS
                  << ": bestmove " << moveToString(bestMove)
                  << " score cp " << search.getBestScore()
                  << " nodes " << search.getNodes()
                  << " time " << elapsed << '\n';
    }

    // leave the engine in a clean state
    board.reset();

    std::uint64_t nps = totalMs > 0 ? totalNodes * 1000ULL / static_cast<std::uint64_t>(totalMs) : 0;

    std::cout << "===========================\n"
              << "Depth           : " << depth << '\n'
              << "Total time (ms) : " << totalMs << '\n'
              << "Nodes searched  : " << totalNodes << '\n'
              << "Nodes/second    : " << nps << std::endl;
}

void UCI::stopSearch() {
    search.stop();

    if (searchThread.joinable())
    {
        searchThread.join();
    }
}

UCI::~UCI()
{
    stopSearch();
}