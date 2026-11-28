#!/usr/bin/env python3
"""Benchmark a Rashbot version against fixed, rated opponents.

For the chosen version (a tag, commit, or the uncommitted working tree) this:
  1. builds the engine in Release mode in a temporary checkout,
  2. runs `rashbot bench` (deterministic node count + nodes per second),
  3. plays a fastchess match against every opponent in opponents.json,
  4. computes results from the PGNs (Elo, estimated rating, decisive rate,
     game length, search depth, in-game nps, ...),
  5. appends one row per opponent to results.csv and writes a summary.

Uses only the Python standard library. Example:
    python3 benchmarks/run_benchmark.py v1.2
    python3 benchmarks/run_benchmark.py --working-tree --games 20 --tc 5+0.05 --no-record
"""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import json
import math
import os
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
BENCH_DIR = REPO / "benchmarks"

CSV_COLUMNS = [
    "date", "version", "commit", "opponent", "opponent_elo", "time_control",
    "games", "wins", "draws", "losses", "score_percent", "elo_difference",
    "elo_error", "notes",
    # added columns (older rows leave these empty)
    "estimated_elo", "decisive_percent", "avg_plies", "avg_depth", "game_nps",
    "bench_nodes", "bench_nps", "hardware", "opponent_version", "openings",
    "concurrency",
]


# --------------------------------------------------------------------------- helpers

def run(cmd, cwd=None, capture=True, check=True):
    result = subprocess.run(cmd, cwd=cwd, text=True,
                            stdout=subprocess.PIPE if capture else None,
                            stderr=subprocess.STDOUT if capture else None)
    if check and result.returncode != 0:
        output = result.stdout if capture else ""
        sys.exit(f"error: command failed ({result.returncode}): {' '.join(map(str, cmd))}\n{output}")
    return result.stdout if capture else ""


def git(*args):
    return run(["git", *args], cwd=REPO).strip()


def find_fastchess(explicit: str | None) -> str:
    candidates = [explicit, os.environ.get("FASTCHESS"), shutil.which("fastchess"),
                  str(Path.home() / "fastchess" / "fastchess")]
    for c in candidates:
        if c and Path(c).is_file() and os.access(c, os.X_OK):
            return c
    sys.exit("error: fastchess not found. Pass --fastchess PATH, set $FASTCHESS, or put it on PATH.")


def hardware_name() -> str:
    if sys.platform == "darwin":
        try:
            return run(["sysctl", "-n", "machdep.cpu.brand_string"]).strip()
        except SystemExit:
            pass
    return platform.processor() or platform.machine()


def engine_id_name(cmd: str) -> str:
    """Ask a UCI engine for its `id name` (records e.g. the exact Stockfish version)."""
    try:
        out = subprocess.run([cmd], input="uci\nquit\n", text=True, capture_output=True, timeout=10).stdout
    except (OSError, subprocess.TimeoutExpired):
        return ""
    m = re.search(r"^id name (.+)$", out, re.M)
    return m.group(1).strip() if m else ""


def slug(text: str) -> str:
    return re.sub(r"[^A-Za-z0-9._-]+", "-", text).strip("-")


def prepare_openings(path: Path) -> Path:
    """Return the opening book path, extracting it from <name>.zip if only that exists."""
    if path.exists():
        return path
    archive = path.with_name(path.name + ".zip")
    if not archive.exists():
        sys.exit(f"error: opening book not found: {path} (or {archive.name})")
    with zipfile.ZipFile(archive) as z:
        member = next((m for m in z.namelist() if Path(m).name == path.name), None)
        if member is None:
            sys.exit(f"error: {archive} does not contain {path.name}")
        print(f"Extracting {path.name} from {archive.name} ...")
        with z.open(member) as src, open(path, "wb") as dst:
            shutil.copyfileobj(src, dst)
    return path


# --------------------------------------------------------------------------- build

def build_engine(ref: str | None, workdir: Path) -> Path:
    """Build rashbot (Release, no GUI) from `ref`, or from the working tree if ref is None."""
    if ref is None:
        source = REPO
    else:
        source = workdir / "src"
        run(["git", "worktree", "add", "--detach", str(source), ref], cwd=REPO)

    build = workdir / "build"
    print(f"Building rashbot from {'working tree' if ref is None else ref} ...", flush=True)
    run(["cmake", "-S", str(source), "-B", str(build), "-DCMAKE_BUILD_TYPE=Release", "-DRASHBOT_GUI=OFF"])
    run(["cmake", "--build", str(build), "--target", "rashbot", "--config", "Release", "-j", str(os.cpu_count() or 4)])

    for candidate in (build / "rashbot", build / "Release" / "rashbot.exe", build / "rashbot.exe"):
        if candidate.exists():
            binary = workdir / candidate.name
            shutil.copy2(candidate, binary)
            return binary
    sys.exit("error: build finished but no rashbot executable was found")


def remove_worktree(workdir: Path):
    source = workdir / "src"
    if source.exists():
        subprocess.run(["git", "worktree", "remove", "--force", str(source)], cwd=REPO,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


# --------------------------------------------------------------------------- bench

def run_bench(binary: Path, repeats: int) -> tuple[str, str]:
    """Returns (nodes, median nps) as strings; empty if the version has no bench command."""
    nodes, nps = set(), []
    for _ in range(repeats):
        try:
            # versions without a bench command just start the UCI loop, so
            # send "quit" on stdin to make them exit instead of waiting forever
            out = subprocess.run([str(binary), "bench"], input="quit\n", capture_output=True,
                                 text=True, timeout=600).stdout
        except subprocess.TimeoutExpired:
            return "", ""
        n = re.search(r"Nodes searched\s*:\s*(\d+)", out)
        s = re.search(r"Nodes/second\s*:\s*(\d+)", out)
        if not n or not s:
            print("  (this version has no bench command; skipping)")
            return "", ""
        nodes.add(int(n.group(1)))
        nps.append(int(s.group(1)))
    if len(nodes) != 1:
        print(f"  warning: bench node count was not deterministic: {sorted(nodes)}")
    return str(min(nodes)), str(int(statistics.median(nps)))


# --------------------------------------------------------------------------- match

def play_match(fastchess, binary, opponent, args, pgn_path: Path, log_path: Path):
    cmd = [fastchess,
           "-engine", f"cmd={binary}", "name=Rashbot",
           "-engine", f"cmd={opponent['cmd']}", f"name={opponent['name']}",
           *[f"option.{k}={v}" for k, v in opponent.get("options", {}).items()],
           "-each", f"tc={args.tc}",
           "-rounds", str(max(1, args.games // 2)), "-games", "2",
           "-openings", f"file={args.openings}",
           f"format={'epd' if args.openings.endswith('.epd') else 'pgn'}", "order=random",
           "-srand", str(args.seed),
           "-concurrency", str(args.concurrency),
           "-pgnout", f"file={pgn_path}", "nps=true",
           "-recover"]
    print(f"Playing {args.games} games vs {opponent['name']} at {args.tc} (concurrency {args.concurrency}) ...", flush=True)
    with open(log_path, "w") as log:
        log.write(" ".join(map(str, cmd)) + "\n\n")
        log.flush()
        # run in the temporary folder: fastchess saves a config.json where it runs
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                                cwd=Path(binary).parent)
        for line in proc.stdout:
            log.write(line)
            if line.startswith(("Finished game", "Results of", "Elo:", "Games:")):
                print("  " + line.rstrip(), flush=True)
        proc.wait()
    if proc.returncode != 0:
        print(f"  warning: fastchess exited with code {proc.returncode} (see {log_path})")


GAME_SPLIT = re.compile(r"(?=^\[Event )", re.M)
TAG = re.compile(r'^\[(\w+) "(.*)"\]$', re.M)
COMMENT = re.compile(r"\{([^}]*)\}")
DEPTH = re.compile(r"^[+-]?(?:\d+\.\d+|M\d+|-?M\d+)/(\d+)")
NPS = re.compile(r"\bnps=(\d+)")


def analyse_pgn(pgn_path: Path, engine="Rashbot") -> dict:
    text = pgn_path.read_text() if pgn_path.exists() else ""
    w = d = l = 0
    plies, depths, nps_values, terminations = [], [], [], {}
    for game in GAME_SPLIT.split(text):
        tags = dict(TAG.findall(game))
        if "Result" not in tags or tags["Result"] == "*":
            continue
        white = tags.get("White") == engine
        result = tags["Result"]
        if result == "1/2-1/2":
            d += 1
        elif (result == "1-0") == white:
            w += 1
        else:
            l += 1
        if tags.get("PlyCount", "").isdigit():
            plies.append(int(tags["PlyCount"]))
        terminations[tags.get("Termination", "?")] = terminations.get(tags.get("Termination", "?"), 0) + 1

        # walk the movetext, tracking which side made each move, and take the
        # "{eval/depth time ...}" comments that follow Rashbot's moves
        body = game.split("\n\n", 1)[1] if "\n\n" in game else ""
        for comment in engine_comments(body, white):
            m = DEPTH.match(comment.strip())
            if m:
                depths.append(int(m.group(1)))
            n = NPS.search(comment)
            if n and int(n.group(1)) > 0:
                nps_values.append(int(n.group(1)))
    return {"wins": w, "draws": d, "losses": l, "plies": plies, "depths": depths,
            "nps": nps_values, "terminations": terminations}


TOKEN = re.compile(r"\{[^}]*\}|\S+")


def engine_comments(body: str, engine_is_white: bool):
    """Yield the comment text attached to each move made by the given side."""
    next_white = True
    last_mover_white = None
    for tok in TOKEN.findall(body):
        if tok.startswith("{"):
            if last_mover_white == engine_is_white:
                yield tok[1:-1]
        elif re.fullmatch(r"\d+\.\.\.", tok):
            next_white = False
        elif re.fullmatch(r"\d+\.", tok):
            next_white = True
        elif tok in ("1-0", "0-1", "1/2-1/2", "*"):
            break
        else:
            last_mover_white = next_white
            next_white = not next_white


def fastchess_elo(log_path: Path):
    """The final "Elo: X +/- Y" line fastchess printed, if any (its own model)."""
    text = log_path.read_text() if log_path.exists() else ""
    matches = re.findall(r"^Elo:\s*([-+]?[\d.]+)\s*\+/-\s*([\d.]+)", text, re.M)
    if not matches:
        return None, None
    try:
        return float(matches[-1][0]), float(matches[-1][1])
    except ValueError:
        return None, None


def elo_stats(w, d, l):
    """Elo difference and symmetric 95% error from W/D/L (trinomial model)."""
    n = w + d + l
    if n == 0:
        return None, None, None
    s = (w + 0.5 * d) / n
    var = (w * (1 - s) ** 2 + d * (0.5 - s) ** 2 + l * (0 - s) ** 2) / n
    se = math.sqrt(var / n)
    clamp = lambda x: min(max(x, 1e-6), 1 - 1e-6)
    elo = -400 * math.log10(1 / clamp(s) - 1)
    # derivative of the logistic curve converts the score error into Elo
    error = 1.96 * se * 400 / (math.log(10) * clamp(s) * (1 - clamp(s)))
    return s, elo, error


# --------------------------------------------------------------------------- results

def append_rows(csv_path: Path, rows: list[dict]):
    existing = []
    if csv_path.exists():
        with open(csv_path, newline="") as f:
            existing = list(csv.DictReader(f))
    with open(csv_path, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=CSV_COLUMNS, extrasaction="ignore")
        writer.writeheader()
        for row in existing + rows:
            writer.writerow({c: "" if row.get(c) is None else row.get(c) for c in CSV_COLUMNS})


def fmt(x, digits=1):
    return "" if x is None else f"{x:.{digits}f}"


# --------------------------------------------------------------------------- main

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("ref", nargs="?", help="tag or commit to benchmark (default: HEAD)")
    p.add_argument("--working-tree", action="store_true", help="benchmark the current files, including uncommitted changes")
    p.add_argument("--games", type=int, default=200, help="games per opponent (default 200)")
    p.add_argument("--tc", default="30+0.3", help="time control (default 30+0.3)")
    p.add_argument("--concurrency", type=int, default=4, help="games at once (default 4 = M3 performance cores)")
    p.add_argument("--openings", default=str(BENCH_DIR / "books" / "8moves_v3.pgn"),
                   help="opening book, .pgn or .epd (default: Stockfish's 8moves_v3; extracted from its .zip if needed)")
    p.add_argument("--opponents", default=str(BENCH_DIR / "opponents.json"), help="opponents config")
    p.add_argument("--only", action="append", help="only play the named opponent(s)")
    p.add_argument("--seed", type=int, default=1, help="opening order seed (keep fixed so versions are comparable)")
    p.add_argument("--bench-repeats", type=int, default=3, help="bench runs; the median nps is kept")
    p.add_argument("--fastchess", help="path to fastchess")
    p.add_argument("--results", default=str(BENCH_DIR / "results.csv"), help="results CSV to append to")
    p.add_argument("--notes", default="", help="free-text notes for the CSV")
    p.add_argument("--no-record", action="store_true", help="do not append to the results CSV")
    args = p.parse_args()

    if args.working_tree and args.ref:
        sys.exit("error: give either a ref or --working-tree, not both")

    fastchess = find_fastchess(args.fastchess)
    args.openings = str(prepare_openings(Path(args.openings).resolve()))
    opponents = json.loads(Path(args.opponents).read_text())
    if args.only:
        opponents = [o for o in opponents if o["name"] in args.only]
        if not opponents:
            sys.exit("error: --only matched no opponents")
    for o in opponents:
        # fastchess runs from a temporary folder, so resolve every command to a full path
        found = shutil.which(o["cmd"]) or (str(Path(o["cmd"]).resolve()) if Path(o["cmd"]).exists() else None)
        if not found:
            sys.exit(f"error: opponent {o['name']}: command not found: {o['cmd']}")
        o["cmd"] = found

    if args.working_tree:
        commit = git("rev-parse", "HEAD")
        dirty = bool(git("status", "--porcelain", "--untracked-files=no"))
        version = git("describe", "--tags", "--always", "--dirty") if dirty else git("describe", "--tags", "--always")
        ref = None
    else:
        ref = args.ref or "HEAD"
        commit = git("rev-parse", f"{ref}^{{commit}}")
        exact_tag = subprocess.run(["git", "describe", "--tags", "--exact-match", commit], cwd=REPO,
                                   capture_output=True, text=True).stdout.strip()
        version = exact_tag or (args.ref if args.ref and args.ref != "HEAD" else git("describe", "--tags", "--always", commit))

    stamp = dt.datetime.now().strftime("%Y%m%d-%H%M%S")
    run_name = f"{slug(version)}-{stamp}"
    (BENCH_DIR / "games").mkdir(exist_ok=True)
    (BENCH_DIR / "logs").mkdir(exist_ok=True)
    hardware = hardware_name()

    print(f"Benchmarking {version} ({commit[:10]}) on {hardware}")
    workdir = Path(tempfile.mkdtemp(prefix="rashbot-bench-"))
    try:
        binary = build_engine(ref, workdir)

        print("Running bench ...", flush=True)
        bench_nodes, bench_nps = run_bench(binary, args.bench_repeats)
        if bench_nodes:
            print(f"  nodes {bench_nodes}, median nps {bench_nps}")

        rows, summary = [], []
        estimates = []
        for opp in opponents:
            pgn_path = BENCH_DIR / "games" / f"{run_name}-vs-{slug(opp['name'])}.pgn"
            log_path = BENCH_DIR / "logs" / f"{run_name}-vs-{slug(opp['name'])}.log"
            opp_version = engine_id_name(opp["cmd"])
            play_match(fastchess, binary, opp, args, pgn_path, log_path)

            r = analyse_pgn(pgn_path)
            w, d, l = r["wins"], r["draws"], r["losses"]
            n = w + d + l
            s, elo, err = elo_stats(w, d, l)
            # prefer fastchess's own figures (matches earlier rows in results.csv)
            fc_elo, fc_err = fastchess_elo(log_path)
            if fc_elo is not None:
                elo, err = fc_elo, fc_err
            rating = opp.get("rating")
            est = rating + elo if (elo is not None and rating is not None) else None
            if est is not None and err:
                estimates.append((est, err))
            decisive = 100 * (w + l) / n if n else None
            avg_plies = statistics.mean(r["plies"]) if r["plies"] else None
            avg_depth = statistics.mean(r["depths"]) if r["depths"] else None
            game_nps = statistics.median(r["nps"]) if r["nps"] else None

            rows.append({
                "date": dt.date.today().isoformat(), "version": version, "commit": commit,
                "opponent": opp["name"], "opponent_elo": rating if rating is not None else "",
                "time_control": args.tc, "games": n, "wins": w, "draws": d, "losses": l,
                "score_percent": fmt(100 * s if s is not None else None),
                "elo_difference": fmt(elo, 2), "elo_error": fmt(err, 2), "notes": args.notes,
                "estimated_elo": fmt(est, 0), "decisive_percent": fmt(decisive),
                "avg_plies": fmt(avg_plies), "avg_depth": fmt(avg_depth), "game_nps": fmt(game_nps, 0),
                "bench_nodes": bench_nodes, "bench_nps": bench_nps, "hardware": hardware,
                "opponent_version": opp_version, "openings": Path(args.openings).name,
                "concurrency": args.concurrency,
            })
            terms = ", ".join(f"{k}: {v}" for k, v in sorted(r["terminations"].items(), key=lambda kv: -kv[1]))
            summary.append(
                f"### vs {opp['name']} ({opp_version or opp['cmd']}, rated {rating})\n\n"
                f"| Metric | Value |\n|---|---|\n"
                f"| Games (W-D-L) | {n} ({w}-{d}-{l}) |\n"
                f"| Score | {fmt(100 * s if s is not None else None)}% |\n"
                f"| Elo difference | {fmt(elo)} ± {fmt(err)} |\n"
                f"| Estimated rating | {fmt(est, 0)} ± {fmt(err, 0)} |\n"
                f"| Decisive games | {fmt(decisive)}% |\n"
                f"| Average game length | {fmt(avg_plies)} plies |\n"
                f"| Average search depth | {fmt(avg_depth)} |\n"
                f"| Median in-game nps | {fmt(game_nps, 0)} |\n"
                f"| Terminations | {terms} |\n\n"
                f"PGN: `{pgn_path.relative_to(REPO)}`, log: `{log_path.relative_to(REPO)}`\n")

        combined = ""
        if len(estimates) > 1:
            # inverse-variance weighted combination of the per-opponent estimates
            weights = [1 / e ** 2 for _, e in estimates]
            value = sum(v * wt for (v, _), wt in zip(estimates, weights)) / sum(weights)
            error = math.sqrt(1 / sum(weights))
            combined = f"**Combined estimated rating: {value:.0f} ± {error:.0f}** (weighted over {len(estimates)} opponents)\n\n"

        report = (f"# Benchmark: {version}\n\n"
                  f"- Commit: `{commit}`\n- Date: {dt.date.today().isoformat()}\n- Hardware: {hardware}\n"
                  f"- Time control: {args.tc}, concurrency {args.concurrency}, openings `{Path(args.openings).name}` (seed {args.seed})\n"
                  f"- Bench: {bench_nodes or 'n/a'} nodes, {bench_nps or 'n/a'} nps (median of {args.bench_repeats})\n\n"
                  + combined + "\n".join(summary))
        report_path = BENCH_DIR / "logs" / f"{run_name}-summary.md"
        report_path.write_text(report)
        print("\n" + report)

        if args.no_record:
            print("(--no-record: results.csv not updated)")
        else:
            append_rows(Path(args.results), rows)
            print(f"Appended {len(rows)} row(s) to {args.results}")
    finally:
        remove_worktree(workdir)
        shutil.rmtree(workdir, ignore_errors=True)


if __name__ == "__main__":
    main()
