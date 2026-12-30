// ============================================================
// Adafruit_GFX.h — host-test stand-in for the real Adafruit_GFX
// library (reconstructed 0.3.1 maintenance).
//
// 1-bit framebuffer with the classic 5x7 GLCD font. Implements
// exactly the API surface the OS UI uses (see firmware/src/ui and
// firmware/src/apps) plus the pixel-introspection helpers the host
// tests assert against (pixelCount / pixelCountIn). Header-only:
// tests/host/run_host_tests.sh adds this directory to the include
// path and compiles no extra translation unit for it.
//
// Colour semantics match the real library: 1 = set, 0 = clear;
// setTextColor(c) keeps the background transparent, setTextColor(c, bg)
// with bg != c paints the glyph background (used for inverted bars).
// ============================================================
#pragma once

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// ---- Arduino environment stand-ins ----------------------------------
// The real Adafruit_GFX.h pulls in Arduino.h, which supplies these to
// the face engine (random look-around / blink jitter). The stub keeps
// host builds self-contained: fixed-seed, deterministic values so test
// runs are repeatable.
#ifndef PI
#define PI 3.1415926535897932384626433832795
#endif

namespace gfxstub {
// Seed once per process so face-animation jitter is reproducible.
inline void seedOnce() {
  static bool seeded = []() {
    srand(20261228u);
    return true;
  }();
  (void)seeded;
}

// ---- 0.6.3 draw-call instrumentation (host tests only) ----
// Lets a test PROVE which drawing primitives a render path used: the
// face screen must be exactly fillScreen + drawBitmap and ZERO text
// calls. Counters are process-global; resetStats() zeroes them.
struct GfxCallStats {
  uint32_t fillScreen = 0;
  uint32_t drawBitmap = 0;
  uint32_t drawChar = 0;   // any text glyph paint
  uint32_t print = 0;      // print() call count
  uint32_t setCursor = 0;
  uint32_t setTextOps = 0; // setTextColor/Size/Wrap
  uint32_t lines = 0;      // drawLine/drawRect/drawCircle family
  uint32_t rects = 0;      // fillRect/drawRect + helpers
  void reset() { *this = GfxCallStats(); }
};
inline GfxCallStats& stats() {
  static GfxCallStats s;
  return s;
}
inline void resetStats() { stats().reset(); }
}  // namespace gfxstub

inline long random(long howbig) {
  gfxstub::seedOnce();
  if (howbig <= 0) return 0;
  return (long)((rand() / (RAND_MAX + 1.0)) * howbig);
}
inline long random(long howsmall, long howbig) {
  if (howsmall >= howbig) return howsmall;
  const long diff = howbig - howsmall;
  return random(diff) + howsmall;
}

class Adafruit_GFX {
 public:
  Adafruit_GFX(uint16_t w, uint16_t h) : W_(w), H_(h) {
    // 1-bit packed framebuffer, row-major (like the SSD1306 buffer).
    const size_t bytes = (size_t)((W_ + 7) / 8) * H_;
    buf_ = (uint8_t*)calloc(bytes, 1);
  }
  ~Adafruit_GFX() { free(buf_); }

  Adafruit_GFX(const Adafruit_GFX&) = delete;
  Adafruit_GFX& operator=(const Adafruit_GFX&) = delete;

  uint16_t width() const { return W_; }
  uint16_t height() const { return H_; }

  // ---- introspection used by the host tests ----
  uint32_t pixelCount() const {
    uint32_t n = 0;
    for (uint32_t i = 0; i < byteCount(); i++) n += popcount8(buf_[i]);
    return n;
  }
  uint32_t pixelCountIn(int16_t x, int16_t y, int16_t w, int16_t h) const {
    if (w <= 0 || h <= 0) return 0;
    uint32_t n = 0;
    for (int16_t yy = y; yy < y + h; yy++) {
      for (int16_t xx = x; xx < x + w; xx++) {
        if (xx >= 0 && yy >= 0 && xx < (int16_t)W_ && yy < (int16_t)H_ &&
            bit(xx, yy)) {
          n++;
        }
      }
    }
    return n;
  }

  // ---- primitives ----
  void fillScreen(uint8_t color) {
    gfxstub::stats().fillScreen++;
    fillRect(0, 0, W_, H_, color);
  }

  void drawPixel(int16_t x, int16_t y, uint8_t color) {
    if (x < 0 || y < 0 || x >= (int16_t)W_ || y >= (int16_t)H_) return;
    uint8_t* b = &buf_[(size_t)y * ((W_ + 7) / 8) + (x >> 3)];
    const uint8_t mask = (uint8_t)(0x80 >> (x & 7));
    if (color) {
      *b |= mask;
    } else {
      *b &= (uint8_t)~mask;
    }
  }

  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint8_t color) {
    for (int16_t i = 0; i < w; i++) drawPixel((int16_t)(x + i), y, color);
  }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint8_t color) {
    for (int16_t i = 0; i < h; i++) drawPixel(x, (int16_t)(y + i), color);
  }
  void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                uint8_t color) {
    gfxstub::stats().lines++;
    // Bresenham.
    int16_t dx = x1 - x0, dy = y1 - y0;
    int16_t sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
    dx = dx < 0 ? -dx : dx;
    dy = dy < 0 ? -dy : dy;
    int16_t err = dx - dy;
    for (;;) {
      drawPixel(x0, y0, color);
      if (x0 == x1 && y0 == y1) break;
      int16_t e2 = (int16_t)(err * 2);
      if (e2 > -dy) {
        err -= dy;
        x0 += sx;
      }
      if (e2 < dx) {
        err += dx;
        y0 += sy;
      }
    }
  }

  void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
    gfxstub::stats().lines++;
    drawFastHLine(x, y, w, color);
    drawFastHLine(x, (int16_t)(y + h - 1), w, color);
    drawFastVLine(x, y, h, color);
    drawFastVLine((int16_t)(x + w - 1), y, h, color);
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t color) {
    gfxstub::stats().rects++;
    for (int16_t yy = y; yy < y + h; yy++) {
      drawFastHLine(x, yy, w, color);
    }
  }

  void drawCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color) {
    // Midpoint circle.
    int16_t f = (int16_t)(1 - r), ddX = 1, ddY = (int16_t)(-2 * r), x = 0,
            y = r;
    drawPixel(x0, (int16_t)(y0 + r), color);
    drawPixel(x0, (int16_t)(y0 - r), color);
    drawPixel((int16_t)(x0 + r), y0, color);
    drawPixel((int16_t)(x0 - r), y0, color);
    while (x < y) {
      if (f >= 0) {
        y--;
        ddY += 2;
        f += ddY;
      }
      x++;
      ddX += 2;
      f += ddX;
      drawPixel((int16_t)(x0 + x), (int16_t)(y0 + y), color);
      drawPixel((int16_t)(x0 - x), (int16_t)(y0 + y), color);
      drawPixel((int16_t)(x0 + x), (int16_t)(y0 - y), color);
      drawPixel((int16_t)(x0 - x), (int16_t)(y0 - y), color);
      drawPixel((int16_t)(x0 + y), (int16_t)(y0 + x), color);
      drawPixel((int16_t)(x0 - y), (int16_t)(y0 + x), color);
      drawPixel((int16_t)(x0 + y), (int16_t)(y0 - x), color);
      drawPixel((int16_t)(x0 - y), (int16_t)(y0 - x), color);
    }
  }
  void fillCircle(int16_t x0, int16_t y0, int16_t r, uint8_t color) {
    drawFastVLine(x0, (int16_t)(y0 - r), (int16_t)(2 * r + 1), color);
    int16_t f = (int16_t)(1 - r), ddX = 1, ddY = (int16_t)(-2 * r), x = 0,
            y = r;
    while (x < y) {
      if (f >= 0) {
        y--;
        ddY += 2;
        f += ddY;
      }
      x++;
      ddX += 2;
      f += ddX;
      drawFastVLine((int16_t)(x0 + x), (int16_t)(y0 - y), (int16_t)(2 * y + 1),
                    color);
      drawFastVLine((int16_t)(x0 - x), (int16_t)(y0 - y), (int16_t)(2 * y + 1),
                    color);
      drawFastVLine((int16_t)(x0 + y), (int16_t)(y0 - x), (int16_t)(2 * x + 1),
                    color);
      drawFastVLine((int16_t)(x0 - y), (int16_t)(y0 - x), (int16_t)(2 * x + 1),
                    color);
    }
  }

  void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                     uint8_t color) {
    drawFastHLine((int16_t)(x + r), y, (int16_t)(w - 2 * r), color);
    drawFastHLine((int16_t)(x + r), (int16_t)(y + h - 1),
                  (int16_t)(w - 2 * r), color);
    drawFastVLine(x, (int16_t)(y + r), (int16_t)(h - 2 * r), color);
    drawFastVLine((int16_t)(x + w - 1), (int16_t)(y + r),
                  (int16_t)(h - 2 * r), color);
    drawCircleHelper((int16_t)(x + r), (int16_t)(y + r), r, 1, color);
    drawCircleHelper((int16_t)(x + w - r - 1), (int16_t)(y + r), r, 2, color);
    drawCircleHelper((int16_t)(x + w - r - 1), (int16_t)(y + h - r - 1), r, 4,
                     color);
    drawCircleHelper((int16_t)(x + r), (int16_t)(y + h - r - 1), r, 8, color);
  }
  void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r,
                     uint8_t color) {
    fillRect((int16_t)(x + r), y, (int16_t)(w - 2 * r), h, color);
    fillCircleHelper((int16_t)(x + w - r - 1), (int16_t)(y + r), r, 1,
                     (int16_t)(h - 2 * r - 1), color);
    fillCircleHelper((int16_t)(x + r), (int16_t)(y + r), r, 2,
                     (int16_t)(h - 2 * r - 1), color);
  }

  void drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2,
                    int16_t y2, uint8_t color) {
    drawLine(x0, y0, x1, y1, color);
    drawLine(x1, y1, x2, y2, color);
    drawLine(x2, y2, x0, y0, color);
  }
  void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2,
                    int16_t y2, uint8_t color) {
    // Sort by y (y0 <= y1 <= y2).
    if (y0 > y1) { swap(x0, x1); swap(y0, y1); }
    if (y1 > y2) { swap(x1, x2); swap(y1, y2); }
    if (y0 > y1) { swap(x0, x1); swap(y0, y1); }
    if (y0 == y2) {
      const int16_t a = (y0 == y1) ? x0 : x2;
      hline(x0, a, y0, color);
      return;
    }
    int16_t last = y1;
    if (y1 == y2) last--;
    for (int16_t yy = y0; yy <= last; yy++) {
      const int16_t xa = x0 + (int16_t)(((int32_t)(x2 - x0) * (yy - y0)) /
                                        (int32_t)(y2 - y0));
      int16_t xb;
      if (yy < y1) {
        xb = x0 + (int16_t)(((int32_t)(x1 - x0) * (yy - y0)) /
                            (int32_t)(y1 - y0));
      } else {
        xb = x1 + (int16_t)(((int32_t)(x2 - x1) * (yy - y1)) /
                            (int32_t)(y2 - y1));
      }
      hline(xa, xb, yy, color);
    }
    for (int16_t yy = (int16_t)(y1 + 1); yy <= y2; yy++) {
      const int16_t xa = x2 + (int16_t)(((int32_t)(x0 - x2) * (yy - y2)) /
                                        (int32_t)(y0 - y2));
      hline(xa, x1, yy, color);
    }
  }

  // Horizontal MSB-first bitmap (real Adafruit_GFX drawBitmap layout,
  // same format the face pack artwork uses): each row is (w+7)/8
  // bytes, bit 7 of each byte is the leftmost pixel.
  void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w,
                  int16_t h, uint8_t color) {
    gfxstub::stats().drawBitmap++;
    if (bitmap == nullptr || w <= 0 || h <= 0) return;
    const int16_t bytesPerRow = (int16_t)((w + 7) / 8);
    for (int16_t j = 0; j < h; j++) {
      for (int16_t i = 0; i < w; i++) {
        const uint8_t byte =
            bitmap[(size_t)j * bytesPerRow + (size_t)(i >> 3)];
        if (byte & (0x80 >> (i & 7))) {
          drawPixel((int16_t)(x + i), (int16_t)(y + j), color);
        }
      }
    }
  }

  // ---- text ----
  void setCursor(int16_t x, int16_t y) {
    gfxstub::stats().setCursor++;
    cursorX_ = x;
    cursorY_ = y;
  }
  void setTextColor(uint8_t c) {
    gfxstub::stats().setTextOps++;
    color_ = c;
    bg_ = c;
  }
  void setTextColor(uint8_t c, uint8_t bg) {
    gfxstub::stats().setTextOps++;
    color_ = c;
    bg_ = bg;
  }
  void setTextSize(uint8_t s) {
    gfxstub::stats().setTextOps++;
    size_ = s < 1 ? 1 : s;
  }
  void setTextWrap(bool w) {
    gfxstub::stats().setTextOps++;
    wrap_ = w;
  }

  void print(const char* s) {
    gfxstub::stats().print++;
    if (s == nullptr) return;
    for (; *s; ++s) write(*s);
  }
  void print(char c) {
    gfxstub::stats().print++;
    write(c);
  }

  void getTextBounds(const char* s, int16_t x, int16_t y, int16_t* x1,
                     int16_t* y1, uint16_t* w, uint16_t* h) {
    if (x1) *x1 = x;
    if (y1) *y1 = y;
    if (w) *w = 0;
    if (h) *h = 0;
    if (s == nullptr) return;
    const uint16_t len = (uint16_t)strlen(s);
    if (len == 0) return;
    if (w) *w = (uint16_t)(6 * size_ * (len - 1) + 5 * size_);
    if (h) *h = (uint16_t)(8 * size_);
  }

 private:
  static void swap(int16_t& a, int16_t& b) {
    const int16_t t = a;
    a = b;
    b = t;
  }
  void hline(int16_t a, int16_t b, int16_t y, uint8_t color) {
    if (a > b) swap(a, b);
    drawFastHLine(a, y, (int16_t)(b - a + 1), color);
  }
  void drawCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t cornername,
                        uint8_t color) {
    int16_t f = (int16_t)(1 - r), ddX = 1, ddY = (int16_t)(-2 * r), x = 0,
            y = r;
    while (x < y) {
      if (f >= 0) {
        y--;
        ddY += 2;
        f += ddY;
      }
      x++;
      ddX += 2;
      f += ddX;
      if (cornername & 4) {
        drawPixel((int16_t)(x0 + x), (int16_t)(y0 + y), color);
        drawPixel((int16_t)(x0 + y), (int16_t)(y0 + x), color);
      }
      if (cornername & 2) {
        drawPixel((int16_t)(x0 + x), (int16_t)(y0 - y), color);
        drawPixel((int16_t)(x0 + y), (int16_t)(y0 - x), color);
      }
      if (cornername & 8) {
        drawPixel((int16_t)(x0 - y), (int16_t)(y0 + x), color);
        drawPixel((int16_t)(x0 - x), (int16_t)(y0 + y), color);
      }
      if (cornername & 1) {
        drawPixel((int16_t)(x0 - y), (int16_t)(y0 - x), color);
        drawPixel((int16_t)(x0 - x), (int16_t)(y0 - y), color);
      }
    }
  }
  void fillCircleHelper(int16_t x0, int16_t y0, int16_t r, uint8_t cornername,
                        int16_t delta, uint8_t color) {
    int16_t f = (int16_t)(1 - r), ddX = 1, ddY = (int16_t)(-2 * r), x = 0,
            y = r;
    while (x < y) {
      if (f >= 0) {
        y--;
        ddY += 2;
        f += ddY;
      }
      x++;
      ddX += 2;
      f += ddX;
      if (cornername & 1) {
        drawFastVLine((int16_t)(x0 + x), (int16_t)(y0 + y),
                      (int16_t)(2 * y + delta), color);
        drawFastVLine((int16_t)(x0 + y), (int16_t)(y0 + x),
                      (int16_t)(2 * x + delta), color);
      }
      if (cornername & 2) {
        drawFastVLine((int16_t)(x0 - x), (int16_t)(y0 + y),
                      (int16_t)(2 * y + delta), color);
        drawFastVLine((int16_t)(x0 - y), (int16_t)(y0 + x),
                      (int16_t)(2 * x + delta), color);
      }
    }
  }

  void write(char c) {
    if (c == '\n') {
      cursorX_ = 0;
      cursorY_ = (int16_t)(cursorY_ + 8 * size_);
      return;
    }
    if (c == '\r') return;
    if ((uint8_t)c < 0x20 || (uint8_t)c > 0x7E) c = '?';
    drawChar(cursorX_, cursorY_, c);
    cursorX_ = (int16_t)(cursorX_ + 6 * size_);
    if (wrap_ && (uint16_t)cursorX_ + 5 * size_ > W_) {
      cursorX_ = 0;
      cursorY_ = (int16_t)(cursorY_ + 8 * size_);
    }
  }

  void drawChar(int16_t x, int16_t y, char c) {
    gfxstub::stats().drawChar++;
    const uint8_t* glyph =
        kFont5x7 + (size_t)((uint8_t)c - 0x20) * 5;
    for (uint8_t col = 0; col < 5; col++) {
      const uint8_t bits = glyph[col];
      for (uint8_t row = 0; row < 7; row++) {
        const bool on = bits & (0x01 << row);
        for (uint8_t sy = 0; sy < size_; sy++) {
          for (uint8_t sx = 0; sx < size_; sx++) {
            const int16_t px = (int16_t)(x + col * size_ + sx);
            const int16_t py = (int16_t)(y + row * size_ + sy);
            if (on) {
              drawPixel(px, py, color_);
            } else if (bg_ != color_) {
              drawPixel(px, py, bg_);
            }
          }
        }
      }
    }
  }

  static uint8_t popcount8(uint8_t v) {
    uint8_t n = 0;
    while (v) {
      v &= (uint8_t)(v - 1);
      n++;
    }
    return n;
  }
  bool bit(int16_t x, int16_t y) const {
    const uint8_t b = buf_[(size_t)y * ((W_ + 7) / 8) + (x >> 3)];
    return b & (0x80 >> (x & 7));
  }
  size_t byteCount() const { return (size_t)((W_ + 7) / 8) * H_; }

  uint16_t W_, H_;
  uint8_t* buf_;
  int16_t cursorX_ = 0, cursorY_ = 0;
  uint8_t color_ = 1, bg_ = 1;
  uint8_t size_ = 1;
  bool wrap_ = true;

  // Classic 5x7 GLCD font, chars 0x20..0x7E, column-encoded LSB=top row.
  static const uint8_t kFont5x7[760];
};

// clang-format off
inline const uint8_t Adafruit_GFX::kFont5x7[760] = {
    0x00, 0x00, 0x00, 0x00, 0x00,  // ' '
    0x00, 0x00, 0x5F, 0x00, 0x00,  // '!'
    0x00, 0x07, 0x00, 0x07, 0x00,  // '"'
    0x14, 0x7F, 0x14, 0x7F, 0x14,  // '#'
    0x24, 0x2A, 0x7F, 0x2A, 0x12,  // '$'
    0x23, 0x13, 0x08, 0x64, 0x62,  // '%'
    0x36, 0x49, 0x55, 0x22, 0x50,  // '&'
    0x00, 0x05, 0x03, 0x00, 0x00,  // '\''
    0x00, 0x1C, 0x22, 0x41, 0x00,  // '('
    0x00, 0x41, 0x22, 0x1C, 0x00,  // ')'
    0x14, 0x08, 0x3E, 0x08, 0x14,  // '*'
    0x08, 0x08, 0x3E, 0x08, 0x08,  // '+'
    0x00, 0x50, 0x30, 0x00, 0x00,  // ','
    0x08, 0x08, 0x08, 0x08, 0x08,  // '-'
    0x00, 0x60, 0x60, 0x00, 0x00,  // '.'
    0x20, 0x10, 0x08, 0x04, 0x02,  // '/'
    0x3E, 0x51, 0x49, 0x45, 0x3E,  // '0'
    0x00, 0x42, 0x7F, 0x40, 0x00,  // '1'
    0x42, 0x61, 0x51, 0x49, 0x46,  // '2'
    0x21, 0x41, 0x45, 0x4B, 0x31,  // '3'
    0x18, 0x14, 0x12, 0x7F, 0x10,  // '4'
    0x27, 0x45, 0x45, 0x45, 0x39,  // '5'
    0x3C, 0x4A, 0x49, 0x49, 0x30,  // '6'
    0x01, 0x71, 0x09, 0x05, 0x03,  // '7'
    0x36, 0x49, 0x49, 0x49, 0x36,  // '8'
    0x06, 0x49, 0x49, 0x29, 0x1E,  // '9'
    0x00, 0x36, 0x36, 0x00, 0x00,  // ':'
    0x00, 0x56, 0x36, 0x00, 0x00,  // ';'
    0x00, 0x08, 0x14, 0x22, 0x41,  // '<'
    0x14, 0x14, 0x14, 0x14, 0x14,  // '='
    0x41, 0x22, 0x14, 0x08, 0x00,  // '>'
    0x02, 0x01, 0x51, 0x09, 0x06,  // '?'
    0x32, 0x49, 0x79, 0x41, 0x3E,  // '@'
    0x7E, 0x11, 0x11, 0x11, 0x7E,  // 'A'
    0x7F, 0x49, 0x49, 0x49, 0x36,  // 'B'
    0x3E, 0x41, 0x41, 0x41, 0x22,  // 'C'
    0x7F, 0x41, 0x41, 0x22, 0x1C,  // 'D'
    0x7F, 0x49, 0x49, 0x49, 0x41,  // 'E'
    0x7F, 0x09, 0x09, 0x01, 0x01,  // 'F'
    0x3E, 0x41, 0x41, 0x51, 0x32,  // 'G'
    0x7F, 0x08, 0x08, 0x08, 0x7F,  // 'H'
    0x00, 0x41, 0x7F, 0x41, 0x00,  // 'I'
    0x20, 0x40, 0x41, 0x3F, 0x01,  // 'J'
    0x7F, 0x08, 0x14, 0x22, 0x41,  // 'K'
    0x7F, 0x40, 0x40, 0x40, 0x40,  // 'L'
    0x7F, 0x02, 0x04, 0x02, 0x7F,  // 'M'
    0x7F, 0x04, 0x08, 0x10, 0x7F,  // 'N'
    0x3E, 0x41, 0x41, 0x41, 0x3E,  // 'O'
    0x7F, 0x09, 0x09, 0x09, 0x06,  // 'P'
    0x3E, 0x41, 0x51, 0x21, 0x5E,  // 'Q'
    0x7F, 0x09, 0x19, 0x29, 0x46,  // 'R'
    0x26, 0x49, 0x49, 0x49, 0x32,  // 'S'
    0x01, 0x01, 0x7F, 0x01, 0x01,  // 'T'
    0x3F, 0x40, 0x40, 0x40, 0x3F,  // 'U'
    0x1F, 0x20, 0x40, 0x20, 0x1F,  // 'V'
    0x7F, 0x20, 0x18, 0x20, 0x7F,  // 'W'
    0x63, 0x14, 0x08, 0x14, 0x63,  // 'X'
    0x03, 0x04, 0x78, 0x04, 0x03,  // 'Y'
    0x61, 0x59, 0x49, 0x4D, 0x43,  // 'Z'
    0x00, 0x00, 0x7F, 0x41, 0x41,  // '['
    0x02, 0x04, 0x08, 0x10, 0x20,  // '\\'
    0x41, 0x41, 0x7F, 0x00, 0x00,  // ']'
    0x04, 0x02, 0x01, 0x02, 0x04,  // '^'
    0x40, 0x40, 0x40, 0x40, 0x40,  // '_'
    0x00, 0x01, 0x02, 0x04, 0x00,  // '`'
    0x20, 0x54, 0x54, 0x54, 0x78,  // 'a'
    0x7F, 0x48, 0x44, 0x44, 0x38,  // 'b'
    0x38, 0x44, 0x44, 0x44, 0x20,  // 'c'
    0x38, 0x44, 0x44, 0x48, 0x7F,  // 'd'
    0x38, 0x54, 0x54, 0x54, 0x18,  // 'e'
    0x08, 0x7E, 0x09, 0x01, 0x02,  // 'f'
    0x0C, 0x52, 0x52, 0x52, 0x3E,  // 'g'
    0x7F, 0x08, 0x04, 0x04, 0x78,  // 'h'
    0x00, 0x44, 0x7D, 0x40, 0x00,  // 'i'
    0x20, 0x40, 0x44, 0x3D, 0x00,  // 'j'
    0x7F, 0x10, 0x28, 0x44, 0x00,  // 'k'
    0x00, 0x41, 0x7F, 0x40, 0x00,  // 'l'
    0x7C, 0x04, 0x18, 0x04, 0x78,  // 'm'
    0x7C, 0x08, 0x04, 0x04, 0x78,  // 'n'
    0x38, 0x44, 0x44, 0x44, 0x38,  // 'o'
    0x7C, 0x14, 0x14, 0x14, 0x08,  // 'p'
    0x08, 0x14, 0x14, 0x18, 0x7C,  // 'q'
    0x7C, 0x08, 0x04, 0x04, 0x08,  // 'r'
    0x48, 0x54, 0x54, 0x54, 0x20,  // 's'
    0x04, 0x3F, 0x44, 0x40, 0x20,  // 't'
    0x3C, 0x40, 0x40, 0x20, 0x7C,  // 'u'
    0x1C, 0x20, 0x40, 0x20, 0x1C,  // 'v'
    0x3C, 0x40, 0x30, 0x40, 0x3C,  // 'w'
    0x44, 0x28, 0x10, 0x28, 0x44,  // 'x'
    0x0C, 0x50, 0x50, 0x50, 0x3C,  // 'y'
    0x44, 0x64, 0x54, 0x4C, 0x44,  // 'z'
    0x00, 0x08, 0x36, 0x41, 0x00,  // '{'
    0x00, 0x00, 0x7F, 0x00, 0x00,  // '|'
    0x00, 0x41, 0x36, 0x08, 0x00,  // '}'
    0x08, 0x08, 0x2A, 0x1C, 0x08,  // '~'
};
// clang-format on
