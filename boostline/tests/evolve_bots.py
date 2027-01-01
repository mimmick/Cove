#!/usr/bin/env python3
"""Reproducible evolutionary league with promotion against incumbent and frozen baseline.
Build with tests/bot_league.sh first. Candidate ids are the tactical profiles in bot.cpp;
add 32 for general self-play weights, 64 for mixed-team weights; 255 is production. Separate seeds are used per round.
Every test runs actual RocketSim/Boostline controls, with two side-swapped games per seed.
"""
import argparse
import concurrent.futures as cf
import csv
import json
import pathlib
import subprocess
import shutil
import hashlib

P = argparse.ArgumentParser(description=__doc__)
P.add_argument("--size", type=int, choices=range(1, 6), required=True)
P.add_argument("--incumbent", type=int, default=255)
P.add_argument("--candidates", type=int, nargs="+", required=True)
P.add_argument("--rounds", type=int, default=3)
P.add_argument("--pairs", type=int, default=30)
P.add_argument("--seconds", type=int, default=120)
P.add_argument("--seed", type=int, default=31000)
P.add_argument("--jobs", type=int, default=4)
P.add_argument("--mix", type=int, choices=(0, 1, 2), default=0)
P.add_argument("--output", type=pathlib.Path, default=pathlib.Path("build/botlab/evolution"))
A = P.parse_args()
ROOT = pathlib.Path(__file__).resolve().parents[1]
EXE = ROOT / "build/botlab/league"
if not EXE.is_file():
    raise SystemExit("Build the league first: tests/bot_league.sh")
out = A.output if A.output.is_absolute() else ROOT / A.output
out.mkdir(parents=True, exist_ok=True)
# Freeze the executable for a complete run: recompiling the working tree must not mix
# versions between otherwise matched seeds.
frozen = out / "league-executable"
shutil.copy2(EXE, frozen)
EXE = frozen
(out/"binary-sha256.txt").write_text(hashlib.sha256(EXE.read_bytes()).hexdigest()+"\n")

def contest(spec):
    generation, candidate, opponent = spec
    seed = A.seed + generation * (A.pairs + 100)
    raw = subprocess.check_output([str(EXE), str(A.size), str(A.seconds), str(seed),
        str(A.pairs), str(candidate), str(opponent), "4", "4", str(A.mix)], text=True)
    (out / f"g{generation}-{candidate}-v-{opponent}.csv").write_text(raw)
    rows = [list(map(int, r)) for r in csv.reader(raw.splitlines())]
    if len(rows) != 2*A.pairs:
        raise RuntimeError("Incomplete series")
    wins = sum(r[5] > r[16] for r in rows)
    draws = sum(r[5] == r[16] for r in rows)
    goals = [sum(r[5] for r in rows), sum(r[16] for r in rows)]
    passes = [sum(r[7] for r in rows), sum(r[18] for r in rows)]
    pinches = [sum(r[10] for r in rows), sum(r[21] for r in rows)]
    bumpers = [sum(r[12] for r in rows), sum(r[23] for r in rows)]
    points = (wins+.5*draws)/len(rows)
    return dict(generation=generation,candidate=candidate, opponent=opponent,
                games=len(rows),wins=wins,draws=draws,goals=goals,
                passes=passes,pinches=pinches,bumpers=bumpers,points=points)

champ = A.incumbent
history = []
pool = list(dict.fromkeys(A.candidates))
for gen in range(A.rounds):
    opponents = list(dict.fromkeys([champ, -1] + [r["promoted"] for r in history[-2:]]))
    tasks = [(gen,c,o) for c in pool if c != champ for o in opponents if c != o]
    with cf.ThreadPoolExecutor(max_workers=A.jobs) as executor:
        results = list(executor.map(contest,tasks))
    # Win/draw points dominate. Goal balance guards against flukes;
    # teamwork is a tiebreaker, never a reward for losing matches.
    ranked = []
    for c in pool:
        scores = [r for r in results if r["candidate"] == c]
        direct = next((r for r in scores if r["opponent"] == champ), None)
        if not direct or direct["points"] <= .5 or direct["goals"][0] < direct["goals"][1]:
            continue
        baseline = next((r for r in scores if r["opponent"] == -1), None)
        if baseline and baseline["goals"][0] < baseline["goals"][1]:
            continue
        points = sum(r["points"] for r in scores)/len(scores)
        if points < .5:
            continue
        combo = sum((r["passes"][0]-r["passes"][1])+2*(r["pinches"][0]-r["pinches"][1]) for r in scores)
        ranked.append((points,combo,c))
    previous = champ
    if ranked:
        champ = max(ranked)[2]
    history.append(dict(generation=gen, prior=previous,promoted=champ,results=results))
    print(f"generation {gen}: {previous} -> {champ}",flush=True)
    (out/"history.json").write_text(json.dumps(history,indent=2))
print("Final incumbent:",champ)
