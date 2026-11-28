#pragma once

#include <string>
#include <thread>
#include "chessboard.h"
#include "search.h"


class UCI
{
private:
    Chessboard board;
    Search search;

    Move parseMove(const std::string& text);
    std::string moveToString(const Move& move) const;

    void setPosition(const std::string& command);
    void go(const std::string& command);

    std::thread searchThread;

    void stopSearch();

    

public:
    void run();

    // search a fixed set of positions to a fixed depth and report total
    // nodes, time and nodes per second. the node count is deterministic, so
    // it acts as a signature of the search/eval behaviour
    static constexpr int DEFAULT_BENCH_DEPTH = 6;
    void bench(int depth);

    ~UCI();

};