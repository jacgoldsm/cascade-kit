// SPSA tuner on fixed-node self-play. spsa net=F nodes=N secs=S  name:start:step ...
#include "../submission/cascade.h"
#include <mutex>
#include <thread>
struct Pr { std::string n; double x, c; };
int main(int argc, char** argv) {
  int secs = 600, threads = 4; u64 nodes = 5000, seed = 1; double A = 0.002, horizon = 20000; std::vector<Pr> ps;
  for (int i = 1; i < argc; i++) { std::string a = argv[i]; size_t k = a.find('=');
    if (k == std::string::npos) { size_t p = a.find(':'), q = a.find(':', p + 1); ps.push_back({a.substr(0, p), atof(a.c_str() + p + 1), atof(a.c_str() + q + 1)}); continue; }
    std::string key = a.substr(0, k), v = a.substr(k + 1);
    if (key == "net") { if (!loadNetFile(v.c_str())) return 1; } else if (key == "nodes") nodes = atoll(v.c_str()); else if (key == "secs") secs = atoi(v.c_str()); else if (key == "seed") seed = atoi(v.c_str());
    else if (key == "a") A = atof(v.c_str()); else if (key == "horizon") horizon = atof(v.c_str()); else if (key == "threads") threads = atoi(v.c_str()); }
  std::mutex mu; u64 pairs = 0; u64 rs = seed * 99991; auto t0 = std::chrono::steady_clock::now();
  auto el = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
  double lastPrint = 0;
  auto show = [&] { printf("%.0fs pairs %llu:", el(), (unsigned long long)pairs); for (auto& p : ps) printf(" %s=%.1f", p.n.c_str(), p.x); puts(""); fflush(stdout); };
  auto work = [&]() {
    std::unique_ptr<Search> S[2] = {std::make_unique<Search>(8), std::make_unique<Search>(8)};
    std::vector<int> sg(ps.size());
    while (el() < secs) {
      u32 sd; double shrink;
      { std::lock_guard<std::mutex> l(mu); sd = rng64(rs); shrink = 1 / std::pow(1 + pairs / horizon, 0.101);
        for (size_t i = 0; i < ps.size(); i++) { sg[i] = rng64(rs) & 1 ? 1 : -1; for (int s = 0; s < 2; s++) { double v = ps[i].x + (s ? -1 : 1) * sg[i] * ps[i].c * shrink; S[s]->P.set(ps[i].n.c_str(), (int)std::floor(v + (rng64(rs) >> 11) * 0x1p-53)); } } }
      for (auto& s : S) { s->P.lmrDiv = std::max(20, s->P.lmrDiv); s->P.lmrHist = std::max(100, s->P.lmrHist); s->P.nmpDiv = std::max(1, s->P.nmpDiv); s->initLmr(); }
      int r = 0;
      for (int g = 0; g < 2; g++) {
        Pos p; p.initial(sd); for (auto& s : S) { s->clear(); s->timed = false; s->softNodes = 0; s->nodeLimit = nodes; }
        int win = -1;
        while (win < 0) { if (p.terminal() || S[0]->decided(p)) { win = p.margin2() > 0 ? 0 : 1; break; }
          Search& s = *S[(p.stm ^ g)]; int m = s.think(p, 90);
          if (std::abs(s.bestScore) >= WINB) { win = s.bestScore > 0 ? p.stm : p.stm ^ 1; break; }
          Pos o; Delta d; makeMove(p, o, m, d); p = o; }
        r += (win ^ g) == 0 ? 1 : -1;
      }
      std::lock_guard<std::mutex> l(mu); pairs++; double lr = A / std::pow(1 + pairs / horizon, 0.602);
      for (size_t i = 0; i < ps.size(); i++) ps[i].x += lr * r * sg[i] * ps[i].c * 10;
      if (el() - lastPrint > secs / 10.0) { lastPrint = el(); show(); }
    }
  };
  std::vector<std::thread> th; for (int i = 0; i < threads; i++) th.emplace_back(work); for (auto& t : th) t.join(); show();
}
