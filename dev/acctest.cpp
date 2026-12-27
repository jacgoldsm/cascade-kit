// Checks incremental accumulators and the AVX2 evaluation against a from-scratch recomputation.
#include "../submission/cascade.h"
int main(int argc, char** argv) {
  if (!loadNetFile(argv[1])) return 1;
  u64 s = 5; int bad = 0, n = 0, mx = 0;
  for (int g = 0; g < 100; g++) { Pos p; p.initial(g); Acc a, b, c; accRefresh(p, a);
    while (!p.terminal()) { u16 mv[NM]; int k = genMoves(p, mv); Pos o; Delta d; int m = mv[rng64(s) % k]; int gain = moveGain(p, m); makeMove(p, o, m, d);
      int real = (o.margin2() - p.margin2()) / 2; if (p.stm) real = -real; if (real != gain) bad++;
      accUpdate(p, o, d, a, b); accRefresh(o, c); if (memcmp(&b, &c, sizeof b)) bad++;
      for (int i = 0; i < HID; i++) mx = std::max(mx, abs(b.v[0][i]));
      Pos r = o; r.recompute(); if (r.key != o.key || r.tkey != o.tkey || r.tkey2 != o.tkey2 || r.tkey4 != o.tkey4 || r.own[0] != o.own[0] || r.own[1] != o.own[1] || r.pieces != o.pieces) bad++;
      p = o; a = b; n++; } 
    if (g < 5) printf("final margin2 %d eval(stm) %d\n", p.margin2(), netEval(p, a)); }
  printf("%d positions %d bad, max |acc| %d\n", n, bad, mx);
}
