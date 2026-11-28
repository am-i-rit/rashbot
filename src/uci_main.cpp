#include "uci.h"
#include <cstdlib>
#include <string>

int main(int argc, char* argv[])
{
    UCI uci;

    // "rashbot bench [depth]" runs the benchmark and exits, for scripts
    if (argc >= 2 && std::string(argv[1]) == "bench")
    {
        int depth = argc >= 3 ? std::atoi(argv[2]) : UCI::DEFAULT_BENCH_DEPTH;
        uci.bench(depth > 0 ? depth : UCI::DEFAULT_BENCH_DEPTH);
        return 0;
    }

    uci.run();

    return 0;
}
