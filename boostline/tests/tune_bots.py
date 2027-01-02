#!/usr/bin/env python3
"""Tunes the HABIT table of bot.cpp by self-play (SPSA): two versions with slightly different habits play mirrored matches, and the
habits move towards the better one. Build first, so that both sides run the same code but read their habits from different places:
  O=build/botlab_self BASE=HEAD LEGACY_FLAGS='-DHABIT_ENV="HABITS_B"' tests/bot_league.sh
  python3 tests/tune_bots.py build/botlab_self/league <size> <rounds> <pairs each> [start values]
Prints the running average of the habits, which is what belongs in the table."""
import os, subprocess, sys, random, concurrent.futures as cf
exe, size, rounds, pairs = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
N = 27
x = [float(v) for v in sys.argv[5].split(',')] if len(sys.argv) > 5 else [1.0] * N
JOBS, D, LR = os.cpu_count(), .14, .035
rng = random.Random(size * 1000 + rounds)
m = [0.0] * N; v = [0.0] * N; avg = x[:]
def play(seed, a, b):
    env = dict(os.environ, HABITS_A=','.join('%.4f' % t for t in a), HABITS_B=','.join('%.4f' % t for t in b))
    out = subprocess.run([exe, str(size), '90', str(seed), str(pairs), '255', '-1', '4', '4', '0'], env=env, capture_output=True, text=True, check=True).stdout
    w = 0
    for line in out.splitlines():
        r = [int(t) for t in line.split(',')]; d = r[5] - r[16]
        w += max(-3, min(3, d)) / 3 + (d > 0) - (d < 0)
    return w / 2 / len(out.splitlines())
with cf.ThreadPoolExecutor(JOBS) as ex:
    for k in range(1, rounds + 1):
        jobs = []
        for j in range(JOBS):
            s = [rng.choice((-1, 1)) for _ in range(N)]
            jobs.append((s, ex.submit(play, rng.randrange(1 << 28), [max(.05, t + D * e) for t, e in zip(x, s)], [max(.05, t - D * e) for t, e in zip(x, s)])))
        g = [0.0] * N
        for s, f in jobs:
            r = f.result()
            for i in range(N): g[i] += s[i] * r / JOBS
        lr = LR * (1 - .7 * k / rounds)
        for i in range(N):
            m[i] = .9 * m[i] + .1 * g[i]; v[i] = .98 * v[i] + .02 * g[i] * g[i]
            x[i] = min(2.5, max(.1, x[i] + lr * (m[i] / (1 - .9 ** k)) / ((v[i] / (1 - .98 ** k)) ** .5 + 1e-4)))
            avg[i] += (x[i] - avg[i]) / min(k, 40)
        if k % 20 == 0 or k == rounds: print(k, ','.join('%.3f' % t for t in avg), flush=True)
