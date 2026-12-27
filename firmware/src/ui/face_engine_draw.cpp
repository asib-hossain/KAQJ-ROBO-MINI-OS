// ============================================================
// face_engine_draw.cpp — face renderer (verified primitives)
//
// Line-for-line port of the test-005/006 drawing helpers: clipping
// rects, rounded rects, circles, triangles, heart, and drawEyes with
// per-eye scale, lids and optional pupil.
// ============================================================
#include "ui/face_draw.h"

#include <math.h>

namespace ui {

namespace {

inline int I(float v) { return (int)floorf(v + 0.5f); }

// Verified engine geometry constants (test-005/006 lineage).
constexpr int EYE_W = 36;
constexpr int EYE_H = 36;
constexpr int RADIUS = 8;
constexpr int GAP = 14;
constexpr int EYE_Y = 0;
constexpr bool CYCLOPS = false;
constexpr bool PUPIL = false;
constexpr int PUPIL_R = 6;

void fRect(Adafruit_GFX* gfx, int w, int h, int x, int y, int rw, int rh,
           uint8_t c) {
  if (x < 0) { rw += x; x = 0; }
  if (y < 0) { rh += y; y = 0; }
  if (x + rw > w) rw = w - x;
  if (y + rh > h) rh = h - y;
  if (rw <= 0 || rh <= 0) return;
  gfx->fillRect(x, y, rw, rh, c ? 1 : 0);
}

void fRRect(Adafruit_GFX* gfx, int w, int h, int x, int y, int rw, int rh,
            int r, uint8_t c) {
  if (x < 0) { rw += x; x = 0; }
  if (y < 0) { rh += y; y = 0; }
  if (rw <= 0 || rh <= 0) return;
  int m = ((rw < rh ? rw : rh) - 2) / 2;
  if (r > m) r = m;
  if (r < 1) {
    fRect(gfx, w, h, x, y, rw, rh, c);
    return;
  }
  gfx->fillRoundRect(x, y, rw, rh, r, c ? 1 : 0);
}

void fCircle(Adafruit_GFX* gfx, int x, int y, int r, uint8_t c) {
  if (x < 0 || y < 0 || r < 1) return;
  gfx->fillCircle(x, y, r, c ? 1 : 0);
}

void fTri(Adafruit_GFX* gfx, int x0, int y0, int x1, int y1, int x2, int y2,
          uint8_t c) {
  gfx->fillTriangle(x0, y0, x1, y1, x2, y2, c ? 1 : 0);
}

void drawHeart(Adafruit_GFX* gfx, int cx, int cy, int s) {
  int R = s / 4;
  if (R < 2) R = 2;
  fCircle(gfx, cx - R, cy - R / 2, R, 1);
  fCircle(gfx, cx + R, cy - R / 2, R, 1);
  fTri(gfx, cx - 2 * R, cy - R / 2, cx + 2 * R, cy - R / 2, cx, cy + R * 3 / 2,
       1);
}

}  // namespace

void feDrawEyes(Adafruit_GFX* gfx, uint8_t width, uint8_t height,
                const float cur[9], float gx, float gy, float bf, float bob) {
  const int n = CYCLOPS ? 1 : 2;
  for (int e = 0; e < n; e++) {
    const float sc = CYCLOPS ? 1.0f : (e == 0 ? cur[6] : cur[7]) / 100.0f;
    const float w = EYE_W * cur[0] / 100.0f;
    const float h = EYE_H * cur[1] / 100.0f * sc * bf;
    const float off = CYCLOPS ? 0.0f : (GAP / 2.0f + EYE_W / 2.0f);
    const float cx = width / 2.0f + (e == 0 ? -off : off) + gx;
    const float cy = height / 2.0f + EYE_Y + gy + bob;

    int wi = I(w);
    int hi = I(h);
    if (hi < 1) hi = 1;
    const int x = I(cx - w / 2.0f);
    const int y = I(cy - h / 2.0f);

    if (cur[8] > 50) {
      drawHeart(gfx, I(cx), I(cy), wi);
      continue;
    }

    fRRect(gfx, width, height, x, y, wi, hi, RADIUS, 1);

    if (PUPIL) {
      fCircle(gfx, I(cx + gx * 0.6f), I(cy + gy * 0.6f), PUPIL_R, 0);
    }

    if (cur[3] > 1) {
      const int ih = I(hi * cur[3] / 100.0f);
      if (e == 0)
        fTri(gfx, x - 1, y - 1, x + wi, y - 1, x + wi, y - 1 + ih, 0);
      else
        fTri(gfx, x + wi, y - 1, x - 1, y - 1, x - 1, y - 1 + ih, 0);
    }

    if (cur[4] > 1) {
      const int oh = I(hi * cur[4] / 100.0f);
      if (e == 0)
        fTri(gfx, x + wi, y - 1, x - 1, y - 1, x - 1, y - 1 + oh, 0);
      else
        fTri(gfx, x - 1, y - 1, x + wi, y - 1, x + wi, y - 1 + oh, 0);
    }

    const int th = I(hi * cur[2] / 100.0f);
    if (th > 0) fRect(gfx, width, height, x - 1, y - 1, wi + 2, th + 1, 0);

    const int bh = I(hi * cur[5] / 100.0f);
    if (bh > 0) {
      const int bw = wi + 4;
      const int bhh = hi + bh;
      fRRect(gfx, width, height, x - 2, y + hi - bh, bw, bhh,
             (bw < bhh ? bw : bhh) / 2, 0);
    }
  }
}

}  // namespace ui
