#!/usr/bin/env python3
"""match.py 'cmdA' 'cmdB' --go 'movetime 40' --pairs N [--sprt lo hi] : in-house match runner (colour-swapped pairs)."""
import argparse, math, random, subprocess, sys, threading, time
ap = argparse.ArgumentParser(); ap.add_argument('a'); ap.add_argument('b'); ap.add_argument('--go', default='movetime 40'); ap.add_argument('--gob')
ap.add_argument('--pairs', type=int, default=200); ap.add_argument('-c', type=int, default=4); ap.add_argument('--sprt', type=float, nargs=2); ap.add_argument('--seed', type=int, default=None)
ap.add_argument('--ref', default='/tmp/cascade-ref'); A = ap.parse_args()
class E:
    def __init__(s, cmd):
        s.p = subprocess.Popen(cmd.split(), stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1); s.tx('cascade 1'); s.rx('ready')
    def tx(s, l): s.p.stdin.write(l + '\n'); s.p.stdin.flush()
    def rx(s, pre):
        while True:
            l = s.p.stdout.readline()
            if not l: raise RuntimeError('engine died')
            if l.startswith(pre): return l.split()
def game(eng, gos, ref, seed):   # eng[0] plays white; returns 1 if white wins
    for e in eng: e.tx('newgame side=5 collapse=6 maxply=150 komi=0.5')
    ref.tx(f'start {seed}'); k = 0
    while True:
        r = ref.rx('=')
        if r[1] == 'over': return int(r[2]) > 0, k
        e = eng[k & 1]; e.tx('position ' + ' '.join(r[1:])); e.tx('go ' + gos[k & 1]); m = e.rx('bestmove')[1]; ref.tx('move ' + m); k += 1
lock = threading.Lock(); res = [0] * 3; st = {'next': 0, 'stop': False, 'plies': 0}; base = A.seed if A.seed is not None else random.randrange(1 << 30); t0 = time.time()
def llr(res, lo, hi):
    n = sum(res)
    if n < 10: return 0
    p = [(x + 0.5) / (n + 1.5) for x in res]; mu = p[1] / 2 + p[2]; var = sum(q * (s - mu) ** 2 for q, s in zip(p, (0, .5, 1)))
    f = lambda e: 1 / (1 + 10 ** (-e / 400)); a, b = f(lo), f(hi)
    return n * (b - a) * (2 * mu - a - b) / (2 * var)
def show(end='\r'):
    n = sum(res); mu = (res[1] / 2 + res[2]) / n; sd = math.sqrt(max(1e-9, sum(q / n * (s - mu) ** 2 for q, s in zip(res, (0, .5, 1)))) / n)
    f = lambda m: -400 * math.log10(1 / min(max(m, 1e-3), .999) - 1)
    s = f'{2*n} games  A {100*mu:.1f}%  elo {f(mu):+.1f} [{f(mu-1.96*sd):+.1f},{f(mu+1.96*sd):+.1f}]  pairs {res}  plies {st["plies"]/2/n:.0f}  {time.time()-t0:.0f}s'
    if A.sprt: s += f'  LLR {llr(res,*A.sprt):+.2f}'
    print(s, flush=True)
def worker():
    ea, eb, ref = E(A.a), E(A.b), E(A.ref); ga, gb = A.go, A.gob or A.go
    while not st['stop']:
        with lock:
            k = st['next']; st['next'] += 1
        if k >= A.pairs: break
        w1, n1 = game([ea, eb], [ga, gb], ref, base + k); w2, n2 = game([eb, ea], [gb, ga], ref, base + k)
        with lock:
            res[int(w1) + int(not w2)] += 1; st['plies'] += n1 + n2
            n = sum(res)
            if n % max(20, A.pairs // 10) == 0: show()
            if A.sprt and abs(llr(res, *A.sprt)) > 2.94: st['stop'] = True
    for e in (ea, eb, ref): e.p.stdin.close()
ts = [threading.Thread(target=worker) for _ in range(A.c)]
[t.start() for t in ts]; [t.join() for t in ts]; print('FINAL', end=' '); show()
