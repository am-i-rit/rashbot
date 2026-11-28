# Rashbot Benchmarks

This directory tracks Rashbot's playing-strength and performance tests.

## Testing methodology

- Matches are run with [fastchess](https://github.com/Disservin/fastchess) at **30+0.3**, on the same machine every time (an Apple M3, 4 games at once, one per performance core).
- Rashbot plays fixed, rated opponents listed in `opponents.json` (currently Stockfish 19 limited to 1800 Elo). Its estimated rating is the opponent's rating plus the measured Elo difference.
- Openings come from Stockfish's standard [`8moves_v3`](https://github.com/official-stockfish/books) book: 34,700 balanced 8-move openings. A fixed seed means every version gets the same openings in the same order. Each opening is played twice with colours reversed.
- `rashbot bench` is run three times per version and the median nodes per second is kept.
- Elo estimates from small samples are approximate: 200 games still gives roughly ±45 Elo.

## Running a benchmark

Requirements: Python 3, CMake, fastchess, and the opponents' engines (for example `brew install stockfish`). fastchess is looked up from `--fastchess`, then `$FASTCHESS`, then `PATH`, then `~/fastchess/fastchess`.

Benchmark a tag (the usual case, after tagging a release):

```sh
python3 benchmarks/run_benchmark.py v1.2
```

Benchmark the current files, including uncommitted changes, without recording them:

```sh
python3 benchmarks/run_benchmark.py --working-tree --no-record
```

Quick smoke test (a few fast games, to check everything works):

```sh
python3 benchmarks/run_benchmark.py --working-tree --games 4 --tc 2+0.02 --no-record
```

The script builds the chosen version in Release mode in a temporary checkout, runs `bench`, plays every opponent, and then:

- appends one row per opponent to `results.csv`,
- saves the games to `games/` and the fastchess output plus a Markdown summary to `logs/`.

At 30+0.3, a 200-game match takes about 1.25 hours, so run it with the Mac plugged in, under `caffeinate -i` so it doesn't sleep:

```sh
caffeinate -i python3 benchmarks/run_benchmark.py v1.2
```

Useful options: `--games N` (per opponent, default 200), `--only NAME` (one opponent), `--notes "..."`, `--concurrency N` (default 4). Run with `--help` for the full list.

### Adding an opponent

Add an entry to `opponents.json` with its command, UCI options and rating. Keep opponents fixed once they are in use: changing an opponent's version or settings makes later results incomparable with earlier ones. The exact engine version is recorded in the `opponent_version` column so changes are visible.

### What is recorded

| Column | Meaning |
| --- | --- |
| `elo_difference`, `elo_error` | Elo vs that opponent and its 95% margin, as reported by fastchess |
| `estimated_elo` | opponent rating + Elo difference |
| `decisive_percent` | share of games that were not draws |
| `avg_plies` | average game length in plies (half-moves) |
| `avg_depth` | Rashbot's average search depth per move in the games |
| `game_nps` | Rashbot's median nodes per second during the games |
| `bench_nodes`, `bench_nps` | from `rashbot bench`: deterministic node count (changes only when search/eval changes) and median nodes per second |
| `hardware`, `opponent_version`, `openings`, `concurrency` | test conditions, so results can be compared fairly |

## Results

| Version | Opponent | Games | W-D-L | Score | Elo difference | Estimated Elo | Decisive | Avg depth | Game nps | Bench nps |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| benchmark-v1 | Stockfish (1800) | 200 | 98-13-89 | 52.2% | +15.7 ±46.6 | **1816 ±47** | 93.5% | 6.8 | 5.74M | N/A (no bench in this version) |
| v1.1 | Stockfish 19 (1800) | 200 | 114-7-79 | 58.8% | +61 ±50 | **1861 ±50** | 96.5% | 6.4 | 3.75M | 3.42M |


All matches are 30+0.3. The full data is in `results.csv`. benchmark-v1 was run before the current script existed (50 games, with no openings book or speed data recorded), so it is less reliable than later rows.

## Version notes

### v1.1

Attack-focused evaluation (no search changes):

- King-safety attack units on the king zone, scaled by the number of attackers, with Rashbot's own attacks weighted 1.5× the opponent's
- Mobility, king tropism, and rooks on open/semi-open files, near the enemy king and on the 7th rank
- Pawn storms against an opposite-side castled king
- Middlegame/endgame tapering by game phase, with blended king and pawn piece-square tables
- `bench` UCI command

Result: +146 Elo over benchmark-v1 against the same opponent, with only 7 draws in 200 games. Average search depth (6.4) is the main limit, since there is still no transposition table, null-move pruning or late move reductions.

### benchmark-v1

Initial benchmarked version containing:

- Bitboard move generation
- Alpha-beta negamax
- Iterative deepening
- Quiescence search
- Move ordering
- Material and piece-square evaluation
- UCI time management