// CPU trainer for the Cascade network. train out=net.bin epochs=E lr=.. lambda=.. data files...
#include "../submission/cascade.h"
#include <thread>
#include <functional>
#include <random>
#include "rec.h"
constexpr int H2 = HID / 2, H1 = 2 * L1;
struct FNet {
  float ft[NF][HID], ftb[HID];
  float l1[NB][L1][HID], l1b[NB][L1];
  float l2[NB][H1][L2], l2b[NB][L2];
  float l3[NB][L2], l3b[NB];
  float p1[PH][HID], p1b[PH], pu[NM * 5][PH], pb[NM * 5], ps[64], pd[2][2][64], pt[3][3][3][3];
};
static u16 symMove[12][NM]; static float PW = 0.f;
struct Stat { double pl = 0, top1 = 0, top5 = 0, rank = 0; };
constexpr size_t NW = sizeof(FNet) / 4;
static int THREADS = 4;
template <class F> void par(F f) { std::vector<std::thread> t; for (int i = 1; i < THREADS; i++) t.emplace_back(f, i); f(0); for (auto& x : t) x.join(); }
static inline float clip01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

constexpr int NA = NC + 2 + (THREAT ? NC : 0);
static void feats(const Rec& r, int s, int f[2][NA]) {
  u8 cv[2][64];
  if (THREAT) { Pos p; memcpy(p.b, r.b, NC); p.own[0] = p.own[1] = 0; for (int c = 0; c < NC; c++) if (r.b[c] > 1) p.own[T.topc[r.b[c]]] |= 1ull << c; coverMap(p, cv); }
  for (int p = 0; p < 2; p++) {
    int per = r.stm ^ p;
    for (int c = 0; c < NC; c++) f[p][c] = T.sym[s][c] * 64 + (per ? T.flip[r.b[c]] : r.b[c]);
    f[p][NC] = F_CELL + capIdx(per ? -r.cap : r.cap); f[p][NC + 1] = F_CELL + F_CAP + plyBucketF(r.ply);
    if (THREAT) for (int c = 0; c < NC; c++) f[p][NC + 2 + c] = thrIdx(per, T.sym[s][c], r.b[c], cv[0][c], cv[1][c]);
  }
}
// returns loss; accumulates gradients into g when non-null
static float step(const FNet& n, const Rec& r, int s, float target, FNet* g, float* outp = nullptr, Stat* st = nullptr) {
  int f[2][NA]; feats(r, s, f);
  int bk = outBucket(r.ply);
  alignas(64) float a[2][HID], x[HID], z1[L1], h1[H1], z2[L2];
  for (int p = 0; p < 2; p++) {
    float* __restrict v = a[p]; memcpy(v, n.ftb, sizeof n.ftb);
    for (int k = 0; k < NA; k++) { const float* __restrict w = n.ft[f[p][k]]; for (int i = 0; i < HID; i++) v[i] += w[i]; }
    for (int i = 0; i < H2; i++) x[p * H2 + i] = clip01(v[i]) * clip01(v[i + H2]);
  }
  for (int k = 0; k < L1; k++) { float t = n.l1b[bk][k]; const float* w = n.l1[bk][k]; for (int i = 0; i < HID; i++) t += w[i] * x[i]; z1[k] = t; }
  for (int k = 0; k < L1; k++) { h1[k] = clip01(z1[k]); float u = std::min(1.f, std::max(-1.f, z1[k])); h1[k + L1] = u * u; }
  memcpy(z2, n.l2b[bk], sizeof z2);
  for (int k = 0; k < H1; k++) for (int j = 0; j < L2; j++) z2[j] += h1[k] * n.l2[bk][k][j];
  float o = n.l3b[bk]; for (int j = 0; j < L2; j++) o += clip01(z2[j]) * n.l3[bk][j];
  if (outp) *outp = o;
  float q = 1.f / (1.f + std::exp(-o));
  float qc = std::min(1 - 1e-6f, std::max(1e-6f, q));
  auto xl = [](float t) { return t > 1e-6f ? t * std::log(t) : 0.f; };
  float loss = -(target * std::log(qc) + (1 - target) * std::log(1 - qc)) + xl(target) + xl(1 - target);
  // policy
  float zp[PH], hp[PH], dhp[PH], lg[NM]; int ix[NM], nm = 0, bi = -1; u8 vsrc[NM]; u16 mvs[NM];
  bool pol = PW > 0; float* gt[NM]; u8 att[64], def[64];
  if (pol) {
    Pos ap; memcpy(ap.b, r.b, NC); ap.own[0] = ap.own[1] = 0; for (int c = 0; c < NC; c++) if (r.b[c] > 1) ap.own[T.topc[r.b[c]]] |= 1ull << c;
    landMap(ap, r.stm ^ 1, att); landMap(ap, r.stm, def);
    for (int k = 0; k < PH; k++) { float t = n.p1b[k]; const float* w = n.p1[k]; for (int i = 0; i < HID; i++) t += w[i] * x[i]; zp[k] = t; hp[k] = clip01(t); }
    float mx = -1e9f;
    for (int c = 0; c < NC; c++) { int v0 = r.b[c]; if (T.topc[v0] != r.stm) continue; int v = r.stm ? T.flip[v0] : v0, h = T.height[v];
      for (int i = 0; i < T.nDirs[c]; i++) { int m = c * 6 + T.moveList[c][i]; int j = symMove[s][m] * 5 + h - 1; float t = n.pb[j] + n.ps[v];
        for (int k = 0; k < h; k++) { int y = r.b[T.walk[m][k]]; t += n.pd[k == h - 1][(v >> k) & 1][r.stm ? T.flip[y] : y]; }
        const float* u = n.pu[j]; for (int k = 0; k < PH; k++) t += u[k] * hp[k];
        { int l = T.walk[m][h - 1], y = r.b[l], q = std::min<int>(att[c], 2) * 27 + std::min<int>(att[l], 2) * 9 + std::min<int>(def[l] - 1, 2) * 3 + T.topc[r.stm ? T.flip[y] : y] + 1; t += (&n.pt[0][0][0][0])[q]; if (g) gt[nm] = &g->pt[0][0][0][0] + q; }
        if (m == r.move) bi = nm; vsrc[nm] = v; mvs[nm] = m; ix[nm] = j; lg[nm++] = t; mx = std::max(mx, t); } }
    float sm = 0; for (int i = 0; i < nm; i++) { lg[i] = std::exp(lg[i] - mx); sm += lg[i]; } for (int i = 0; i < nm; i++) lg[i] /= sm;
    if (st) { int rk = 0; for (int i = 0; i < nm; i++) rk += lg[i] > lg[bi]; st->pl -= std::log(lg[bi] + 1e-9f); st->top1 += rk == 0; st->top5 += rk < 5; st->rank += rk; }
  }
  if (!g) return loss;
  float d = q - target;
  float dz2[L2], dh1[H1], dz1[L1]; alignas(64) float dx[HID], da[HID];
  g->l3b[bk] += d;
  for (int j = 0; j < L2; j++) { g->l3[bk][j] += d * clip01(z2[j]); dz2[j] = z2[j] > 0 && z2[j] < 1 ? d * n.l3[bk][j] : 0; g->l2b[bk][j] += dz2[j]; }
  for (int k = 0; k < H1; k++) { float t = 0; for (int j = 0; j < L2; j++) { t += dz2[j] * n.l2[bk][k][j]; g->l2[bk][k][j] += dz2[j] * h1[k]; } dh1[k] = t; }
  memset(dx, 0, sizeof dx);
  for (int k = 0; k < L1; k++) {
    float t = 0; if (z1[k] > 0 && z1[k] < 1) t += dh1[k]; if (z1[k] > -1 && z1[k] < 1) t += dh1[k + L1] * 2 * z1[k];
    dz1[k] = t; g->l1b[bk][k] += t;
    if (t != 0) { float* __restrict gw = g->l1[bk][k]; const float* __restrict w = n.l1[bk][k]; for (int i = 0; i < HID; i++) { dx[i] += t * w[i]; gw[i] += t * x[i]; } }
  }
  if (pol) {
    memset(dhp, 0, sizeof dhp);
    for (int i = 0; i < nm; i++) { float e = PW * (lg[i] - (i == bi)); int j = ix[i], m = mvs[i], v = vsrc[i], h = T.height[v]; g->pb[j] += e; g->ps[v] += e; *gt[i] += e;
      for (int k = 0; k < h; k++) { int y = r.b[T.walk[m][k]]; g->pd[k == h - 1][(v >> k) & 1][r.stm ? T.flip[y] : y] += e; }
      float* __restrict gu = g->pu[j]; const float* __restrict u = n.pu[j]; for (int k = 0; k < PH; k++) { dhp[k] += e * u[k]; gu[k] += e * hp[k]; } }
    for (int k = 0; k < PH; k++) if (zp[k] > 0 && zp[k] < 1) { float t = dhp[k]; g->p1b[k] += t; float* __restrict gw = g->p1[k]; const float* __restrict w = n.p1[k]; for (int i = 0; i < HID; i++) { dx[i] += t * w[i]; gw[i] += t * x[i]; } }
  }
  for (int p = 0; p < 2; p++) {
    const float* __restrict v = a[p]; const float* __restrict e = dx + p * H2;
    for (int i = 0; i < H2; i++) {
      float l = v[i], rr = v[i + H2];
      da[i] = l > 0 && l < 1 ? e[i] * clip01(rr) : 0.f; da[i + H2] = rr > 0 && rr < 1 ? e[i] * clip01(l) : 0.f;
    }
    for (int i = 0; i < HID; i++) g->ftb[i] += da[i];
    for (int k = 0; k < NA; k++) { float* __restrict w = g->ft[f[p][k]]; for (int i = 0; i < HID; i++) w[i] += da[i]; }
  }
  return loss;
}
static void quantize(const FNet& f, const char* path) {
  Net* n = (Net*)aligned_alloc(64, sizeof(Net)); memset((void*)n, 0, sizeof(Net));
  auto q16 = [](float x) { return (i16)std::lround(std::max(-32000.f, std::min(32000.f, x * 255))); };
  for (int i = 0; i < NF; i++) for (int j = 0; j < HID; j++) n->ft[i][j] = q16(f.ft[i][j]);
  for (int j = 0; j < HID; j++) n->ftb[j] = q16(f.ftb[j]);
  for (int b = 0; b < NB; b++) for (int k = 0; k < L1; k++) for (int i = 0; i < HID; i++)
    n->l1[b][((i / 4) * L1 + k) * 4 + i % 4] = (i8)std::max(-127l, std::min(127l, std::lround(f.l1[b][k][i] * 64)));
  memcpy(n->l1b, f.l1b, sizeof f.l1b); memcpy(n->l2, f.l2, sizeof f.l2); memcpy(n->l2b, f.l2b, sizeof f.l2b); memcpy(n->l3, f.l3, sizeof f.l3); memcpy(n->l3b, f.l3b, sizeof f.l3b);
  for (int k = 0; k < PH; k++) for (int i = 0; i < HID; i++) n->p1[((i / 4) * PH + k) * 4 + i % 4] = (i8)std::max(-127l, std::min(127l, std::lround(f.p1[k][i] * 64)));
  auto q32 = [](float x) { return (i32)std::lround(x * 8128); };
  memcpy(n->p1b, f.p1b, sizeof f.p1b); for (int i = 0; i < NM * 5; i++) { n->pb[i] = q32(f.pb[i]); for (int k = 0; k < PH; k++) n->pu[i][k] = (i16)std::max(-32000.f, std::min(32000.f, std::round(f.pu[i][k] * 64))); }
  for (int i = 0; i < 64; i++) { n->ps[i] = q32(f.ps[i]); for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) n->pd[a][b][i] = q32(f.pd[a][b][i]); }
  for (int i = 0; i < 81; i++) (&n->pt[0][0][0][0])[i] = q32((&f.pt[0][0][0][0])[i]);
  FILE* o = fopen(path, "wb"); fwrite((void*)n, sizeof(Net), 1, o); fclose(o); free(n);
}
int main(int argc, char** argv) {
  std::string out = "net.bin", init; float lr0 = 1e-3f, lrEnd = 1e-5f, lambda = 0.7f; double epochs = 10; int batch = 16384; double maxPos = 1e12;
  std::vector<std::string> files; u64 seed = 1;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; size_t k = a.find('='); if (k == std::string::npos) { files.push_back(a); continue; }
    std::string key = a.substr(0, k), v = a.substr(k + 1);
    if (key == "out") out = v; else if (key == "init") init = v; else if (key == "lr") lr0 = atof(v.c_str()); else if (key == "lrend") lrEnd = atof(v.c_str());
    else if (key == "lambda") lambda = atof(v.c_str()); else if (key == "epochs") epochs = atof(v.c_str()); else if (key == "batch") batch = atoi(v.c_str());
    else if (key == "pw") PW = atof(v.c_str()); else if (key == "threads") THREADS = atoi(v.c_str()); else if (key == "seed") seed = atoi(v.c_str()); else if (key == "max") maxPos = atof(v.c_str());
  }
  for (int s = 0; s < 12; s++) for (int m = 0; m < NM; m++) { int c = m / 6, d = m % 6; if (T.nb[c][d] < 0) continue; int c2 = T.sym[s][c], t = T.sym[s][T.nb[c][d]]; for (int e = 0; e < 6; e++) if (T.nb[c2][e] == t) symMove[s][m] = c2 * 6 + e; }
  std::vector<Rec> D;
  const size_t tabA = offsetof(FNet, pb) / 4, tabB = NW;   // small policy tables learn faster
  for (auto& fn : files) {
    FILE* f = fopen(fn.c_str(), "rb"); if (!f) { printf("no %s\n", fn.c_str()); return 1; }
    fseek(f, 0, SEEK_END); size_t n = ftell(f) / sizeof(Rec); fseek(f, 0, SEEK_SET);
    size_t o = D.size(); D.resize(o + n); if (fread(D.data() + o, sizeof(Rec), n, f) != n) return 1; fclose(f);
  }
  // hold out the last 1% block of every file's tail
  size_t nv = std::min<size_t>(200000, D.size() / 50), nt = D.size() - nv;
  if (nt > maxPos) nt = (size_t)maxPos;
  printf("%zu train, %zu val, HID %d\n", nt, nv, HID);
  FNet* n = (FNet*)aligned_alloc(64, (sizeof(FNet) + 63) / 64 * 64); memset(n, 0, sizeof *n);
  std::mt19937_64 rg(seed); std::normal_distribution<float> N01;
  if (!init.empty()) { FILE* f = fopen(init.c_str(), "rb"); if (!f || fread(n, sizeof *n, 1, f) != 1) return 1; fclose(f); }
  else {
    for (auto& r : n->ft) for (auto& x : r) x = 0.03f * N01(rg);
    for (auto& x : n->ftb) x = 0.4f;
    for (int b = 0; b < NB; b++) {
      for (int k = 0; k < L1; k++) for (int i = 0; i < HID; i++) n->l1[b][k][i] = b ? n->l1[0][k][i] : N01(rg) * 2.f / std::sqrt((float)HID);
      for (int k = 0; k < H1; k++) for (int j = 0; j < L2; j++) n->l2[b][k][j] = b ? n->l2[0][k][j] : N01(rg) * 0.25f;
      for (int j = 0; j < L2; j++) { n->l3[b][j] = b ? n->l3[0][j] : N01(rg) * 0.25f; n->l2b[b][j] = 0.2f; }
      for (int k = 0; k < L1; k++) n->l1b[b][k] = 0.2f;
    }
    for (auto& r : n->p1) for (auto& x : r) x = N01(rg) * 2.f / std::sqrt((float)HID);
    for (auto& x : n->p1b) x = 0.2f;
    for (auto& r : n->pu) for (auto& x : r) x = 0.05f * N01(rg);
  }
  auto mk = [&] { FNet* x = (FNet*)aligned_alloc(64, (sizeof(FNet) + 63) / 64 * 64); memset(x, 0, sizeof *x); return x; };
  std::vector<FNet*> G; for (int i = 0; i < THREADS; i++) G.push_back(mk());
  FNet *M = mk(), *V = mk();
  std::vector<u32> idx(nt); for (size_t i = 0; i < nt; i++) idx[i] = i;
  size_t total = (size_t)(epochs * nt / batch), pos = 0; double runLoss = 0; size_t runN = 0;
  std::shuffle(idx.begin(), idx.end(), rg);
  auto t0 = std::chrono::steady_clock::now(); size_t every = std::max<size_t>(1, total / 12);
  auto target = [&](const Rec& r) { float w = (r.win == 1) == (r.stm == 0); if (r.pad) return 1.f / (1.f + std::exp(-r.score / EVAL_SCALE)); return lambda / (1.f + std::exp(-r.score / EVAL_SCALE)) + (1 - lambda) * w; };
  for (size_t it = 1; it <= total; it++) {
    if (pos + batch > nt) { std::shuffle(idx.begin(), idx.end(), rg); pos = 0; }
    float pr = (float)it / total, warm = std::min(1.f, it / 200.f);
    float lr = warm * (lrEnd + (lr0 - lrEnd) * 0.5f * (1 + std::cos(3.14159f * pr)));
    std::vector<double> L(THREADS); u64 bs = rg();
    float c1 = 1 / (1 - std::pow(0.9f, (float)it)), c2 = 1 / (1 - std::pow(0.999f, (float)it)); float inv = 1.f / batch;
    par([&](int t) {
      u64 rs = bs + t * 7777; double l = 0;
      for (int i = batch * (i64)t / THREADS; i < batch * (i64)(t + 1) / THREADS; i++) { const Rec& r = D[idx[pos + i]]; __builtin_prefetch(&D[idx[std::min(nt - 1, pos + i + 8)]]); l += step(*n, r, rng64(rs) % 12, target(r), G[t]); }
      L[t] = l;
    });
    par([&](int t) {
      size_t a = NW * t / THREADS & ~15ull, b = t == THREADS - 1 ? NW : NW * (t + 1) / THREADS & ~15ull;
      float* __restrict w = (float*)n; float* __restrict m = (float*)M; float* __restrict v = (float*)V;
      constexpr size_t CH = 1024;
      for (size_t s = a; s < b; s += CH) {
        size_t e = std::min(b, s + CH); alignas(64) float g[CH]; memset(g, 0, sizeof g);
        for (auto* gt : G) { float* __restrict x = (float*)gt; for (size_t i = s; i < e; i++) { g[i - s] += x[i]; x[i] = 0; } }
        for (size_t i = s; i < e; i++) {
          float y = g[i - s] * inv; m[i] = 0.9f * m[i] + 0.1f * y; v[i] = 0.999f * v[i] + 0.001f * y * y;
          w[i] -= (i >= tabA && i < tabB ? 10 : 1) * lr * m[i] * c1 / (std::sqrt(v[i] * c2) + 1e-8f);
        }
      }
    });
    for (auto& b : n->l1) for (auto& k : b) for (auto& x : k) x = std::max(-1.98f, std::min(1.98f, x));
    for (auto& k : n->p1) for (auto& x : k) x = std::max(-1.98f, std::min(1.98f, x));
    pos += batch; for (double x : L) runLoss += x; runN += batch;
    if (it % every == 0 || it == total) {
      std::vector<double> vl(THREADS), va(THREADS); std::vector<Stat> sv(THREADS);
      par([&](int t) { for (size_t i = nv * t / THREADS; i < nv * (t + 1) / THREADS; i++) { const Rec& r = D[D.size() - nv + i]; float o; if (r.pad) continue; vl[t] += step(*n, r, 0, target(r), nullptr, &o, &sv[t]); float w = (r.win == 1) == (r.stm == 0); va[t] += (o > 0) == (w > 0.5f); } });
      double a = 0, b = 0; for (int t = 0; t < THREADS; t++) { a += vl[t]; b += va[t]; }
      double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
      double nr = 0; for (size_t i = 0; i < nv; i++) nr += !D[D.size() - nv + i].pad;
      Stat S; for (auto& q : sv) { S.pl += q.pl; S.top1 += q.top1; S.top5 += q.top5; S.rank += q.rank; }
      printf("it %zu/%zu lr %.2e train %.5f val %.5f winacc %.4f pol %.3f top1 %.3f top5 %.3f rank %.1f  %.0fs %.0fk pos/s\n", it, total, lr, runLoss / runN, a / nr, b / nr, S.pl / nr, S.top1 / nr, S.top5 / nr, S.rank / nr, el, it * (double)batch / el / 1000); fflush(stdout);
      runLoss = 0; runN = 0;
    }
  }
  quantize(*n, out.c_str());
  FILE* f = fopen((out + ".f").c_str(), "wb"); fwrite(n, sizeof *n, 1, f); fclose(f);
}
