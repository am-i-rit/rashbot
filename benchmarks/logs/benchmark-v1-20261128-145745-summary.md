# Benchmark: benchmark-v1

- Commit: `8c05f6b286fd67a5d8da00f4c46c30082f26bb85`
- Date: 2026-11-28
- Hardware: Apple M3
- Time control: 30+0.3, concurrency 4, openings `8moves_v3.pgn` (seed 1)
- Bench: n/a nodes, n/a nps (median of 3)

### vs Stockfish1800 (Stockfish 19, rated 1800)

| Metric | Value |
|---|---|
| Games (W-D-L) | 200 (98-13-89) |
| Score | 52.2% |
| Elo difference | 15.7 ± 46.6 |
| Estimated rating | 1816 ± 47 |
| Decisive games | 93.5% |
| Average game length | 118.2 plies |
| Average search depth | 6.8 |
| Median in-game nps | 5738157 |
| Terminations | normal: 200 |

PGN: `benchmarks/games/benchmark-v1-20261128-145745-vs-Stockfish1800.pgn`, log: `benchmarks/logs/benchmark-v1-20261128-145745-vs-Stockfish1800.log`
