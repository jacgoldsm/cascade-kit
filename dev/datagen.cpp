// Self-play data generator: datagen out=FILE games=N nodes=N threads=T seed=S net=FILE
#include "../submission/cascade.h"
#include <atomic>
#include <mutex>
#include <thread>
#include "rec.h"
int main(int argc, char** argv) {
  std::string out = "data.bin"; int threads = 4, secs = 600; u64 nodes = 2000, seed = 1; int rnd = 8, side = 50; Params P0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; size_t k = a.find('='); std::string key = a.substr(0, k), v = a.substr(k + 1);
    if (key == "out") out = v; else if (key == "nodes") nodes = atoll(v.c_str()); else if (key == "threads") threads = atoi(v.c_str());
    else if (key == "secs") secs = atoi(v.c_str()); else if (key == "seed") seed = atoll(v.c_str()); else if (key == "rnd") rnd = atoi(v.c_str());
    else if (key == "side") side = atoi(v.c_str()); else if (key == "net") { if (!loadNetFile(v.c_str())) { puts("bad net"); return 1; } }
    else if (!P0.set(key.c_str(), atoi(v.c_str()))) { puts("bad arg"); return 1; }
  }
  FILE* f = fopen(out.c_str(), "ab"); std::mutex mu; std::atomic<u64> np{0}, ng{0}, plies{0}, dep{0}, early{0};
  auto t0 = std::chrono::steady_clock::now();
  auto el = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
  auto work = [&](int id) {
    auto S = std::make_unique<Search>(4); S->P = P0; S->initLmr();
    u64 rs = seed * 1000003 + id * 7919;
    S->timed = false; S->softNodes = nodes; S->nodeLimit = nodes * 4;
    std::vector<Rec> g;
    while (el() < secs) {
      Pos p; p.initial((u32)rng64(rs)); S->clear(); g.clear();
      int k = rng64(rs) % (rnd + 1);
      for (int i = 0; i < k && !p.terminal(); i++) { u16 mv[NM]; int n = genMoves(p, mv); Pos o; Delta d; makeMove(p, o, mv[rng64(rs) % n], d); p = o; }
      int win = -1;
      while (true) {
        if (p.terminal() || S->decided(p)) { win = p.margin2() > 0; break; }
        int m = S->think(p, 60); dep += S->doneDepth;
        if (std::abs(S->bestScore) >= WINB && S->doneDepth > 0) { win = (S->bestScore > 0) == (p.stm == 0); early++; break; }
        Rec r; memcpy(r.b, p.b, NC); r.stm = p.stm; r.ply = p.ply; r.cap = p.capDiff(); r.score = S->bestScore; r.move = m; r.pad = 0; g.push_back(r);
        if ((int)(rng64(rs) % 100) < side) {   // also learn how to punish a random move
          u16 mv[NM]; int n = genMoves(p, mv); Pos o; Delta d; makeMove(p, o, mv[rng64(rs) % n], d);
          if (!o.terminal() && !S->decided(o)) { int m2 = S->think(o, 60); if (std::abs(S->bestScore) < WINB) { memcpy(r.b, o.b, NC); r.stm = o.stm; r.ply = o.ply; r.cap = o.capDiff(); r.score = S->bestScore; r.move = m2; r.pad = 1; g.push_back(r); } }
        }
        Pos o; Delta d; makeMove(p, o, m, d); p = o;
      }
      for (auto& r : g) { r.win = win; }
      std::lock_guard<std::mutex> l(mu);
      fwrite(g.data(), sizeof(Rec), g.size(), f); np += g.size(); ng++; plies += p.ply;
    }
  };
  std::vector<std::thread> th; for (int i = 0; i < threads; i++) th.emplace_back(work, i);
  for (auto& t : th) t.join();
  fclose(f);
  printf("%s: %llu positions, %llu games, avg end ply %.1f, avg depth %.2f, adjudicated %.2f, %.0f s\n", out.c_str(), (unsigned long long)np, (unsigned long long)ng,
         plies / (double)ng, dep / (double)np, early / (double)ng, el());
}
