// Cascade protocol front end.
#include "cascade.h"
#include <iostream>
#ifdef EMBED_NET
asm(".section .rodata\n.balign 64\n.globl net_data\nnet_data:\n.incbin \"net.bin\"\n.globl net_end\nnet_end:\n.byte 0\n.previous\n");
extern "C" const u8 net_data[], net_end[];
#endif

static u64 perft(const Pos& p, int d) {
  if (p.terminal()) return 0;
  u16 mv[NM]; int n = genMoves(p, mv);
  if (d == 1) return n;
  u64 t = 0; Pos o; Delta dl;
  for (int i = 0; i < n; i++) { makeMove(p, o, mv[i], dl); t += perft(o, d - 1); }
  return t;
}

int main(int argc, char** argv) {
  auto now = [] { return std::chrono::steady_clock::now(); };
#ifdef EMBED_NET
  loadNetMem(net_data, net_end - net_data);
#endif
  auto S = std::make_unique<Search>(32);
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; size_t k = a.find('=');
    if (k == std::string::npos) continue;
    std::string key = a.substr(0, k), val = a.substr(k + 1);
    if (key == "net") { if (val == "none") NET = nullptr; else if (!loadNetFile(val.c_str())) { fprintf(stderr, "bad net\n"); return 1; } }
    else if (!S->P.set(key.c_str(), atoi(val.c_str()))) { fprintf(stderr, "bad param %s\n", key.c_str()); return 1; }
  }
  S->initLmr();
  Pos p; p.initial(1);
  std::string line;
  while (std::getline(std::cin, line)) {
    auto t0 = now();
    char cmd[32] = ""; int off = 0;
    sscanf(line.c_str(), "%31s%n", cmd, &off);
    const char* rest = line.c_str() + off;
    if (!strcmp(cmd, "cascade")) { printf("name riptide\nready\n"); }
    else if (!strcmp(cmd, "newgame")) {
      const char* m = strstr(rest, "maxply="); MAXPLY = m ? std::min(255, atoi(m + 7)) : 150;
      S->clear();
    }
    else if (!strcmp(cmd, "position")) { if (!p.parse(rest)) printf("info bad position\n"); }
    else if (!strcmp(cmd, "seed")) p.initial(strtoul(rest, 0, 10));
    else if (!strcmp(cmd, "verbose")) S->verbose = true;
    else if (!strcmp(cmd, "perft")) { for (int d = 1; d <= atoi(rest); d++) printf("%d %llu\n", d, (unsigned long long)perft(p, d)); }
    else if (!strcmp(cmd, "eval")) { S->pos[0] = p; if (NET) accRefresh(p, S->acc[0]); S->accOk[0] = true; printf("eval %d\n", S->eval(0)); }
    else if (!strcmp(cmd, "go")) {
      const char* x; int depth = MAXD - 4;
      S->nodeLimit = ~0ull; S->softNodes = 0; S->timed = false;
      if ((x = strstr(rest, "movetime"))) {
        double ms = atof(x + 8); S->timed = true;
        double use = std::max(ms * 0.5, ms - std::max(3.0, ms * 0.03));
        S->deadline = t0 + std::chrono::microseconds((i64)(use * 1000));
      } else if ((x = strstr(rest, "nodes"))) S->nodeLimit = atoll(x + 5);
      else if ((x = strstr(rest, "depth"))) depth = std::min(depth, atoi(x + 5));
      int m = S->think(p, depth);
      double el = std::chrono::duration<double>(now() - t0).count();
      printf("info depth %d score %d nodes %llu nps %.0f\n", S->doneDepth, S->bestScore, (unsigned long long)S->nodes, S->nodes / std::max(el, 1e-6));
      printf("bestmove %s\n", m >= 0 ? moveStr(m).c_str() : "none");
    }
    else if (!strcmp(cmd, "quit")) break;
    fflush(stdout);
  }
}
