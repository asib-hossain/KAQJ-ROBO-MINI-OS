// ============================================================
// boot_screen.cpp — boot splash renderer (text-only, animated)
//
// Layout (128x64 reference):
//   y 14  brand word   size 1, centered     (small brand line)
//   y 26  model name   size 3, centered     (large robot model line)
//   y 54  underline  grows with progress
// The reveal is a left-to-right wipe of the model line (progress
// 0.15..0.75) plus the growing underline (0.5..1.0). Deliberately
// quiet: no logo, no icon, no mascot — text only.
// ============================================================
#include "ui/boot_screen.h"

#include "os_config/brand_config.h"

namespace ui {

namespace {
constexpr float WIPE_START = 0.15f;
constexpr float WIPE_END = 0.75f;
constexpr float LINE_START = 0.50f;
}  // namespace

void drawBootScreen(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                    float progress) {
  const brand::BrandIdentity& id = brand::identity();
  if (progress < 0) progress = 0;
  if (progress > 1) progress = 1;

  gfx.fillScreen(0);
  gfx.setTextColor(1);
  gfx.setTextWrap(false);

  int16_t x1 = 0, y1 = 0;
  uint16_t tw = 0, th = 0;

  // ---- small brand line at the top (visible from the first frame) ----
  gfx.setTextSize(1);
  gfx.getTextBounds(id.brandName, 0, 0, &x1, &y1, &tw, &th);
  gfx.setCursor((width - tw) / 2, 14);
  gfx.print(id.brandName);

  // ---- large model name, wiped in with progress ----
  gfx.setTextSize(3);
  gfx.getTextBounds(id.robotModelName, 0, 0, &x1, &y1, &tw, &th);
  const int mx = (width - tw) / 2;
  const int my = 26;
  if (progress > WIPE_START) {
    gfx.setCursor(mx, my);
    gfx.print(id.robotModelName);
    const float wipe =
        (progress - WIPE_START) / (WIPE_END - WIPE_START);  // 0..1
    if (wipe < 1) {
      // Cover the not-yet-revealed tail of the model line (black wipe).
      const int coverX = mx + (int)(tw * wipe);
      gfx.fillRect(coverX, my - 1, (uint16_t)(width - coverX), th + 2, 0);
    }
  } else {
    gfx.fillRect(mx, my - 1, tw, th + 2, 0);  // keep the line blank
  }

  // ---- underline under the model name (grows at the end) ----
  if (progress > LINE_START) {
    const float lp = (progress - LINE_START) / (1.0f - LINE_START);
    const int uw = (int)(tw * lp);
    const int uy = height - 9;  // baseline-anchored (55 px on a 64 panel)
    if (uw > 0 && uy >= 0) {
      gfx.fillRect(mx + (tw - uw) / 2, uy, (uint16_t)uw, 1, 1);
    }
  }
}

}  // namespace ui
