#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <string>
#include <algorithm>
#include <atomic>
#include <thread>
#include <chrono>
#include <mutex>
#include <sstream>
#include "pat_weights_data.hpp"

namespace ryanmorph {

static constexpr int EVAL_WIN = 10000;
static constexpr int TERM_BASE = 100000;
static constexpr int TERM_DISC_SCALE = 1000;
static constexpr int MAX_PLY = 64;

static constexpr uint64_t NOT_A = 0xfefefefefefefefeULL;
static constexpr uint64_t NOT_H = 0x7f7f7f7f7f7f7f7fULL;

static uint64_t PLAYABLE_MASK[3] = {0, 0, 0};
static int PLAYABLE_COUNT[3] = {60, 48, 60};
static int32_t STATIC_W[3][64];

static inline bool isPlayableRC(int varId, int r, int c) {
  if (varId == 0) { // octagon
    bool tl = (r == 0 && c <= 1) || (r == 1 && c == 0);
    bool tr = (r == 0 && c >= 6) || (r == 1 && c == 7);
    bool bl = (r == 7 && c <= 1) || (r == 6 && c == 0);
    bool br = (r == 7 && c >= 6) || (r == 6 && c == 7);
    return !(tl || tr || bl || br);
  } else if (varId == 1) { // cross
    return !((r <= 1 || r >= 6) && (c <= 1 || c >= 6));
  } else { // hollow
    return !((r == 1 || r == 6) && (c == 1 || c == 6));
  }
}

// 64-bit Kogge-Stone / Dumb7Fill legal moves
static inline uint64_t bbLegal(uint64_t me, uint64_t opp, uint64_t playable) {
  uint64_t empty = ~(me | opp) & playable;
  uint64_t oA = opp & NOT_A;
  uint64_t oH = opp & NOT_H;
  uint64_t leg = 0;

  // +1 (East)
  uint64_t t = (me << 1) & oA;
  t |= (t << 1) & oA; t |= (t << 1) & oA; t |= (t << 1) & oA; t |= (t << 1) & oA; t |= (t << 1) & oA;
  leg |= (t << 1) & NOT_A;

  // -1 (West)
  t = (me >> 1) & oH;
  t |= (t >> 1) & oH; t |= (t >> 1) & oH; t |= (t >> 1) & oH; t |= (t >> 1) & oH; t |= (t >> 1) & oH;
  leg |= (t >> 1) & NOT_H;

  // +8 (South)
  t = (me << 8) & opp;
  t |= (t << 8) & opp; t |= (t << 8) & opp; t |= (t << 8) & opp; t |= (t << 8) & opp; t |= (t << 8) & opp;
  leg |= (t << 8);

  // -8 (North)
  t = (me >> 8) & opp;
  t |= (t >> 8) & opp; t |= (t >> 8) & opp; t |= (t >> 8) & opp; t |= (t >> 8) & opp; t |= (t >> 8) & opp;
  leg |= (t >> 8);

  // +9 (SE)
  t = (me << 9) & oA;
  t |= (t << 9) & oA; t |= (t << 9) & oA; t |= (t << 9) & oA; t |= (t << 9) & oA; t |= (t << 9) & oA;
  leg |= (t << 9) & NOT_A;

  // -9 (NW)
  t = (me >> 9) & oH;
  t |= (t >> 9) & oH; t |= (t >> 9) & oH; t |= (t >> 9) & oH; t |= (t >> 9) & oH; t |= (t >> 9) & oH;
  leg |= (t >> 9) & NOT_H;

  // +7 (SW)
  t = (me << 7) & oH;
  t |= (t << 7) & oH; t |= (t << 7) & oH; t |= (t << 7) & oH; t |= (t << 7) & oH; t |= (t << 7) & oH;
  leg |= (t << 7) & NOT_H;

  // -7 (NE)
  t = (me >> 7) & oA;
  t |= (t >> 7) & oA; t |= (t >> 7) & oA; t |= (t >> 7) & oA; t |= (t >> 7) & oA; t |= (t >> 7) & oA;
  leg |= (t >> 7) & NOT_A;

  return leg & empty;
}

static inline uint64_t bbFlip(uint64_t mv, uint64_t me, uint64_t opp) {
  uint64_t oA = opp & NOT_A;
  uint64_t oH = opp & NOT_H;
  uint64_t f = 0;

  uint64_t t = (mv << 1) & oA;
  t |= (t << 1) & oA; t |= (t << 1) & oA; t |= (t << 1) & oA; t |= (t << 1) & oA; t |= (t << 1) & oA;
  if (((t << 1) & NOT_A) & me) f |= t;

  t = (mv >> 1) & oH;
  t |= (t >> 1) & oH; t |= (t >> 1) & oH; t |= (t >> 1) & oH; t |= (t >> 1) & oH; t |= (t >> 1) & oH;
  if (((t >> 1) & NOT_H) & me) f |= t;

  t = (mv << 8) & opp;
  t |= (t << 8) & opp; t |= (t << 8) & opp; t |= (t << 8) & opp; t |= (t << 8) & opp; t |= (t << 8) & opp;
  if ((t << 8) & me) f |= t;

  t = (mv >> 8) & opp;
  t |= (t >> 8) & opp; t |= (t >> 8) & opp; t |= (t >> 8) & opp; t |= (t >> 8) & opp; t |= (t >> 8) & opp;
  if ((t >> 8) & me) f |= t;

  t = (mv << 9) & oA;
  t |= (t << 9) & oA; t |= (t << 9) & oA; t |= (t << 9) & oA; t |= (t << 9) & oA; t |= (t << 9) & oA;
  if (((t << 9) & NOT_A) & me) f |= t;

  t = (mv >> 9) & oH;
  t |= (t >> 9) & oH; t |= (t >> 9) & oH; t |= (t >> 9) & oH; t |= (t >> 9) & oH; t |= (t >> 9) & oH;
  if (((t >> 9) & NOT_H) & me) f |= t;

  t = (mv << 7) & oH;
  t |= (t << 7) & oH; t |= (t << 7) & oH; t |= (t << 7) & oH; t |= (t << 7) & oH; t |= (t << 7) & oH;
  if (((t << 7) & NOT_H) & me) f |= t;

  t = (mv >> 7) & oA;
  t |= (t >> 7) & oA; t |= (t >> 7) & oA; t |= (t >> 7) & oA; t |= (t >> 7) & oA; t |= (t >> 7) & oA;
  if (((t >> 7) & NOT_A) & me) f |= t;

  return f;
}

// ===== PATTERN RUNTIME =====
struct PatRuntime {
  int instCount = 0;
  uint8_t instL[34];
  uint8_t instSq[34][10];
  int32_t instOff[34];
  std::vector<int32_t> canonMaps[9];
  int instFam[34];
  std::vector<int16_t> phases[3];
};

static PatRuntime PAT_RT[3];
static std::once_flag g_initOnce;

static inline void symTransform(int s, int r, int c, int& dr, int& dc) {
  switch (s) {
    case 0: dr = r; dc = c; break;
    case 1: dr = r; dc = 7 - c; break;
    case 2: dr = 7 - r; dc = c; break;
    case 3: dr = 7 - r; dc = 7 - c; break;
    case 4: dr = c; dc = r; break;
    case 5: dr = c; dc = 7 - r; break;
    case 6: dr = 7 - c; dc = r; break;
    default: dr = 7 - c; dc = 7 - r; break;
  }
}

static void decodeSparseBlob(const uint8_t* blob, int blobLen, std::vector<int16_t>& out, int totalLen) {
  out.assign(totalLen, 0);
  int p = 0, outIdx = 0;
  auto readVarint = [&]() -> uint32_t {
    uint32_t res = 0;
    int sh = 0;
    while (p < blobLen) {
      uint8_t b = blob[p++];
      res |= uint32_t(b & 0x7f) << sh;
      if ((b & 0x80) == 0) break;
      sh += 7;
    }
    return res;
  };
  while (p < blobLen && outIdx < totalLen) {
    uint32_t v = readVarint();
    if (v == 0) {
      uint32_t run = readVarint();
      outIdx += int(run);
    } else {
      int32_t q = (v & 1) ? -int32_t((v + 1) >> 1) : int32_t(v >> 1);
      out[outIdx++] = int16_t(q * 2);
    }
  }
}

static void initEngineOnce() {
  std::call_once(g_initOnce, []() {
    for (int vi = 0; vi < 3; vi++) {
      uint64_t pm = 0;
      int cnt = 0;
      for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 8; c++) {
          int sq = r * 8 + c;
          if (isPlayableRC(vi, r, c)) {
            pm |= (1ULL << sq);
            cnt++;
            // Heuristic static move-ordering weights
            int w = 0;
            bool isCorner = (r == 0 || r == 7) && (c == 0 || c == 7);
            bool isEdge = (r == 0 || r == 7 || c == 0 || c == 7);
            if (vi == 0) {
              bool anchor = ((r == 0 || r == 7) && (c == 2 || c == 5)) || ((c == 0 || c == 7) && (r == 2 || r == 5));
              bool bevel = (r == 1 || r == 6) && (c == 1 || c == 6);
              bool trap = ((r == 1 || r == 6) && (c == 2 || c == 5)) || ((c == 1 || c == 6) && (r == 2 || r == 5));
              w = anchor ? 280 : bevel ? 120 : trap ? -150 : isEdge ? 60 : 0;
            } else if (vi == 1) {
              bool anchor = ((r == 0 || r == 7) && (c == 2 || c == 5)) || ((c == 0 || c == 7) && (r == 2 || r == 5));
              bool inner = (r == 2 || r == 5) && (c == 2 || c == 5);
              bool trap = ((r == 1 || r == 6) && (c >= 2 && c <= 5)) || ((c == 1 || c == 6) && (r >= 2 && r <= 5));
              w = anchor ? 280 : inner ? 136 : trap ? -145 : isEdge ? 58 : 0;
            } else {
              bool inner = (r == 2 || r == 5) && (c == 2 || c == 5);
              bool trap = ((r == 0 || r == 7) && (c == 1 || c == 6)) || ((c == 0 || c == 7) && (r == 1 || r == 6)) ||
                          ((r == 1 || r == 6) && (c == 2 || c == 5)) || ((c == 1 || c == 6) && (r == 2 || r == 5));
              w = isCorner ? 286 : inner ? 152 : trap ? -152 : isEdge ? 62 : 0;
            }
            STATIC_W[vi][sq] = w;
          } else {
            STATIC_W[vi][sq] = -9999;
          }
        }
      }
      PLAYABLE_MASK[vi] = pm;
      PLAYABLE_COUNT[vi] = cnt;

      const PatSpec* specs = (vi == 0) ? PAT_SPECS_0 : (vi == 1) ? PAT_SPECS_1 : PAT_SPECS_2;
      const uint8_t* const* blobs = (vi == 0) ? PAT_BLOBS_0 : (vi == 1) ? PAT_BLOBS_1 : PAT_BLOBS_2;
      const int* blobLens = (vi == 0) ? PAT_BLOB_LENS_0 : (vi == 1) ? PAT_BLOB_LENS_1 : PAT_BLOB_LENS_2;

      PatRuntime& rt = PAT_RT[vi];
      int totalCanon = 0;
      rt.instCount = 0;
      for (int fam = 0; fam < 9; fam++) {
        int L = specs[fam].len;
        int total = 1;
        int pow3[10];
        for (int i = 0; i < L; i++) total *= 3;
        for (int i = 0; i < L; i++) {
          int p = 1;
          for (int j = i + 1; j < L; j++) p *= 3;
          pow3[i] = p;
        }
        rt.canonMaps[fam].assign(total, -1);
        int trits[10];
        int numCanon = 0;
        for (int idx = 0; idx < total; idx++) {
          if (rt.canonMaps[fam][idx] != -1) continue;
          int tmp = idx;
          for (int i = L - 1; i >= 0; i--) { trits[i] = tmp % 3; tmp /= 3; }
          int mIdx = 0;
          for (int i = 0; i < L; i++) mIdx += trits[specs[fam].mirror[i]] * pow3[i];
          int id = numCanon++;
          rt.canonMaps[fam][idx] = id;
          rt.canonMaps[fam][mIdx] = id;
        }

        uint64_t seenMasks[8];
        int seenCount = 0;
        for (int s = 0; s < 8; s++) {
          uint64_t mask = 0;
          uint8_t mapped[10];
          for (int k = 0; k < L; k++) {
            int sq0 = specs[fam].cells[k];
            int dr, dc;
            symTransform(s, sq0 / 8, sq0 % 8, dr, dc);
            uint8_t dsq = uint8_t(dr * 8 + dc);
            mapped[k] = dsq;
            mask |= (1ULL << dsq);
          }
          bool dup = false;
          for (int j = 0; j < seenCount; j++) if (seenMasks[j] == mask) { dup = true; break; }
          if (!dup) {
            seenMasks[seenCount++] = mask;
            int idxI = rt.instCount++;
            rt.instL[idxI] = uint8_t(L);
            rt.instOff[idxI] = totalCanon;
            rt.instFam[idxI] = fam;
            for (int k = 0; k < L; k++) rt.instSq[idxI][k] = mapped[k];
          }
        }
        totalCanon += numCanon;
      }

      for (int ph = 0; ph < 3; ph++) {
        decodeSparseBlob(blobs[ph], blobLens[ph], rt.phases[ph], totalCanon);
      }
    }
  });
}

static inline int evalPatternBB(uint64_t me, uint64_t opp, int varId, int empties) {
  if (empties == 0) {
    int d = __builtin_popcountll(me) - __builtin_popcountll(opp);
    return d > 0 ? TERM_BASE + d * TERM_DISC_SCALE : d < 0 ? -TERM_BASE + d * TERM_DISC_SCALE : 0;
  }
  const PatRuntime& rt = PAT_RT[varId];
  int ph = empties >= 40 ? 0 : (empties >= 20 ? 1 : 2);
  const int16_t* w = rt.phases[ph].data();
  int32_t sum = 0;
  for (int i = 0; i < rt.instCount; i++) {
    int L = rt.instL[i];
    int idx = 0;
    for (int k = 0; k < L; k++) {
      uint8_t sq = rt.instSq[i][k];
      int v = ((me >> sq) & 1ULL) ? 1 : (((opp >> sq) & 1ULL) ? 2 : 0);
      idx = idx * 3 + v;
    }
    sum += w[rt.instOff[i] + rt.canonMaps[rt.instFam[i]][idx]];
  }
  int32_t scaled = (sum * 3) >> 1;
  return scaled > EVAL_WIN ? EVAL_WIN : scaled < -EVAL_WIN ? -EVAL_WIN : scaled;
}

// ===== LOCKLESS TRANSPOSITION TABLE (1M entries * 16 bytes = 16MB each -> 32MB total) =====
static constexpr uint32_t TT_SIZE = 1u << 20;
static constexpr uint32_t TT_MASK = TT_SIZE - 1;

struct LocklessTTEntry {
  std::atomic<uint64_t> keyXorData;
  std::atomic<uint64_t> data;
};

static inline uint64_t packTTData(int32_t score, int8_t depth, uint8_t flag, uint8_t move) {
  return (uint64_t(uint32_t(score))) | (uint64_t(uint8_t(depth)) << 32) | (uint64_t(flag) << 40) | (uint64_t(move) << 48);
}

static inline void unpackTTData(uint64_t d, int32_t& score, int8_t& depth, uint8_t& flag, uint8_t& move) {
  score = int32_t(uint32_t(d & 0xffffffffULL));
  depth = int8_t((d >> 32) & 0xff);
  flag = uint8_t((d >> 40) & 0xff);
  move = uint8_t((d >> 48) & 0xff);
}

static LocklessTTEntry* g_mainTT = nullptr;
static LocklessTTEntry* g_exactTT = nullptr;
static std::once_flag g_ttAllocOnce;

static void ensureTTAllocated() {
  std::call_once(g_ttAllocOnce, []() {
    g_mainTT = new LocklessTTEntry[TT_SIZE];
    g_exactTT = new LocklessTTEntry[TT_SIZE];
    for (uint32_t i = 0; i < TT_SIZE; i++) {
      g_mainTT[i].keyXorData.store(0, std::memory_order_relaxed);
      g_mainTT[i].data.store(0, std::memory_order_relaxed);
      g_exactTT[i].keyXorData.store(0, std::memory_order_relaxed);
      g_exactTT[i].data.store(0, std::memory_order_relaxed);
    }
  });
}

static inline void clearLocklessTT() {
  ensureTTAllocated();
  for (uint32_t i = 0; i < TT_SIZE; i++) {
    g_mainTT[i].data.store(0, std::memory_order_relaxed);
    g_exactTT[i].data.store(0, std::memory_order_relaxed);
  }
}

static inline uint64_t splitmix64(uint64_t x) {
  x += 0x9e3779b97f4a7c15ULL;
  x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
  x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
  return x ^ (x >> 31);
}

static inline uint64_t hashPosition(uint64_t me, uint64_t opp, int varId) {
  return splitmix64(me ^ splitmix64(opp + uint64_t(varId) * 0x517cc1b727220a95ULL));
}

static inline bool ttProbe(LocklessTTEntry* tt, uint64_t key, int32_t& score, int8_t& depth, uint8_t& flag, uint8_t& move) {
  uint32_t ix = uint32_t(key) & TT_MASK;
  for (int slot = 0; slot < 2; slot++) {
    uint32_t idx = (ix & ~1u) | slot;
    uint64_t d = tt[idx].data.load(std::memory_order_relaxed);
    if (d == 0) continue;
    uint64_t kxd = tt[idx].keyXorData.load(std::memory_order_relaxed);
    if ((kxd ^ d) == key) {
      unpackTTData(d, score, depth, flag, move);
      if (flag != 0) return true;
    }
  }
  return false;
}

static inline void ttStore(LocklessTTEntry* tt, uint64_t key, int32_t score, int8_t depth, uint8_t flag, uint8_t move) {
  uint32_t ix0 = uint32_t(key) & (TT_MASK & ~1u);
  uint32_t ix1 = ix0 | 1u;
  uint64_t d0 = tt[ix0].data.load(std::memory_order_relaxed);
  uint64_t k0 = tt[ix0].keyXorData.load(std::memory_order_relaxed) ^ d0;
  int8_t dp0 = int8_t((d0 >> 32) & 0xff);
  uint8_t fl0 = uint8_t((d0 >> 40) & 0xff);

  uint32_t target = ix0;
  if (fl0 != 0 && k0 != key && depth < dp0) {
    target = ix1;
  } else if (fl0 != 0 && k0 == key && dp0 > depth + 1 && flag != 1) {
    return;
  }
  uint64_t newD = packTTData(score, depth, flag, move);
  tt[target].data.store(newD, std::memory_order_relaxed);
  tt[target].keyXorData.store(key ^ newD, std::memory_order_relaxed);
}

// ===== SEARCH WORKER CONTEXT =====
struct ModeConfig {
  int code; // 3, 4, 5, 6
  int maxDepth;
  int exactThresh;
  int budgetMs;
  bool useIID;
  bool useSingular;
};

static inline ModeConfig getModeConfig(int modeInt) {
  switch (modeInt) {
    case 3: return {3, 60, 22, 3200, true, false};
    case 5: return {5, 63, 26, 16000, true, true};
    case 6: return {6, 64, 29, 30000, true, true};
    default: return {4, 62, 24, 7500, true, false};
  }
}

static std::atomic<bool> g_cancel{false};

struct SearchContext {
  int varId = 0;
  uint64_t playable = 0;
  int playableCount = 60;
  ModeConfig cfg;
  std::chrono::steady_clock::time_point t0;
  double budgetMs = 7500.0;
  std::atomic<bool>* localStop = nullptr;
  uint64_t nodes = 0;
  bool abort = false;

  uint8_t killer[MAX_PLY][2];
  int32_t history[64];
  uint8_t counterMove[65];

  SearchContext() {
    std::memset(killer, 64, sizeof(killer));
    std::memset(history, 0, sizeof(history));
    std::memset(counterMove, 64, sizeof(counterMove));
  }

  inline bool shouldAbort() {
    if ((++nodes & 255ULL) == 0) {
      if (g_cancel.load(std::memory_order_relaxed) || (localStop && localStop->load(std::memory_order_relaxed))) {
        abort = true;
        return true;
      }
      auto now = std::chrono::steady_clock::now();
      double elapsed = std::chrono::duration<double, std::milli>(now - t0).count();
      if (elapsed > budgetMs) {
        abort = true;
        return true;
      }
    }
    return abort;
  }

  int solveExact(uint64_t me, uint64_t opp, int emp, int alpha, int beta, bool passed, int ply) {
    if (shouldAbort()) return 0;
    if (emp == 0) return __builtin_popcountll(me) - __builtin_popcountll(opp);
    if (alpha >= playableCount) return alpha;
    if (beta <= -playableCount) return beta;

    uint64_t key = 0;
    uint8_t ttm = 64;
    if (emp >= 4) {
      key = hashPosition(me, opp, varId);
      int32_t sc; int8_t dp; uint8_t fl;
      if (ttProbe(g_exactTT, key, sc, dp, fl, ttm)) {
        if (dp >= emp) {
          if (fl == 1) return sc;
          if (fl == 2) { if (sc > alpha) alpha = sc; }
          else if (sc < beta) beta = sc;
          if (alpha >= beta) return sc;
        }
      }
    }

    uint64_t leg = bbLegal(me, opp, playable);
    if (leg == 0) {
      if (passed) return __builtin_popcountll(me) - __builtin_popcountll(opp);
      int sub = -solveExact(opp, me, emp, -beta, -alpha, true, ply + 1);
      return abort ? 0 : sub;
    }

    uint8_t moves[36];
    int32_t scores[36];
    int n = 0;
    uint64_t tmp = leg;
    while (tmp) {
      uint8_t sq = uint8_t(__builtin_ctzll(tmp));
      tmp &= tmp - 1;
      moves[n++] = sq;
    }

    if (n > 1 && emp >= 5) {
      for (int i = 0; i < n; i++) {
        uint8_t sq = moves[i];
        if (sq == ttm) {
          scores[i] = 1000000000;
        } else {
          uint64_t mv = 1ULL << sq;
          uint64_t fl = bbFlip(mv, me, opp);
          uint64_t nMe = me | mv | fl;
          uint64_t nOpp = opp & ~fl;
          int oppMob = __builtin_popcountll(bbLegal(nOpp, nMe, playable));
          int32_t sc = STATIC_W[varId][sq] - oppMob * 480;
          if (oppMob == 0) sc += 3200;
          scores[i] = sc;
        }
      }
      for (int i = 1; i < n; i++) {
        uint8_t sq = moves[i];
        int32_t sc = scores[i];
        int j = i - 1;
        while (j >= 0 && scores[j] < sc) {
          moves[j + 1] = moves[j];
          scores[j + 1] = scores[j];
          j--;
        }
        moves[j + 1] = sq;
        scores[j + 1] = sc;
      }
    }

    int a0 = alpha;
    int best = -1000;
    uint8_t bm = moves[0];
    for (int i = 0; i < n; i++) {
      uint8_t sq = moves[i];
      uint64_t mv = 1ULL << sq;
      uint64_t fl = bbFlip(mv, me, opp);
      uint64_t nMe = me | mv | fl;
      uint64_t nOpp = opp & ~fl;

      int v;
      if (i == 0) {
        v = -solveExact(nOpp, nMe, emp - 1, -beta, -alpha, false, ply + 1);
      } else {
        v = -solveExact(nOpp, nMe, emp - 1, -alpha - 1, -alpha, false, ply + 1);
        if (!abort && v > alpha && v < beta) {
          v = -solveExact(nOpp, nMe, emp - 1, -beta, -v, false, ply + 1);
        }
      }
      if (abort) return 0;
      if (v > best) { best = v; bm = sq; }
      if (v > alpha) alpha = v;
      if (alpha >= beta) break;
    }

    if (emp >= 4 && !abort) {
      uint8_t flag = (best <= a0) ? 3 : (best >= beta ? 2 : 1);
      ttStore(g_exactTT, key, best, int8_t(emp), flag, bm);
    }
    return best;
  }

  int searchMid(uint64_t me, uint64_t opp, int emp, int depth, int alpha, int beta, bool passed, int ply, uint8_t prevSq) {
    if (shouldAbort()) return 0;
    int safePly = std::min(ply, MAX_PLY - 1);
    int effDepth = std::min(depth, MAX_PLY - safePly);
    if (effDepth <= 0) return evalPatternBB(me, opp, varId, emp);

    uint64_t key = hashPosition(me, opp, varId);
    uint8_t ttm = 64;
    int32_t ttScore = 0;
    int8_t ttDepth = -1;
    uint8_t ttFlag = 0;
    if (ttProbe(g_mainTT, key, ttScore, ttDepth, ttFlag, ttm)) {
      if (ttDepth >= effDepth) {
        if (ttFlag == 1) return ttScore;
        if (ttFlag == 2) { if (ttScore > alpha) alpha = ttScore; }
        else if (ttScore < beta) beta = ttScore;
        if (alpha >= beta) return ttScore;
      }
    }

    uint64_t leg = bbLegal(me, opp, playable);
    if (leg == 0) {
      if (passed || bbLegal(opp, me, playable) == 0) {
        int d = __builtin_popcountll(me) - __builtin_popcountll(opp);
        return d > 0 ? TERM_BASE + d * TERM_DISC_SCALE : d < 0 ? -TERM_BASE + d * TERM_DISC_SCALE : 0;
      }
      int sub = -searchMid(opp, me, emp, effDepth, -beta, -alpha, true, safePly + 1, 64);
      return abort ? 0 : sub;
    }

    bool isPv = (beta - alpha) > 1;

    // Conservative Multi-ProbCut calibrated by variant sigma
    if (!passed && !isPv && effDepth >= 5 && emp > 22 && std::abs(alpha) < TERM_BASE && std::abs(beta) < TERM_BASE) {
      int sig = (varId == 0) ? 270 : (varId == 1 ? 315 : 322);
      double tMult = (cfg.code >= 6) ? 2.1 : (cfg.code == 5 ? 1.95 : 1.85);
      int baseM = int(std::round(sig * tMult));
      int pcDepth = effDepth >= 7 ? effDepth - 4 : (effDepth >= 6 ? effDepth - 3 : effDepth - 2);
      int pcBound = std::min(EVAL_WIN, beta + baseM);
      int pcVal = searchMid(me, opp, emp, pcDepth, pcBound - 1, pcBound, false, safePly + 1, prevSq);
      if (abort) return 0;
      if (pcVal >= pcBound) return beta;
    }

    uint8_t moves[36];
    int32_t scores[36];
    int n = 0;
    uint64_t tmp = leg;
    while (tmp) {
      uint8_t sq = uint8_t(__builtin_ctzll(tmp));
      tmp &= tmp - 1;
      moves[n++] = sq;
    }

    // IID at PV nodes without TT move
    if (cfg.useIID && isPv && ttm >= 64 && effDepth >= 5 && safePly < 24 && n > 1) {
      searchMid(me, opp, emp, effDepth - 3, alpha, beta, passed, safePly, prevSq);
      if (abort) return 0;
      ttProbe(g_mainTT, key, ttScore, ttDepth, ttFlag, ttm);
    }

    bool canFutility = !passed && !isPv && effDepth <= 3 && emp > 24 && std::abs(alpha) < TERM_BASE && std::abs(beta) < TERM_BASE;
    static const int FUT_MARGIN[4] = {0, 180, 340, 520};
    int staticEval = canFutility ? evalPatternBB(me, opp, varId, emp) : 0;
    int futMargin = canFutility ? FUT_MARGIN[effDepth] : 0;
    uint8_t ck = counterMove[prevSq <= 64 ? prevSq : 64];

    for (int i = 0; i < n; i++) {
      uint8_t sq = moves[i];
      if (sq == ttm) {
        scores[i] = 1000000000;
      } else {
        int32_t sc = STATIC_W[varId][sq] + std::min(540, history[sq] >> 2);
        if (sq == ck) sc += 340;
        if (sq == killer[safePly][0]) sc += 300;
        else if (sq == killer[safePly][1]) sc += 195;
        scores[i] = sc;
      }
    }
    for (int i = 1; i < n; i++) {
      uint8_t sq = moves[i];
      int32_t sc = scores[i];
      int j = i - 1;
      while (j >= 0 && scores[j] < sc) {
        moves[j + 1] = moves[j];
        scores[j + 1] = scores[j];
        j--;
      }
      moves[j + 1] = sq;
      scores[j + 1] = sc;
    }

    // Singular extension for D5/D6
    int singularExt = 0;
    if (cfg.useSingular && isPv && effDepth >= 7 && safePly <= 8 && n > 1 && ttm < 64 && ttFlag != 3 && ttDepth >= effDepth - 2 && std::abs(ttScore) < TERM_BASE) {
      int sBeta = ttScore - 220;
      int sDepth = (effDepth - 1) >> 1;
      bool otherAbove = false;
      int maxAlts = std::min(n, 5);
      for (int j = 0; j < maxAlts; j++) {
        uint8_t alt = moves[j];
        if (alt == ttm) continue;
        uint64_t mv = 1ULL << alt;
        uint64_t fl = bbFlip(mv, me, opp);
        int sv = -searchMid(opp & ~fl, me | mv | fl, emp - 1, sDepth, -sBeta, -sBeta + 1, false, safePly + 1, alt);
        if (abort) return 0;
        if (sv >= sBeta) { otherAbove = true; break; }
      }
      if (!otherAbove) singularExt = 1;
    }

    int a0 = alpha;
    int best = -1000000000;
    uint8_t bm = moves[0];
    int searched = 0;
    bool nearEndgame = (emp <= 25);

    for (int i = 0; i < n; i++) {
      uint8_t sq = moves[i];
      bool isTactical = (STATIC_W[varId][sq] >= 80) || sq == ttm || sq == killer[safePly][0] || sq == killer[safePly][1] || sq == ck;
      if (searched > 0 && canFutility && !isTactical && staticEval + futMargin + std::max(0, STATIC_W[varId][sq] >> 1) <= alpha) {
        continue;
      }

      uint64_t mv = 1ULL << sq;
      uint64_t fl = bbFlip(mv, me, opp);
      uint64_t nMe = me | mv | fl;
      uint64_t nOpp = opp & ~fl;
      int ext = (searched == 0 && sq == ttm) ? singularExt : 0;
      int nextD = std::min(MAX_PLY - safePly - 1, effDepth - 1 + ext);

      int v;
      if (searched == 0) {
        v = -searchMid(nOpp, nMe, emp - 1, nextD, -beta, -alpha, false, safePly + 1, sq);
      } else {
        int rd = 0;
        if (!nearEndgame && searched >= 5 && effDepth >= 4 && !isTactical && !isPv) {
          rd = (searched >= 8 && effDepth >= 5 && history[sq] < 120) ? 2 : 1;
        }
        v = -searchMid(nOpp, nMe, emp - 1, effDepth - 1 - rd, -alpha - 1, -alpha, false, safePly + 1, sq);
        if (!abort && rd && v > alpha) {
          v = -searchMid(nOpp, nMe, emp - 1, effDepth - 1, -alpha - 1, -alpha, false, safePly + 1, sq);
        }
        if (!abort && v > alpha && v < beta) {
          v = -searchMid(nOpp, nMe, emp - 1, effDepth - 1, -beta, -v, false, safePly + 1, sq);
        }
      }
      if (abort) return 0;
      searched++;
      if (v > best) { best = v; bm = sq; }
      if (v > alpha) alpha = v;
      if (alpha >= beta) {
        if (sq != killer[safePly][0]) {
          killer[safePly][1] = killer[safePly][0];
          killer[safePly][0] = sq;
        }
        history[sq] += effDepth * effDepth;
        if (prevSq <= 64) counterMove[prevSq] = sq;
        break;
      }
    }

    if (searched == 0) {
      if (passed || bbLegal(opp, me, playable) == 0) {
        int d = __builtin_popcountll(me) - __builtin_popcountll(opp);
        return d > 0 ? TERM_BASE + d * TERM_DISC_SCALE : d < 0 ? -TERM_BASE + d * TERM_DISC_SCALE : 0;
      }
      return -searchMid(opp, me, emp, effDepth, -beta, -alpha, true, safePly + 1, 64);
    }

    uint8_t flag = (best <= a0) ? 3 : (best >= beta ? 2 : 1);
    ttStore(g_mainTT, key, best, int8_t(effDepth), flag, bm);
    return best;
  }
};

struct RankedMoveResult {
  int sq;
  int raw;
  bool isBest;
  std::vector<int> pv;
};

struct SearchResult {
  bool exact = false;
  int depth = 0;
  int threads = 1;
  uint64_t nodes = 0;
  int ms = 1;
  uint64_t nps = 0;
  std::vector<RankedMoveResult> ranked;
};

static std::vector<int> extractPV(uint64_t me, uint64_t opp, int varId, uint8_t firstSq, bool exact) {
  std::vector<int> pv;
  pv.push_back(firstSq);
  uint64_t mv = 1ULL << firstSq;
  uint64_t fl = bbFlip(mv, me, opp);
  uint64_t curMe = opp & ~fl;
  uint64_t curOpp = me | mv | fl;
  uint64_t playable = PLAYABLE_MASK[varId];
  int passes = 0;

  for (int step = 0; step < 32; step++) {
    uint64_t leg = bbLegal(curMe, curOpp, playable);
    if (leg == 0) {
      passes++;
      if (passes >= 2) break;
      std::swap(curMe, curOpp);
      continue;
    }
    passes = 0;
    uint64_t key = hashPosition(curMe, curOpp, varId);
    int32_t sc; int8_t dp; uint8_t flg; uint8_t ttm = 64;
    bool hit = exact ? ttProbe(g_exactTT, key, sc, dp, flg, ttm) : ttProbe(g_mainTT, key, sc, dp, flg, ttm);
    if (!hit || ttm >= 64 || ((leg >> ttm) & 1ULL) == 0) break;
    pv.push_back(ttm);
    uint64_t m2 = 1ULL << ttm;
    uint64_t f2 = bbFlip(m2, curMe, curOpp);
    uint64_t nxtMe = curOpp & ~f2;
    uint64_t nxtOpp = curMe | m2 | f2;
    curMe = nxtMe;
    curOpp = nxtOpp;
  }
  return pv;
}

static SearchResult analyzeNative(
    uint64_t blackBB,
    uint64_t whiteBB,
    int turnInt,
    int varId,
    int modeInt,
    int budgetOverrideMs = 0,
    int maxDepthOverride = 0,
    int threadsOverride = 0
) {
  initEngineOnce();
  ensureTTAllocated();
  g_cancel.store(false, std::memory_order_relaxed);

  varId = (varId == 1 || varId == 2) ? varId : 0;
  uint64_t playable = PLAYABLE_MASK[varId];
  uint64_t me = (turnInt >= 0 ? blackBB : whiteBB) & playable;
  uint64_t opp = (turnInt >= 0 ? whiteBB : blackBB) & playable;
  int empties = PLAYABLE_COUNT[varId] - __builtin_popcountll(me | opp);

  ModeConfig cfg = getModeConfig(modeInt);
  if (budgetOverrideMs > 0) cfg.budgetMs = budgetOverrideMs;
  if (maxDepthOverride > 0) cfg.maxDepth = maxDepthOverride;

  uint64_t leg = bbLegal(me, opp, playable);
  SearchResult out;
  if (leg == 0) return out;

  std::vector<uint8_t> rootMoves;
  {
    uint64_t t = leg;
    while (t) {
      uint8_t sq = uint8_t(__builtin_ctzll(t));
      t &= t - 1;
      rootMoves.push_back(sq);
    }
    std::sort(rootMoves.begin(), rootMoves.end(), [&](uint8_t a, uint8_t b) {
      return STATIC_W[varId][a] > STATIC_W[varId][b];
    });
  }

  int budgetCap = cfg.budgetMs < 180 ? 12 : (cfg.budgetMs < 450 ? 14 : (cfg.budgetMs < 1200 ? 17 : cfg.exactThresh));
  int effExactThresh = std::min(cfg.exactThresh, budgetCap);
  bool exact = (empties <= effExactThresh);

  auto t0 = std::chrono::steady_clock::now();
  double effBudget = (rootMoves.size() <= 1) ? std::min(double(cfg.budgetMs), 320.0) : (cfg.budgetMs * (exact ? 0.90 : 0.86));

  int hw = int(std::thread::hardware_concurrency());
  int numThreads = threadsOverride > 0 ? threadsOverride : std::min(4, std::max(1, hw));
  if (rootMoves.size() <= 1 || empties <= 6) numThreads = 1;

  std::atomic<bool> stopHelpers{false};
  std::atomic<uint64_t> helperNodes{0};
  std::vector<std::thread> helpers;

  // Launch Lazy SMP helper threads
  for (int tid = 1; tid < numThreads; tid++) {
    helpers.emplace_back([&, tid]() {
      SearchContext hctx;
      hctx.varId = varId;
      hctx.playable = playable;
      hctx.playableCount = PLAYABLE_COUNT[varId];
      hctx.cfg = cfg;
      hctx.t0 = t0;
      hctx.budgetMs = effBudget * 0.92;
      hctx.localStop = &stopHelpers;

      if (exact) {
        int idx = tid % int(rootMoves.size());
        for (int pass = 0; pass < int(rootMoves.size()) && !hctx.abort; pass++) {
          uint8_t sq = rootMoves[(idx + pass) % rootMoves.size()];
          uint64_t mv = 1ULL << sq;
          uint64_t fl = bbFlip(mv, me, opp);
          hctx.solveExact(opp & ~fl, me | mv | fl, empties - 1, -hctx.playableCount, hctx.playableCount, false, 1);
        }
      } else {
        for (int d = 2 + (tid & 1); d <= cfg.maxDepth && !hctx.abort; d++) {
          uint8_t sq = rootMoves[tid % rootMoves.size()];
          uint64_t mv = 1ULL << sq;
          uint64_t fl = bbFlip(mv, me, opp);
          hctx.searchMid(opp & ~fl, me | mv | fl, empties - 1, d - 1, -1000000, 1000000, false, 1, sq);
        }
      }
      helperNodes.fetch_add(hctx.nodes, std::memory_order_relaxed);
    });
  }

  SearchContext ctx;
  ctx.varId = varId;
  ctx.playable = playable;
  ctx.playableCount = PLAYABLE_COUNT[varId];
  ctx.cfg = cfg;
  ctx.t0 = t0;
  ctx.budgetMs = effBudget;

  std::vector<int> rootScores(rootMoves.size(), exact ? -64 : -999999);
  std::vector<bool> hasScore(rootMoves.size(), false);
  uint8_t bestSq = rootMoves[0];
  int bestScore = -1000000000;
  int completedDepth = 0;

  if (exact) {
    int alpha = -ctx.playableCount;
    int beta = ctx.playableCount;
    int bestIdx = 0;
    for (size_t i = 0; i < rootMoves.size(); i++) {
      if (ctx.shouldAbort()) break;
      uint8_t sq = rootMoves[i];
      uint64_t mv = 1ULL << sq;
      uint64_t fl = bbFlip(mv, me, opp);
      uint64_t nMe = me | mv | fl;
      uint64_t nOpp = opp & ~fl;
      int raw;
      if (i == 0) {
        raw = -ctx.solveExact(nOpp, nMe, empties - 1, -beta, -alpha, false, 1);
      } else {
        raw = -ctx.solveExact(nOpp, nMe, empties - 1, -alpha - 1, -alpha, false, 1);
        if (!ctx.abort && raw > alpha && raw < beta) {
          raw = -ctx.solveExact(nOpp, nMe, empties - 1, -beta, -raw, false, 1);
        }
      }
      if (ctx.abort) break;
      rootScores[i] = raw;
      hasScore[i] = true;
      if (raw > bestScore) {
        bestScore = raw;
        bestSq = sq;
        bestIdx = int(i);
      }
      if (raw > alpha) alpha = raw;
    }
    completedDepth = empties;
    (void)bestIdx;
  } else {
    double lastDur = 0.0;
    std::vector<int> order(rootMoves.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = int(i);

    for (int d = 1; d <= cfg.maxDepth; d++) {
      auto ts = std::chrono::steady_clock::now();
      double elapsedSoFar = std::chrono::duration<double, std::milli>(ts - t0).count();
      if (d > 1 && effBudget - elapsedSoFar < 2.0 * lastDur) break;

      std::sort(order.begin(), order.end(), [&](int a, int b) {
        bool ba = (rootMoves[a] == bestSq);
        bool bb = (rootMoves[b] == bestSq);
        if (ba != bb) return ba;
        int sa = hasScore[a] ? rootScores[a] : STATIC_W[varId][rootMoves[a]];
        int sb = hasScore[b] ? rootScores[b] : STATIC_W[varId][rootMoves[b]];
        return sa > sb;
      });

      int delta = cfg.code >= 5 ? 90 : 110;
      int alpha = (d >= 5 && std::abs(bestScore) < TERM_BASE) ? (bestScore - delta) : -1000000000;
      int beta = (d >= 5 && std::abs(bestScore) < TERM_BASE) ? (bestScore + delta) : 1000000000;

      std::vector<int> iterScores = rootScores;
      std::vector<bool> iterHas = hasScore;
      uint8_t iterBestSq = bestSq;
      int iterBest = -1000000000;
      int expandSteps = 0;

      for (;;) {
        int curAlpha = alpha;
        iterBest = -1000000000;
        bool abortedThisPass = false;
        for (size_t idx = 0; idx < order.size(); idx++) {
          int mi = order[idx];
          uint8_t sq = rootMoves[mi];
          uint64_t mv = 1ULL << sq;
          uint64_t fl = bbFlip(mv, me, opp);
          uint64_t nMe = me | mv | fl;
          uint64_t nOpp = opp & ~fl;
          int raw;
          if (idx == 0 || alpha <= -900000000) {
            raw = -ctx.searchMid(nOpp, nMe, empties - 1, d - 1, -beta, -curAlpha, false, 1, sq);
          } else {
            raw = -ctx.searchMid(nOpp, nMe, empties - 1, d - 1, -curAlpha - 1, -curAlpha, false, 1, sq);
            if (!ctx.abort && raw > curAlpha && raw < beta) {
              raw = -ctx.searchMid(nOpp, nMe, empties - 1, d - 1, -beta, -raw, false, 1, sq);
            }
          }
          if (ctx.abort) { abortedThisPass = true; break; }
          iterScores[mi] = raw;
          iterHas[mi] = true;
          if (raw > iterBest) { iterBest = raw; iterBestSq = sq; }
          if (raw > curAlpha) curAlpha = raw;
        }
        if (abortedThisPass) break;
        if (alpha > -900000000 && iterBest <= alpha) {
          expandSteps++;
          if (expandSteps >= 3) alpha = -1000000000;
          else { delta *= 2; alpha = iterBest - delta; }
        } else if (beta < 900000000 && iterBest >= beta) {
          expandSteps++;
          if (expandSteps >= 3) beta = 1000000000;
          else { delta *= 2; beta = iterBest + delta; }
        } else {
          break;
        }
      }

      if (ctx.abort) break;
      rootScores = iterScores;
      hasScore = iterHas;
      bestSq = iterBestSq;
      bestScore = iterBest;
      completedDepth = d;
      lastDur = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - ts).count();
      if (std::abs(bestScore) >= TERM_BASE) break;
    }
  }

  stopHelpers.store(true, std::memory_order_relaxed);
  for (auto& th : helpers) th.join();

  auto t1 = std::chrono::steady_clock::now();
  int elapsedMs = std::max(1, int(std::round(std::chrono::duration<double, std::milli>(t1 - t0).count())));
  uint64_t totalNodes = ctx.nodes + helperNodes.load(std::memory_order_relaxed);

  out.exact = exact;
  out.depth = completedDepth;
  out.threads = numThreads;
  out.nodes = totalNodes;
  out.ms = elapsedMs;
  out.nps = (totalNodes * 1000ULL) / uint64_t(elapsedMs);

  for (size_t i = 0; i < rootMoves.size(); i++) {
    RankedMoveResult rm;
    rm.sq = rootMoves[i];
    rm.raw = hasScore[i] ? rootScores[i] : (exact ? -ctx.playableCount : STATIC_W[varId][rootMoves[i]] - 10000);
    rm.isBest = (rootMoves[i] == bestSq);
    rm.pv = extractPV(me, opp, varId, rootMoves[i], exact);
    out.ranked.push_back(std::move(rm));
  }
  std::sort(out.ranked.begin(), out.ranked.end(), [](const RankedMoveResult& a, const RankedMoveResult& b) {
    if (a.isBest != b.isBest) return a.isBest;
    return a.raw > b.raw;
  });
  return out;
}

static std::string resultToJson(const SearchResult& res) {
  std::ostringstream ss;
  ss << "{\"exact\":" << (res.exact ? "true" : "false")
     << ",\"depth\":" << res.depth
     << ",\"threads\":" << res.threads
     << ",\"nodes\":" << res.nodes
     << ",\"ms\":" << res.ms
     << ",\"nps\":" << res.nps
     << ",\"ranked\":[";
  for (size_t i = 0; i < res.ranked.size(); i++) {
    if (i > 0) ss << ",";
    const auto& r = res.ranked[i];
    ss << "{\"sq\":" << r.sq << ",\"raw\":" << r.raw << ",\"isBest\":" << (r.isBest ? "true" : "false") << ",\"pv\":[";
    for (size_t j = 0; j < r.pv.size(); j++) {
      if (j > 0) ss << ",";
      ss << r.pv[j];
    }
    ss << "]}";
  }
  ss << "]}";
  return ss.str();
}

} // namespace ryanmorph
