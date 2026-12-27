// Rank of the recorded best move under different orderings: poltest net data
#include "../submission/cascade.h"
#include "rec.h"
int main(int argc, char** argv) {
  if (!loadNetFile(argv[1])) return 1; FILE* f = fopen(argv[2], "rb"); fseek(f, -(long)sizeof(Rec) * 100000, SEEK_END); Rec r; int n = 0;
  int ws[6][2] = {{1, 0}, {0, 1}, {300, 1}, {600, 1}, {1000, 1}, {2000, 1}}; double rk[6] = {}, t5[6] = {};
  while (fread(&r, sizeof r, 1, f) == 1) { Pos p; memset((void*)&p, 0, sizeof p); memcpy(p.b, r.b, NC); p.stm = r.stm; p.ply = r.ply; p.cap[0] = r.cap; p.recompute();
    Acc a; accRefresh(p, a); u16 mv[NM]; int k = genMoves(p, mv), out[NM], g[NM]; netPolicy(p, a, mv, k, out); int bi = 0; for (int i = 0; i < k; i++) { g[i] = moveGain(p, mv[i]); if (mv[i] == r.move) bi = i; }
    for (int w = 0; w < 6; w++) { int c = 0; for (int i = 0; i < k; i++) c += ws[w][0] * g[i] + ws[w][1] * out[i] > ws[w][0] * g[bi] + ws[w][1] * out[bi]; rk[w] += c; t5[w] += c < 5; } n++; }
  for (int w = 0; w < 6; w++) printf("gain*%d + pol*%d: rank %.2f top5 %.3f\n", ws[w][0], ws[w][1], rk[w] / n, t5[w] / n);
}
