# Rashbot Benchmarks

This directory tracks Rashbot's playing-strength and performance tests.

## Testing methodology

- Matches are run with [fastchess](https://github.com/Disservin/fastchess) at **30+0.3**, on the same machine every time (an Apple M3 with 4 performance and 4 efficiency cores, running 4 games at once).
- Rashbot plays fixed, rated opponents listed in `opponents.json` (currently Stockfish 19 limited with `UCI_Elo 1800`). Its estimated rating is the opponent's rating plus the measured Elo difference, so it is only as accurate as Stockfish's own Elo calibration. It is best used to compare Rashbot versions against each other.
- Openings come from Stockfish's standard [`8moves_v3`](https://github.com/official-stockfish/books) book: 34,700 balanced 8-move openings. A fixed seed means every version gets the same openings in the same order. Each opening is played twice with colours reversed.
- `rashbot bench` is run three times per version and the median nodes per second is kept. Versions before v1.1 have no `bench` command, so those columns are blank for them.
- Elo estimates are approximate: 200 games still gives a 95% margin of roughly ±50 Elo, so two versions within about 50 Elo of each other cannot be reliably told apart by one match each.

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

All matches: 200 games at 30+0.3 against Stockfish 19 (`UCI_Elo 1800`), `8moves_v3` openings with seed 1, 4 games at once, on an Apple M3.

| Version | W-D-L | Score | Elo difference | Estimated Elo | Decisive | Avg length | Avg depth | Game nps | Bench nps |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| v1.1 | 114-7-79 | 58.8% | +61 ±50 | **1861 ±50** | 96.5% | 109 plies | 6.4 | 3.75M | 3.42M |
| benchmark-v1 | 98-13-89 | 52.2% | +16 ±47 | 1816 ±47 | 93.5% | 118 plies | 6.8 | 5.74M | n/a |

- **Game nps** is Rashbot's median nodes per second during the match games, with 4 games running at once. **Bench nps** is from `rashbot bench` on its own. The two are not directly comparable.
- The full data, including commits and test conditions, is in `results.csv`. The games are in `games/` and the fastchess output and per-run summaries are in `logs/`.
- `games/benchmark-v1-20261011-vs-sf1800.pgn` is an earlier 50-game run of benchmark-v1 made without an opening book (16-6-28, 1715 ±104). It is kept for reference but is not comparable with the runs above and is not in `results.csv`.

## Version notes

### v1.1

An attack-focused evaluation. The search is unchanged.

- King safety: attack units on each king's zone, scaled by the number of attacking pieces. Rashbot's own attacks are weighted 1.5x the opponent's, which makes it prefer attacking positions.
- Piece mobility and king tropism (pieces close to the enemy king)
- Rooks on open and semi-open files, on files near the enemy king, and on the 7th rank
- Pawn storms against a king castled on the opposite side
- Middlegame and endgame evaluation blended by game phase, including separate endgame piece-square tables for the king and pawns
- `bench` command for a reproducible speed test

Compared with benchmark-v1 on the same 200 openings, v1.1 scored 117.5 points to 104.5 (+6.6 percentage points, about +45 Elo). Opening by opening, it did better on 38 of the 100 pairs, the same on 32 and worse on 30. This match alone is not statistically conclusive, as the two estimates' margins overlap. A separate direct match between the two evaluations also favoured v1.1.

The new evaluation is about 35% slower per node (3.75M vs 5.74M nps in games), so v1.1 searches slightly shallower (6.4 vs 6.8 average depth) and is still stronger. Average depth is now the main limit: the search has no transposition table, null-move pruning or late move reductions yet.

### benchmark-v1

Initial benchmarked version containing:

- Bitboard move generation
- Alpha-beta negamax
- Iterative deepening
- Quiescence search
- Move ordering
- Material and piece-square evaluation
- UCI time management