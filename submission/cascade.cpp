#include "cascade.h"

int MAXPLY = 150;
const char* DIRN[6] = {"E", "NE", "NW", "W", "SW", "SE"};
static const int DQ[6] = {1, 1, 0, -1, -1, 0}, DR[6] = {0, -1, -1, 0, 1, 1};

Tables::Tables() {
  memset(this, 0, sizeof *this);
  int idx[9][9]; memset(idx, -1, sizeof idx);
  int n = 0;
  for (int rr = -4; rr <= 4; rr++) {
    int a = std::max(-4, -4 - rr), b = std::min(4, 4 - rr);
    for (int qq = a; qq <= b; qq++) {
      q[n] = qq; r[n] = rr; idx[qq + 4][rr + 4] = n;
      name[n][0] = 'a' + rr + 4; name[n][1] = '1' + qq - a; n++;
    }
  }
  auto at = [&](int a, int b) { return (abs(a) > 4 || abs(b) > 4 || abs(a + b) > 4) ? -1 : idx[a + 4][b + 4]; };
  for (int c = 0; c < NC; c++) for (int d = 0; d < 6; d++) nb[c][d] = at(q[c] + DQ[d], r[c] + DR[d]);
  for (int c = 0; c < NC; c++) for (int d0 = 0; d0 < 6; d0++) {
    int m = c * 6 + d0;
    if (nb[c][d0] < 0) continue;
    dirMask[c] |= 1 << d0; moveList[c][nDirs[c]++] = d0;
    int p = c, d = d0; u64 seen = 1ull << c; dupLen[m] = 5;
    for (int i = 0; i < 5; i++) {
      if (nb[p][d] < 0) d = (d + 3) % 6;
      p = nb[p][d]; walk[m][i] = p;
      if ((seen >> p & 1) && dupLen[m] == 5) dupLen[m] = std::min<int>(dupLen[m], i);
      seen |= 1ull << p;
    }
  }
  for (int v = 1; v < 256; v++) {
    int h = 31 - __builtin_clz(v);
    height[v] = h; blacks[v] = __builtin_popcount(v ^ (1 << h));
    topc[v] = h == 0 ? -1 : (v >> (h - 1)) & 1;
    flip[v] = v ^ ((1 << h) - 1);
    if (v < 128) for (int c = 0; c < 2; c++) next[v][c] = (v ^ (1 << h)) | (c << h) | (2 << h);
  }
  for (int me = 0; me < 2; me++) for (int v = 1; v < 64; v++) {
    ctrl[me][v] = topc[v] < 0 ? 0 : topc[v] == me ? 1 : -1;
    for (int c = 0; c < 2; c++) {
      int nv = next[v][c], g;
      if (nv >= 64) g = me == 0 ? blacks[nv] : height[nv] - blacks[nv];
      else g = c == me ? 1 : -1;
      drop[me][v][c] = g - ctrl[me][v];
    }
  }
  for (int s = 0; s < 12; s++) for (int c = 0; c < NC; c++) {
    int a = q[c], b = r[c];
    if (s >= 6) std::swap(a, b);
    for (int k = 0; k < s % 6; k++) { int na = -b, nbv = a + b; a = na; b = nbv; }
    sym[s][c] = at(a, b);
  }
  u64 s = 0x1234567;
  for (auto& row : zob) for (auto& x : row) x = rng64(s);
  zobSide = rng64(s);
  for (auto& x : zobCap) x = rng64(s);
  for (auto& x : zobPly) x = rng64(s);
}
const Tables T;

void Pos::recompute() {
  own[0] = own[1] = 0; key = 0; pieces = 0;
  for (int c = 0; c < NC; c++) {
    key ^= T.zob[c][b[c]]; pieces += T.height[b[c]];
    if (b[c] > 1) own[T.topc[b[c]]] |= 1ull << c;
  }
  for (int c = NC; c < 64; c++) b[c] = 1;
  if (stm) key ^= T.zobSide;
}
void Pos::initial(u32 a) {
  memset(this, 0, sizeof *this); memset(b, 1, sizeof b);
  for (int c = 0; c < NC / 2; c++) {
    a += 0x9e3779b9u; u32 z = a;
    z = (z ^ (z >> 16)) * 0x21f0aaadu; z = (z ^ (z >> 15)) * 0x735a2d97u; z ^= z >> 15;
    b[c] = 2 | (z & 1); b[NC - 1 - c] = 2 | ((z & 1) ^ 1);
  }
  recompute();
}
bool Pos::parse(const char* s) {
  memset(this, 0, sizeof *this); memset(b, 1, sizeof b);
  while (*s == ' ') s++;
  int c = 0;
  for (; *s && *s != ' '; s++) {
    if (*s == ',' || *s == '/') { c++; continue; }
    if (c >= NC) return false;
    if (*s == 'w') b[c] = T.next[b[c]][0];
    else if (*s == 'b') b[c] = T.next[b[c]][1];
    else if (*s != '-') return false;
    if (b[c] >= 64) return false;
  }
  if (c != NC - 1) return false;
  char sd; int pl, cw, cb;
  if (sscanf(s, " %c %d %d %d", &sd, &pl, &cw, &cb) != 4) return false;
  stm = sd == 'b'; ply = pl; cap[0] = cw; cap[1] = cb;
  recompute();
  return true;
}
std::string Pos::csn() const {
  std::string o;
  for (int c = 0; c < NC; c++) {
    if (c) o += T.r[c] != T.r[c - 1] ? '/' : ',';
    if (b[c] == 1) o += '-';
    for (int i = 0; i < T.height[b[c]]; i++) o += (b[c] >> i & 1) ? 'b' : 'w';
  }
  char t[64]; snprintf(t, sizeof t, " %c %d %d %d", stm ? 'b' : 'w', ply, cap[0], cap[1]);
  return o + t;
}
std::string moveStr(int m) { return std::string(T.name[m / 6]) + DIRN[m % 6]; }
int parseMoveStr(const char* s) {
  for (int m = 0; m < NM; m++) if (T.nb[m / 6][m % 6] >= 0 && moveStr(m) == s) return m;
  return -1;
}

// ---------------------------------------------------------------- network
Net* NET = nullptr;
bool loadNetMem(const u8* data, size_t len) {
  if (len < sizeof(Net)) return false;
  if (!NET) NET = (Net*)aligned_alloc(64, sizeof(Net));
  memcpy((void*)NET, data, sizeof(Net));
  return true;
}
bool loadNetFile(const char* path) {
  FILE* f = fopen(path, "rb"); if (!f) return false;
  std::vector<u8> v(sizeof(Net));
  size_t n = fread(v.data(), 1, v.size(), f); fclose(f);
  return n == v.size() && loadNetMem(v.data(), n);
}

static inline int featCell(int persp, int c, int v) { return c * 64 + (persp ? T.flip[v] : v); }
static inline int featCap(int persp, int cd) { return F_CELL + capIdx(persp ? -cd : cd); }
static inline int featPly(int ply) { return F_CELL + F_CAP + plyBucketF(ply); }

void accRefresh(const Pos& p, Acc& a) {
  for (int s = 0; s < 2; s++) {
    i16* v = a.v[s];
    memcpy(v, NET->ftb, sizeof NET->ftb);
    auto add = [&](int f) { const i16* w = NET->ft[f]; for (int i = 0; i < HID; i++) v[i] += w[i]; };
    for (int c = 0; c < NC; c++) add(featCell(s, c, p.b[c]));
    add(featCap(s, p.capDiff())); add(featPly(p.ply));
  }
}
void accUpdate(const Pos& from, const Pos& to, const Delta& d, const Acc& a, Acc& b) {
  for (int s = 0; s < 2; s++) {
    const i16 *ad[8], *su[8]; int n = 0;
    for (int i = 0; i < d.n; i++) { su[n] = NET->ft[featCell(s, d.cell[i], d.from[i])]; ad[n++] = NET->ft[featCell(s, d.cell[i], d.to[i])]; }
    int f0 = featCap(s, from.capDiff()), f1 = featCap(s, to.capDiff());
    if (f0 != f1) { su[n] = NET->ft[f0]; ad[n++] = NET->ft[f1]; }
    f0 = featPly(from.ply); f1 = featPly(to.ply);
    if (f0 != f1) { su[n] = NET->ft[f0]; ad[n++] = NET->ft[f1]; }
#if defined(__AVX2__)
    constexpr int R = 8;
    for (int i = 0; i < HID; i += 16 * R) {
      __m256i r[R];
      for (int k = 0; k < R; k++) r[k] = _mm256_load_si256((const __m256i*)(a.v[s] + i + 16 * k));
      for (int j = 0; j < n; j++) {
        const __m256i* x = (const __m256i*)(ad[j] + i); const __m256i* y = (const __m256i*)(su[j] + i);
        for (int k = 0; k < R; k++) r[k] = _mm256_sub_epi16(_mm256_add_epi16(r[k], x[k]), y[k]);
      }
      for (int k = 0; k < R; k++) _mm256_store_si256((__m256i*)(b.v[s] + i + 16 * k), r[k]);
    }
#else
    memcpy(b.v[s], a.v[s], sizeof b.v[s]);
    for (int j = 0; j < n; j++) for (int i = 0; i < HID; i++) b.v[s][i] += ad[j][i] - su[j][i];
#endif
  }
}

static inline void transform(const Pos& p, const Acc& a, u8* x) {
  constexpr int H2 = HID / 2;
  for (int s = 0; s < 2; s++) {
    const i16* v = a.v[p.stm ^ s];
    u8* o = x + s * H2;
#if defined(__AVX2__)
    const __m256i z = _mm256_setzero_si256(), m = _mm256_set1_epi16(255);
    for (int i = 0; i < H2; i += 32) {
      auto f = [&](int j) {
        __m256i l = _mm256_min_epi16(m, _mm256_max_epi16(z, _mm256_load_si256((const __m256i*)(v + j))));
        __m256i r = _mm256_min_epi16(m, _mm256_max_epi16(z, _mm256_load_si256((const __m256i*)(v + H2 + j))));
        return _mm256_srli_epi16(_mm256_mullo_epi16(l, r), 9);
      };
      __m256i y = _mm256_permute4x64_epi64(_mm256_packus_epi16(f(i), f(i + 16)), 0xD8);
      _mm256_store_si256((__m256i*)(o + i), y);
    }
#else
    for (int i = 0; i < H2; i++) {
      int l = std::min(255, std::max<int>(0, v[i])), r = std::min(255, std::max<int>(0, v[i + H2]));
      o[i] = (l * r) >> 9;
    }
#endif
  }
}

int netEval(const Pos& p, const Acc& a) {
  const Net& N = *NET;
  int bk = outBucket(p.ply);
  alignas(64) u8 x[HID];
  transform(p, a, x);
  alignas(32) i32 s1[L1];
#if defined(__AVX2__)
  static_assert(L1 == 16, "L1");
  __m256i s0 = _mm256_setzero_si256(), s2 = s0; const __m256i one = _mm256_set1_epi16(1);
  const i32* xi = (const i32*)x;
  const i8* w = N.l1[bk];
  for (int g = 0; g < HID / 4; g++) {
    if (!xi[g]) continue;
    __m256i in = _mm256_set1_epi32(xi[g]);
    const __m256i* wp = (const __m256i*)(w + g * 4 * L1);
    s0 = _mm256_add_epi32(s0, _mm256_madd_epi16(_mm256_maddubs_epi16(in, wp[0]), one));
    s2 = _mm256_add_epi32(s2, _mm256_madd_epi16(_mm256_maddubs_epi16(in, wp[1]), one));
  }
  _mm256_store_si256((__m256i*)s1, s0); _mm256_store_si256((__m256i*)(s1 + 8), s2);
#else
  for (int k = 0; k < L1; k++) {
    int t = 0;
    for (int g = 0; g < HID / 4; g++) for (int j = 0; j < 4; j++) t += x[g * 4 + j] * N.l1[bk][(g * L1 + k) * 4 + j];
    s1[k] = t;
  }
#endif
  constexpr float SC = 1.f / (65025.f / 512.f * 64.f);
  float h1[2 * L1];
  for (int k = 0; k < L1; k++) {
    float t = std::min(1.f, std::max(0.f, s1[k] * SC + N.l1b[bk][k]));
    float u = std::min(1.f, std::max(-1.f, s1[k] * SC + N.l1b[bk][k]));
    h1[k] = t; h1[k + L1] = u * u;
  }
  alignas(32) float h2[L2];
  memcpy(h2, N.l2b[bk], sizeof h2);
  for (int k = 0; k < 2 * L1; k++) { float t = h1[k]; const float* w2 = N.l2[bk][k]; for (int j = 0; j < L2; j++) h2[j] += t * w2[j]; }
  float o = N.l3b[bk];
  for (int j = 0; j < L2; j++) { float t = std::min(1.f, std::max(0.f, h2[j])); o += t * N.l3[bk][j]; }
  o *= EVAL_SCALE;
  return (int)std::min(8000.f, std::max(-8000.f, o));
}

void netPolicy(const Pos& p, const Acc& a, const u16* mv, int n, int* out) {
  const Net& N = *NET;
  alignas(64) u8 x[HID]; alignas(32) i32 s[PH]; alignas(32) i16 hq[PH];
  transform(p, a, x);
#if defined(__AVX2__)
  static_assert(PH == 32, "PH");
  __m256i r[4]; for (auto& y : r) y = _mm256_setzero_si256();
  const __m256i one = _mm256_set1_epi16(1); const i32* xi = (const i32*)x;
  for (int g = 0; g < HID / 4; g++) {
    if (!xi[g]) continue;
    __m256i in = _mm256_set1_epi32(xi[g]); const __m256i* wp = (const __m256i*)(N.p1 + g * 4 * PH);
    for (int k = 0; k < 4; k++) r[k] = _mm256_add_epi32(r[k], _mm256_madd_epi16(_mm256_maddubs_epi16(in, _mm256_loadu_si256(wp + k)), one));
  }
  for (int k = 0; k < 4; k++) _mm256_store_si256((__m256i*)(s + 8 * k), r[k]);
#else
  for (int k = 0; k < PH; k++) { int t = 0; for (int g = 0; g < HID / 4; g++) for (int j = 0; j < 4; j++) t += x[g * 4 + j] * N.p1[(g * PH + k) * 4 + j]; s[k] = t; }
#endif
  constexpr float SC = 1.f / (65025.f / 512.f * 64.f);
  for (int k = 0; k < PH; k++) hq[k] = (i16)(std::min(1.f, std::max(0.f, s[k] * SC + N.p1b[k])) * 127.f + 0.5f);
  u8 vb[64]; const u8* bd = p.b;
  if (p.stm) { for (int i = 0; i < 64; i++) vb[i] = T.flip[p.b[i]]; bd = vb; }
  u8 att[64], def[64]; landMap(p, p.stm ^ 1, att); landMap(p, p.stm, def);
  for (int i = 0; i < n; i++) {
    int m = mv[i], v = bd[m / 6], h = T.height[v], ix = m * 5 + h - 1;
    int t = N.pb[ix] + N.ps[v];
    const u8* w = T.walk[m];
    for (int k = 0; k < h; k++) t += N.pd[k == h - 1][(v >> k) & 1][bd[w[k]]];
    { int l = w[h - 1]; t += N.pt[std::min<int>(att[m / 6], 2)][std::min<int>(att[l], 2)][std::min<int>(def[l] - 1, 2)][T.topc[bd[l]] + 1]; }
    const i16* u = N.pu[ix];
#if defined(__AVX2__)
    __m256i q = _mm256_add_epi32(_mm256_madd_epi16(_mm256_load_si256((const __m256i*)hq), _mm256_loadu_si256((const __m256i*)u)),
                                 _mm256_madd_epi16(_mm256_load_si256((const __m256i*)(hq + 16)), _mm256_loadu_si256((const __m256i*)(u + 16))));
    __m128i y = _mm_add_epi32(_mm256_castsi256_si128(q), _mm256_extracti128_si256(q, 1));
    y = _mm_add_epi32(y, _mm_shuffle_epi32(y, 0x4E)); y = _mm_add_epi32(y, _mm_shuffle_epi32(y, 0xB1));
    t += _mm_cvtsi128_si32(y);
#else
    for (int k = 0; k < PH; k++) t += hq[k] * u[k];
#endif
    out[i] = t >> 3;
  }
}

// ---------------------------------------------------------------- search
bool Params::set(const char* k, int v) {
#define X(n, d) if (!strcmp(k, #n)) { n = v; return true; }
  PARAMS(X)
#undef X
  return false;
}

Search::Search(int mb) {
  u64 n = 1; while (n * 2 * sizeof(TTE) <= (u64)mb << 20) n *= 2;
  ttv.resize(n + 4); tt = (TTE*)(((uintptr_t)ttv.data() + 63) & ~(uintptr_t)63);
  ttMask = (n - 1) & ~3ull;
  clear(); initLmr();
}
void Search::initLmr() {
  for (int d = 0; d < 64; d++) for (int n = 0; n < 256; n++)
    lmr[d][n] = d && n ? (int)(1024 * (P.lmrBase / 100.0 + log(d) * log(n) * 100.0 / P.lmrDiv)) : 0;
}
void Search::clear() {
  std::fill(ttv.begin(), ttv.end(), TTE{});
  memset(hist, 0, sizeof hist); memset(cont, 0, sizeof cont); memset(corrH, 0, sizeof corrH);
  memset(killers, 0, sizeof killers); gen = 0;
}
void Search::checkTime() {
  if (nodes >= nodeLimit) stop = true;
  if (timed && (nodes & 255) == 0 && std::chrono::steady_clock::now() >= deadline) stop = true;
}
void Search::ensureAcc(int ply) {
  int k = ply; while (!accOk[k]) k--;
  for (k++; k <= ply; k++) { accUpdate(pos[k - 1], pos[k], del[k], acc[k - 1], acc[k]); accOk[k] = true; }
}
int Search::eval(int ply) {
  const Pos& p = pos[ply];
  if (!NET) { int m = p.margin2() * 25; return p.stm ? -m : m; }
  ensureAcc(ply);
  return netEval(p, acc[ply]);
}
void Search::play(int ply, int m) {
  makeMove(pos[ply], pos[ply + 1], m, del[ply + 1]);
  accOk[ply + 1] = false; moveAt[ply] = m;
  nodes++;
}

int Search::qs(int ply, int alpha, int beta, int left) {
  const Pos& p = pos[ply];
  if (p.terminal() || decided(p)) return termScore(p);
  u64 h = 0; TTE* e = nullptr; int raw; bool have = false;
  if (P.qsTT) {
    h = p.hash(); e = tt + (h & ttMask);
    for (int i = 0; i < 4; i++) if (e[i].key == (u32)(h >> 32) && e[i].genBound & 3) {
      const TTE& x = e[i]; int b = x.genBound & 3; raw = x.eval; have = true;
      if (beta - alpha == 1 && (b == 3 || (b == 1 && x.score >= beta) || (b == 2 && x.score <= alpha))) return x.score;
      break;
    }
  }
  if (!have) raw = eval(ply);
  int best = raw, alpha0 = alpha;
  if (best >= beta || left <= 0 || ply >= MAXD) return best;
  alpha = std::max(alpha, best);
  u16 mv[NM]; int sc[NM]; int n = genMoves(p, mv), k = 0;
  for (int i = 0; i < n; i++) { int g = moveGain(p, mv[i]); if (g >= P.qsGain) { mv[k] = mv[i]; sc[k++] = g; } }
  for (int i = 0; i < k; i++) {
    int j = i; for (int t = i + 1; t < k; t++) if (sc[t] > sc[j]) j = t;
    std::swap(sc[i], sc[j]); std::swap(mv[i], mv[j]);
    if (P.qsDelta && raw + P.qsDelta + P.qsDeltaG * sc[i] <= alpha) break;
    checkTime(); if (stop) return 0;
    play(ply, mv[i]);
    int v = -qs(ply + 1, -beta, -alpha, left - 1);
    if (stop) return 0;
    if (v > best) { best = v; if (v > alpha) { alpha = v; if (v >= beta) break; } }
  }
  if (P.qsTT && !have) {
    TTE* w = e; for (int i = 1; i < 4; i++) { auto val = [&](TTE& x) { return x.genBound & 3 ? x.depth - 4 * (((gen - (x.genBound >> 2)) & 63)) : -1000; }; if (val(e[i]) < val(*w)) w = e + i; }
    w->key = h >> 32; w->score = best; w->eval = raw; w->move = 0xffff; w->depth = 0; w->genBound = (gen & 63) << 2 | (best >= beta ? 1 : best > alpha0 ? 3 : 2);
  }
  return best;
}

// Index of the largest of s[0..n); s must have room for 8 values past the end.
static inline int argmax(int* s, int n) {
#if defined(__AVX2__)
  int e = (n + 7) & ~7;
  for (int i = n; i < e; i++) s[i] = INT32_MIN;
  __m256i m = _mm256_loadu_si256((const __m256i*)s);
  for (int i = 8; i < e; i += 8) m = _mm256_max_epi32(m, _mm256_loadu_si256((const __m256i*)(s + i)));
  __m128i y = _mm_max_epi32(_mm256_castsi256_si128(m), _mm256_extracti128_si256(m, 1));
  y = _mm_max_epi32(y, _mm_shuffle_epi32(y, 0x4E)); y = _mm_max_epi32(y, _mm_shuffle_epi32(y, 0xB1));
  __m256i t = _mm256_broadcastd_epi32(y);
  for (int i = 0;; i += 8) {
    int k = _mm256_movemask_ps(_mm256_castsi256_ps(_mm256_cmpeq_epi32(t, _mm256_loadu_si256((const __m256i*)(s + i)))));
    if (k) return i + __builtin_ctz(k);
  }
#else
  int j = 0; for (int i = 1; i < n; i++) if (s[i] > s[j]) j = i;
  return j;
#endif
}
static inline void upd(i16& h, int b) { h += b - h * std::abs(b) / 16384; }

int Search::negamax(int ply, int alpha, int beta, int depth, bool cut) {
  const Pos& p = pos[ply];
  const bool pv = beta - alpha > 1, root = ply == 0; const int ex = excl[ply]; excl[ply] = -1;
  if (!root && (p.terminal() || decided(p))) return termScore(p);
  if (depth <= 0) return qs(ply, alpha, beta, P.qsMax);
  if (ply >= MAXD) return eval(ply);
  checkTime(); if (stop) return 0;

  // transposition table
  u64 h = p.hash(); TTE* e = tt + (h & ttMask); u32 hk = h >> 32; TTE* hit = nullptr;
  for (int i = 0; i < 4; i++) if (e[i].key == hk && e[i].genBound & 3) { hit = e + i; break; }
  int ttMove = -1, ttScore = 0, ttDepth = -1, ttBound = 0;
  if (hit) {
    ttMove = hit->move == 0xffff ? -1 : hit->move; ttScore = hit->score; ttDepth = hit->depth; ttBound = hit->genBound & 3;
    if (!pv && ex < 0 && ttDepth >= depth && (ttBound == 3 || (ttBound == 1 && ttScore >= beta) || (ttBound == 2 && ttScore <= alpha))) return ttScore;
  }
  if (P.iir && ttMove < 0 && depth >= 4 && (pv || cut)) depth--;

  int raw = hit ? hit->eval : eval(ply);
  int me = p.stm;
  i16& ch = corrH[me][p.key >> 20 & 16383];
  int ev = raw;
  (void)ch;
  if (hit && std::abs(ttScore) < WINB && (ttBound == 3 || (ttBound == 1 && ttScore > ev) || (ttBound == 2 && ttScore < ev))) ev = ttScore;
  evals[ply] = raw;
  bool improving = ply >= 2 ? raw > evals[ply - 2] : false;
  killers[ply + 1][0] = killers[ply + 1][1] = 0xffff;

  if (!root && !pv && ex < 0 && std::abs(beta) < WINB) {
    if (depth <= P.rfpDepth && ev - P.rfpMargin * (depth - improving) >= beta) return ev;
    if (P.razor && depth <= 3 && ev + P.razor * depth <= alpha) { int v = qs(ply, alpha, beta, P.qsMax); if (stop) return 0; if (v <= alpha) return v; }
    if (depth >= P.nmpDepth && ev >= beta && moveAt[ply - 1] >= 0 && p.ply + depth < MAXPLY && p.own[me ^ 1]) {
      Pos& o = pos[ply + 1]; o = p; o.stm ^= 1; o.ply++; o.key ^= T.zobSide; del[ply + 1].n = 0; accOk[ply + 1] = false; moveAt[ply] = -1; nodes++;
      int r = P.nmpR + depth / P.nmpDiv + std::min(2, (ev - beta) / 150);
      int v = -negamax(ply + 1, -beta, -beta + 1, depth - r, !cut);
      if (stop) return 0;
      if (v >= beta) return v >= WINB ? beta : v;
    }
  }

  u16 mv[NM]; int sc[NM + 8]; i8 gn[NM];
  int n = genMoves(p, mv);
  int m1 = ply >= 1 ? moveAt[ply - 1] : -1, m2 = ply >= 2 ? moveAt[ply - 2] : -1;
  const i16* c1 = m1 >= 0 && P.cont1 ? cont[0][m1] : nullptr; const i16* c2 = m2 >= 0 && P.cont2 ? cont[1][m2] : nullptr;
  int pol[NM]; const bool usePol = P.polW && NET && depth >= P.polDepth;
  if (usePol) { ensureAcc(ply); netPolicy(p, acc[ply], mv, n, pol); i64 t = 0; for (int i = 0; i < n; i++) t += pol[i]; t /= n; for (int i = 0; i < n; i++) pol[i] -= t; }
  else memset(pol, 0, n * sizeof(int));
  for (int i = 0; i < n; i++) {
    int m = mv[i];
    if (m == ttMove) { sc[i] = 1 << 28; gn[i] = 9; continue; }
    int g = moveGain(p, m); gn[i] = g;
    int s = hist[me][m][T.height[p.b[m / 6]] - 1] + g * P.gainW;
    if (usePol) s += pol[i] * P.polW / 16;
    if (c1) s += c1[m];
    if (c2) s += c2[m];
    if (m == killers[ply][0] || m == killers[ply][1]) s += P.killW;
    sc[i] = s;
  }

  int best = -INF, bestM = -1, alpha0 = alpha;
  u16 tried[NM]; int nt = 0;
  for (int i = 0; i < n; i++) {
    int j = argmax(sc, n);
    int m = mv[j], hs = sc[j] - gn[j] * P.gainW - pol[j] * P.polW / 16;
    sc[j] = INT32_MIN;
    if (m == ex) continue;
    int red = lmr[std::min(depth, 63)][std::min(i + 1, 255)];
    if (!root && best > -WINB) {
      int ld = std::max(0, depth - 1 - red / 1024);
      if (depth <= P.lmpDepth && i >= (P.lmpBase + P.lmpMul * depth * depth) / (improving ? 1 : 2) + 1) break;
      if (!pv && ld <= P.futDepth && m != ttMove && raw + P.futBase + P.futMul * ld + P.futGain * gn[j] <= alpha) continue;
      if (depth <= P.hpDepth && hs < -P.hpMul * depth) continue;
    }
    int ext = 0;
    if (P.seDepth && !root && m == ttMove && ex < 0 && depth >= P.seDepth && ttDepth >= depth - 3 && (ttBound & 1) && std::abs(ttScore) < WINB && ply < 2 * rootDepth) {
      int sb = ttScore - P.seMul * depth / 4;
      excl[ply] = m;
      int v = negamax(ply, sb - 1, sb, (depth - 1) / 2, cut);
      excl[ply] = -1;
      if (stop) return 0;
      if (v < sb) ext = 1 + (P.seDbl && !pv && v < sb - P.seDbl);
      else if (sb >= beta) return sb;
      else if (ttScore >= beta) ext = -1;
    }
    play(ply, m);
    tried[nt++] = m;
    int v;
    if (nt == 1) v = -negamax(ply + 1, -beta, -alpha, depth - 1 + ext, pv ? false : !cut);
    else {
      int r = 0;
      if (depth >= 2 && i >= 1 + pv) {
        r = red;
        if (pv) r -= 1024;
        if (cut) r += 1024;
        if (!improving) r += 512;
        r -= hs * 1024 / P.lmrHist + pol[j] * P.polLmr / 100;
        r = std::max(0, std::min(r / 1024, depth - 1));
      }
      v = -negamax(ply + 1, -alpha - 1, -alpha, depth - 1 - r, true);
      if (!stop && v > alpha && r > 0) v = -negamax(ply + 1, -alpha - 1, -alpha, depth - 1, !cut);
      if (!stop && v > alpha && pv) v = -negamax(ply + 1, -beta, -alpha, depth - 1, false);
    }
    if (stop) return 0;
    if (v > best) {
      best = v;
      if (v > alpha) {
        alpha = v; bestM = m;
        if (root) { bestMove = m; bestScore = v; }
        if (v >= beta) break;
      }
    }
  }
  if (best == -INF) best = alpha0;   // everything pruned (cannot happen: first move is always searched)

  if (ex >= 0) return best;
  if (bestM >= 0 && best >= beta) {
    int b = std::min(P.histMax, P.histMul * depth);
    auto one = [&](int m, int x) {
      upd(hist[me][m][T.height[p.b[m / 6]] - 1], x);
      if (m1 >= 0) upd(cont[0][m1][m], x);
      if (m2 >= 0) upd(cont[1][m2][m], x);
    };
    one(bestM, b);
    for (int i = 0; i < nt; i++) if (tried[i] != bestM) one(tried[i], -b);
    if (killers[ply][0] != bestM) { killers[ply][1] = killers[ply][0]; killers[ply][0] = bestM; }
  }

  // store
  int bound = best >= beta ? 1 : best > alpha0 ? 3 : 2;
  TTE* w = hit;
  if (!w) { w = e; for (int i = 1; i < 4; i++) { auto val = [&](TTE& x) { return x.genBound & 3 ? x.depth - 4 * (((gen - (x.genBound >> 2)) & 63)) : -1000; }; if (val(e[i]) < val(*w)) w = e + i; } }
  if (bound == 3 || !hit || depth + 3 >= ttDepth || (hit->genBound >> 2) != (gen & 63)) {
    if (bestM >= 0 || !hit) w->move = bestM >= 0 ? bestM : 0xffff;
    w->key = hk; w->score = best; w->eval = raw; w->depth = depth; w->genBound = (gen & 63) << 2 | bound;
  }
  return best;
}

int Search::think(const Pos& p, int maxDepth) {
  pos[0] = p; nodes = 0; stop = false; gen++; doneDepth = 0; bestScore = 0;
  if (NET) accRefresh(p, acc[0]);
  accOk[0] = true;
  u16 mv[NM]; int n = genMoves(p, mv);
  if (!n) { bestMove = 0xffff; return -1; }
  bestMove = mv[0];
  for (auto& k : killers) k[0] = k[1] = 0xffff;
  for (auto& side : hist) for (auto& a : side) for (auto& x : a) x /= 2;
  if (n == 1 && timed) return bestMove;
  int score = 0;
  for (int& x : excl) x = -1;
  for (int d = 1; d <= maxDepth; d++) {
    rootDepth = d; u16 pb = bestMove; int ps = score;
    int w = P.aspW, a = d >= 4 ? std::max(-INF, score - w) : -INF, b = d >= 4 ? std::min(INF, score + w) : INF;
    for (;;) {
      int v = negamax(0, a, b, d, false);
      if (stop) break;
      if (v <= a) { b = (a + b) / 2; a = std::max(-INF, v - w); }
      else if (v >= b) b = std::min(INF, v + w);
      else { score = v; break; }
      w = w * 2; if (w > 1000) { a = -INF; b = INF; }
    }
    if (stop) { if (bestMove == pb) bestScore = ps; break; }
    bestScore = score; doneDepth = d;
    if (verbose) { printf("info depth %d score %d nodes %llu move %s\n", d, score, (unsigned long long)nodes, moveStr(bestMove).c_str()); fflush(stdout); }
    if (std::abs(score) >= WINB && d >= 6) break;
    if (p.ply + d >= MAXPLY) break;
    if (softNodes && nodes >= softNodes) break;
  }
  return bestMove;
}
