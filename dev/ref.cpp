// Tiny rules arbiter used by match.py.
#include "../submission/cascade.h"
#include <iostream>
int main() {
  Pos p; std::string l;
  auto say = [&] { if (p.terminal()) printf("= over %d\n", p.margin2()); else printf("= %s\n", p.csn().c_str()); fflush(stdout); };
  while (std::getline(std::cin, l)) {
    if (l[0] == 'c') { puts("ready"); fflush(stdout); }
    else if (l[0] == 's') { p.initial(strtoul(l.c_str() + 6, 0, 10)); say(); }
    else if (l[0] == 'm') { int m = parseMoveStr(l.c_str() + 5); u16 mv[NM]; int n = genMoves(p, mv); if (std::find(mv, mv + n, m) == mv + n) { fprintf(stderr, "ILLEGAL %s\n", l.c_str()); exit(1); } Pos o; Delta d; makeMove(p, o, m, d); p = o; say(); }
  }
}
