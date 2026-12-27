// Cascade engine core: board, NNUE evaluation and search. Side 5 / collapse 6 only.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t i8; typedef int16_t i16; typedef int32_t i32; typedef int64_t i64;

// ---------------------------------------------------------------- geometry
constexpr int NC = 61, NM = 366, COLLAPSE = 6;
extern int MAXPLY;
// A cell is one byte: (1 << height) | colour bits, bit 0 = bottom piece, 1 = black. Empty = 1.
struct Tables {
  i8 q[NC], r[NC]; i8 nb[NC][6];
  u8 walk[NM][8];       // cells receiving the 1st..5th piece
  u8 dupLen[NM];        // sowing more than this many pieces revisits a cell
  u8 dirMask[NC]; u8 moveList[NC][6]; u8 nDirs[NC];
  u8 next[256][2];      // cell after dropping a colour on it
  u8 height[256], blacks[256], flip[256];
  i8 topc[256];         // -1 empty, 0 white, 1 black
  i8 drop[2][64][2];    // [mover][cell][piece colour] change of mover's margin, incl. collapse
  i8 ctrl[2][64];       // +1 if mover controls, -1 if opponent, 0 if empty
  u8 sym[12][NC];
  u64 zob[NC][64], zobSide, zobCap[128], zobPly[256];
  char name[NC][3];
  Tables();
};
extern const Tables T;
extern const char* DIRN[6];

struct Pos {
  u8 b[64];
  u64 own[2];
  u64 key;
  i16 cap[2];
  u8 stm, ply, pieces, pad;

  int capDiff() const { return cap[0] - cap[1]; }          // white's view
  int margin2() const {                                     // twice the final margin, white's view
    return 2 * (__builtin_popcountll(own[0]) + cap[0] - __builtin_popcountll(own[1]) - cap[1]) - 1;
  }
  bool terminal() const { return ply >= MAXPLY || !own[stm]; }
  u64 hash() const { return key ^ T.zobCap[(cap[0] - cap[1]) & 127] ^ (ply >= MAXPLY - 32 ? T.zobPly[ply] : 0); }
  void initial(u32 seed);
  bool parse(const char* csn);
  std::string csn() const;
  void recompute();
};

struct Delta { int n; u8 cell[6], from[6], to[6]; };

inline void makeMove(const Pos& p, Pos& o, int m, Delta& d) {
  o = p;
  int c = m / 6, v = p.b[c], h = T.height[v], me = p.stm;
  const u8* w = T.walk[m];
  o.b[c] = 1;
  for (int i = 0; i < h; i++) { u8 t = w[i]; o.b[t] = T.next[o.b[t]][(v >> i) & 1]; }
  int n = 0;
  auto fix = [&](int t) {
    int a = p.b[t], b = o.b[t];
    if (b >= 64) {
      int ht = T.height[b], bl = T.blacks[b];
      o.cap[me] += me == 0 ? bl : ht - bl;
      o.pieces -= ht;
      o.b[t] = b = 1;
    }
    if (a == b) return;
    d.cell[n] = t; d.from[n] = a; d.to[n] = b; n++;
    o.key ^= T.zob[t][a] ^ T.zob[t][b];
    u64 bit = 1ull << t;
    o.own[0] &= ~bit; o.own[1] &= ~bit;
    if (b > 1) o.own[T.topc[b]] |= bit;
  };
  if (h <= T.dupLen[m]) {
    fix(c);
    for (int i = 0; i < h; i++) fix(w[i]);
  } else {
    u64 seen = 1ull << c;
    fix(c);
    for (int i = 0; i < h; i++) if (!(seen >> w[i] & 1)) { seen |= 1ull << w[i]; fix(w[i]); }
  }
  d.n = n;
  o.stm ^= 1; o.ply++; o.key ^= T.zobSide;
}

inline int genMoves(const Pos& p, u16* out) {
  int n = 0;
  for (u64 x = p.own[p.stm]; x; x &= x - 1) {
    int c = __builtin_ctzll(x);
    for (int i = 0; i < T.nDirs[c]; i++) out[n++] = c * 6 + T.moveList[c][i];
  }
  return n;
}

// Immediate change of the mover's margin (stacks + captures, mover minus opponent).
inline int moveGain(const Pos& p, int m) {
  int c = m / 6, v = p.b[c], h = T.height[v], me = p.stm;
  const u8* w = T.walk[m];
  int g = -1;
  if (h <= T.dupLen[m]) {
    for (int i = 0; i < h; i++) g += T.drop[me][p.b[w[i]]][(v >> i) & 1];
    return g;
  }
  Pos o; Delta d; makeMove(p, o, m, d);
  int a = (p.margin2() + 1) / 2, b = (o.margin2() + 1) / 2;
  return me == 0 ? b - a : a - b;
}

// Number of `side`'s moves whose top piece lands on each cell.
inline void landMap(const Pos& p, int side, u8* cnt) {
  memset(cnt, 0, 64);
  for (u64 x = p.own[side]; x; x &= x - 1) {
    int c = __builtin_ctzll(x), h = T.height[p.b[c]] - 1;
    for (int i = 0; i < T.nDirs[c]; i++) cnt[T.walk[c * 6 + T.moveList[c][i]][h]]++;
  }
}

// cnt[s][c]: number of (move, piece) drops by side s that put s's colour on cell c.
inline void coverMap(const Pos& p, u8 cnt[2][64]) {
  memset(cnt, 0, 128);
  for (int s = 0; s < 2; s++) for (u64 x = p.own[s]; x; x &= x - 1) {
    int c = __builtin_ctzll(x), v = p.b[c], h = T.height[v];
    for (int i = 0; i < T.nDirs[c]; i++) { const u8* w = T.walk[c * 6 + T.moveList[c][i]]; for (int k = 0; k < h; k++) cnt[s][w[k]] += ((v >> k) & 1) == s; }
  }
}
// ---------------------------------------------------------------- network
#ifndef THREAT
#define THREAT 0
#endif
constexpr int THR_CLS = 7 * 16;   // cell class (empty, own/opp x height 1, 2-3, 4-5) x own cover 0-3 x opponent cover 0-3
constexpr int F_CELL = NC * 64, F_CAP = 64, F_PLY = 40, F_THR = THREAT ? NC * THR_CLS : 0, NF = F_CELL + F_CAP + F_PLY + F_THR;
inline int thrIdx(int persp, int c, int v, int cw, int cb) {   // cw, cb: white's and black's cover of the cell
  int t = T.topc[v], k = t < 0 ? 0 : 1 + 3 * (t != persp) + T.height[v] / 2;
  int a = std::min(3, persp ? cb : cw), b = std::min(3, persp ? cw : cb);
  return F_CELL + F_CAP + F_PLY + c * THR_CLS + k * 16 + a * 4 + b;
}
#ifndef HID
#define HID 128
#endif
constexpr int L1 = 16, L2 = 32, NB = 8, PH = 32;
inline int plyBucketF(int ply) { return ply >> 2; }
inline int outBucket(int ply) { return std::min(NB - 1, ply * NB / 150); }
inline int capIdx(int d) { return std::max(-31, std::min(31, d)) + 32; }
constexpr float EVAL_SCALE = 256.f;   // score = logit * EVAL_SCALE

struct alignas(64) Net {
  i16 ft[NF][HID];
  i16 ftb[HID];
  i8 l1[NB][HID * L1];                // grouped by 4 consecutive inputs: [HID/4][L1][4]
  float l1b[NB][L1];
  float l2[NB][2 * L1][L2]; float l2b[NB][L2];
  float l3[NB][L2]; float l3b[NB];
  // policy head; logits are integers in units of 1/8128
  i8 p1[HID * PH]; float p1b[PH]; i32 pad0;
  i16 pu[NM * 5][PH]; i32 pb[NM * 5]; i32 ps[64]; i32 pd[2][2][64]; i32 pt[3][3][3][3];
};
extern Net* NET;                      // null: use the material evaluation
bool loadNetMem(const u8* data, size_t len);
bool loadNetFile(const char* path);

struct alignas(64) Acc { i16 v[2][HID]; };
void accRefresh(const Pos& p, Acc& a);
void accUpdate(const Pos& from, const Pos& to, const Delta& d, const Acc& a, Acc& b);
int netEval(const Pos& p, const Acc& a);   // side to move's view
void netPolicy(const Pos& p, const Acc& a, const u16* mv, int n, int* out);   // about 1000 * logit per move

// ---------------------------------------------------------------- search
constexpr int WIN = 20000, WINB = 15000, INF = 30000, MAXD = 100;
#define PARAMS(X) \
  X(lmrBase, 60) X(lmrDiv, 160) X(lmrHist, 6000) X(nmpDepth, 3) X(nmpR, 3) X(nmpDiv, 4) X(rfpDepth, 6) X(rfpMargin, 60) \
  X(futDepth, 6) X(futBase, 60) X(futMul, 60) X(futGain, 25) X(lmpDepth, 5) X(lmpBase, 3) X(lmpMul, 3) \
  X(qsGain, 2) X(qsMax, 6) X(gainW, 3000) X(aspW, 25) X(killW, 8000) X(cont1, 1) X(cont2, 1) \
  X(iir, 1) X(corr, 1) X(histMax, 1500) X(histMul, 140) X(hpDepth, 0) X(hpMul, 2000) X(razor, 0) \
  X(seDepth, 0) X(seMul, 12) X(seDbl, 0) X(polW, 0) X(polLmr, 0) X(polDepth, 1) X(qsTT, 0) X(qsDelta, 0) X(qsDeltaG, 40)
struct Params {
#define X(n, v) int n = v;
  PARAMS(X)
#undef X
  bool set(const char* k, int v);
};

struct TTE { u32 key; i16 score, eval; u16 move; u8 depth; u8 genBound; u16 pad[2]; };  // 16 bytes
static_assert(sizeof(TTE) == 16, "TTE");

struct Search {
  Params P;
  std::vector<TTE> ttv; TTE* tt; u64 ttMask; u8 gen = 0;
  Pos pos[MAXD + 8]; Acc acc[MAXD + 8]; Delta del[MAXD + 8]; bool accOk[MAXD + 8];
  int evals[MAXD + 8]; u16 killers[MAXD + 8][2]; int moveAt[MAXD + 8]; int excl[MAXD + 8];
  i16 hist[2][NM][5];
  i16 cont[2][NM][NM];
  i16 corrH[2][16384];
  int lmr[64][256];
  u64 nodes, nodeLimit, softNodes; bool timed, stop; std::chrono::steady_clock::time_point deadline;
  u16 bestMove; int bestScore, doneDepth, rootDepth; bool verbose = false;

  explicit Search(int ttMb = 32);
  void clear();
  void initLmr();
  int think(const Pos& p, int maxDepth);     // returns best move; limits set beforehand
  int negamax(int ply, int alpha, int beta, int depth, bool cut);
  int qs(int ply, int alpha, int beta, int left);
  int eval(int ply);
  void ensureAcc(int ply);
  void checkTime();
  void play(int ply, int m);
  int termScore(const Pos& p) const { int m = p.margin2(); if (p.stm) m = -m; return m > 0 ? WIN + std::min(m, 120) : -WIN + std::max(m, -120); }
  bool decided(const Pos& p) const { return std::abs(p.cap[0] - p.cap[1]) > p.pieces; }
};

inline u64 rng64(u64& s) { s += 0x9E3779B97F4A7C15ull; u64 z = s; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
std::string moveStr(int m);
int parseMoveStr(const char* s);
