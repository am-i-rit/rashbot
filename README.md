# Rashbot

Rashbot is a chess engine written from scratch in C++. It includes a UCI-compatible engine for chess interfaces and Lichess, plus an SDL3 graphical interface for playing locally.

The project is named after Rashid Nezhmetdinov. Its long-term goal is to combine solid search with an aggressive, tactical playing style inspired by his games.

## Features

### Board and move generation

- Bitboard representation with separate bitboards for all 12 piece types
- State stack for efficient make-and-undo operations
- Pseudo-legal move generation followed by king-safety validation
- Castling, en passant, captures, and all four promotion choices
- Check, checkmate, and stalemate detection
- FEN position loading
- Fifty-move, threefold-repetition, and insufficient-material draw detection
- Fixed-seed Zobrist hashing for position identification and repetition detection
- Perft and perft-divide testing

### Search and evaluation

- Negamax search with alpha-beta pruning
- Iterative deepening
- Quiescence search for tactically unstable leaf positions
- Move ordering for improved alpha-beta efficiency
- Mate-distance scoring
- Node counting
- Search deadlines and externally requested cancellation

The evaluation is tuned to play aggressively, in the spirit of Nezhmetdinov:

- Material and piece-square tables, with separate endgame tables for the king and pawns
- King safety based on attacks on each king's surrounding squares, scaled by the number of attacking pieces. Rashbot weights its own attacks 1.5x the opponent's, so it prefers sharp, attacking positions.
- Piece mobility and king tropism (pieces close to the enemy king)
- Rooks on open and semi-open files, on files near the enemy king, and on the 7th rank
- Pawn storms against a king castled on the opposite side
- Middlegame and endgame terms blended by game phase

### Interfaces

- UCI command-line executable: `rashbot`
- SDL3 graphical executable: `rashbot-gui`
- Background UCI search so `stop` and `quit` can interrupt a search
- Time management using UCI clock and increment information
- Compatibility with `lichess-bot`
- `bench` command for a reproducible speed test
- GUI highlights the last move and prints each engine move's depth, evaluation, time, nodes and nodes per second to the terminal

## Perft results

Move generation has been checked against the standard starting-position perft values:

| Depth | Nodes |
| ---: | ---: |
| 1 | 20 |
| 2 | 400 |
| 3 | 8,902 |
| 4 | 197,281 |
| 5 | 4,865,609 |
| 6 | 119,060,324 |

## Building

Rashbot has two executables:

- `rashbot`: the UCI engine. Needs only a C++17 compiler and CMake 3.20 or newer.
- `rashbot-gui`: the SDL3 graphical interface. Also needs SDL3 and SDL3_image.

If SDL3 or SDL3_image cannot be found, CMake skips the GUI with a warning and still builds the engine. Pass `-DRASHBOT_GUI=OFF` to skip the GUI without looking for SDL at all.

Always build in **Release** mode for actual play: the default build is unoptimised and searches several times slower.

### macOS

Install the Xcode command line tools (`xcode-select --install`) and [Homebrew](https://brew.sh), then install the dependencies:

```sh
brew install cmake
```

For the GUI, also install SDL:

```sh
brew install sdl3 sdl3_image
```

Build the engine and the GUI from the repository root:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
```

```sh
cmake --build build
```

To build only the engine, configure with the GUI turned off instead:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRASHBOT_GUI=OFF
```

The executables are `build/rashbot` and `build/rashbot-gui`.

### Windows

Install [Visual Studio 2022](https://visualstudio.microsoft.com/) (the free Community edition is fine) with the **Desktop development with C++** workload. It includes the compiler and CMake. Run the commands below in a **Developer PowerShell for VS 2022**, from the repository root.

**Engine only** (no other dependencies):

```powershell
cmake -S . -B build -DRASHBOT_GUI=OFF
```

```powershell
cmake --build build --config Release
```

**Engine and GUI:** install SDL3 and SDL3_image with [vcpkg](https://vcpkg.io). For example, in `C:\vcpkg`:

```powershell
git clone https://github.com/microsoft/vcpkg C:\vcpkg
```

```powershell
C:\vcpkg\bootstrap-vcpkg.bat
```

```powershell
C:\vcpkg\vcpkg install sdl3 sdl3-image --triplet x64-windows
```

Then configure with the vcpkg toolchain file and build:

```powershell
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake
```

```powershell
cmake --build build --config Release
```

vcpkg copies the SDL DLLs next to `rashbot-gui.exe`, and the build copies the `assets` folder there too, so the GUI can run straight from the build folder.

The executables are `build\Release\rashbot.exe` and `build\Release\rashbot-gui.exe`.

## Running the GUI

macOS:

```sh
./build/rashbot-gui
```

Windows:

```powershell
.\build\Release\rashbot-gui.exe
```

Controls:

- Click a piece and then a destination square to move.
- Press `Space` to flip the board.
- Press `Backspace` to undo a move.
- Press `Escape` to quit.

The engine colour and search depth used by the GUI are currently configured in `main.cpp`.

## Running as a UCI engine

To use Rashbot in a chess GUI such as Cute Chess, Arena or En Croissant, add a new UCI engine and point it at the executable: `build/rashbot` on macOS, or `build\Release\rashbot.exe` on Windows.

To talk to it directly, start it from a terminal.

macOS:

```sh
./build/rashbot
```

Windows:

```powershell
.\build\Release\rashbot.exe
```

A basic manual test is:

```text
uci
isready
ucinewgame
position startpos moves e2e4 e7e5 g1f3
go depth 5
quit
```

Rashbot responds to a completed search with a move such as:

```text
bestmove b8c6
```

The UCI interface supports the core commands needed for play, including:

- `uci`
- `isready`
- `ucinewgame`
- `position startpos ...`
- `position fen ...`
- `go depth ...`
- `go movetime ...`
- Clock-based `go` commands using `wtime`, `btime`, `winc`, and `binc`
- `go infinite`
- `stop`
- `quit`
- `bench` (non-standard; see below)

Pondering and configurable `setoption` parameters are not currently supported.

## Speed benchmark

`bench` searches a fixed set of 13 positions (openings, sharp middlegames and endgames) to a fixed depth and reports the totals:

```text
===========================
Depth           : 6
Total time (ms) : 7522
Nodes searched  : 26781446
Nodes/second    : 3560415
```

Run it from the command line (it exits when done), optionally with a depth (default 6):

```sh
./build/rashbot bench
```

```sh
./build/rashbot bench 7
```

On Windows, use `.\build\Release\rashbot.exe bench`. It can also be sent as a command while the engine is running: `bench` or `bench 7`.

- **Nodes searched** is deterministic: it is identical on every machine and only changes when the search or evaluation changes, so it works as a signature for a version.
- **Nodes/second** depends on the hardware, so only compare it between runs on the same machine, and use a Release build. The example above is from an Apple M3.

## Playing strength

Each release is tested in 200-game matches at 30+0.3 against Stockfish 19 limited to 1800 Elo, using a standard opening book. The current version, v1.1, scores 58.8% (114 wins, 7 draws, 79 losses), an estimated rating of about **1860 ±50**, and only 3.5% of its games are drawn. See [`benchmarks/`](benchmarks/README.md) for the method, full results, and how to run a benchmark.

## Playing on Lichess

You can play against rashbot on Lichess [here](https://lichess.org/@/rashbot), although right now this will only work when my computer is on. In the future I might run it 24/7 on either a Raspberry Pi or Cloud VPS.

## Project structure

| File | Purpose |
| --- | --- |
| `src/main.cpp` | SDL GUI and local human-versus-engine game loop |
| `src/uci_main.cpp` | Entry point for the UCI executable |
| `src/uci.cpp` / `src/uci.h` | UCI command handling, time controls, search-thread management, and `bench` |
| `src/chessboard.cpp` / `src/chessboard.h` | Position state, move generation, legality, FEN loading, hashing, and draw detection |
| `src/search.cpp` / `src/search.h` | Evaluation, move ordering, iterative deepening, alpha-beta search, and quiescence |
| `src/perft.cpp` / `src/perft.h` | Perft and perft-divide tests |
| `src/helper.h` | Bitboard constants and helper functions |
| `assets/` | Piece textures used by the SDL GUI |
| `benchmarks/` | Benchmark script, opponents, opening book, and results |

## Planned improvements

- Transposition table using the existing Zobrist hashes
- Null-move pruning and late move reductions to search deeper
- Faster evaluation (hardware popcount and bit-scan instructions, magic bitboards)
- A custom opening book based primarily on games by Rashid Nezhmetdinov and other attacking players
- Passed-pawn evaluation
- Principal-variation reporting and additional UCI information output
- Multi-thread search
- Optional pondering
- Non-blocking search in the SDL GUI
