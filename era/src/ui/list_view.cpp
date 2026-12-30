// ============================================================
// list_view.cpp — scrolling vertical list renderer
// ============================================================
#include "ui/list_view.h"

namespace ui {

namespace {
constexpr uint8_t TITLE_H = 11;
constexpr uint8_t ROW_H = 10;
constexpr uint8_t FOOTER_H = 8;
}  // namespace

uint8_t listVisibleRows(uint8_t height) {
  if (height <= TITLE_H + FOOTER_H) return 0;
  return (uint8_t)((height - TITLE_H - FOOTER_H) / ROW_H);
}

uint8_t listFirstVisible(uint8_t selected, uint8_t count,
                         uint8_t visibleRows) {
  if (visibleRows == 0 || count == 0) return 0;
  if (count <= visibleRows) return 0;
  // Keep the selected row inside [first, first + visibleRows).
  if (selected < visibleRows) return 0;
  return (uint8_t)(selected - visibleRows + 1);
}

void drawListView(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                  const char* title, const ListViewRow* rows, uint8_t count,
                  uint8_t selected, const char* footer) {
  gfx.fillScreen(0);
  gfx.setTextWrap(false);
  gfx.setTextSize(1);

  // Title bar: inverted strip.
  gfx.fillRect(0, 0, width, TITLE_H, 1);
  gfx.setTextColor(0, 1);
  gfx.setCursor(2, 2);
  gfx.print(title != nullptr ? title : "");

  // Scrolling rows.
  const uint8_t visible = listVisibleRows(height);
  const uint8_t first = listFirstVisible(selected, count, visible);
  const uint8_t last = (uint8_t)(first + visible < count ? first + visible
                                                         : count);
  gfx.setTextColor(1);
  for (uint8_t i = first; i < last; i++) {
    const int y = 13 + (i - first) * ROW_H;
    const bool sel = (i == selected);
    if (sel) {
      gfx.fillRect(0, y - 1, width, ROW_H, 1);
      gfx.setTextColor(0, 1);
    } else {
      gfx.setTextColor(1);
    }
    gfx.setCursor(10, y);
    if (rows != nullptr && rows[i].label != nullptr) {
      gfx.print(rows[i].label);
    }
    if (sel) {
      gfx.setCursor(2, y);
      gfx.print('>');
    }
    // Optional right-aligned value column.
    if (rows != nullptr && rows[i].value != nullptr) {
      gfx.setCursor(width - 38, y);
      gfx.print(rows[i].value);
    }
    gfx.setTextColor(1);
  }

  // Scroll indicator when the window is scrolled (small mark in the
  // title bar right edge).
  if (count > visible && visible > 0) {
    gfx.fillRect((uint8_t)(width - 5), 2, 3, 3, 0);
  }

  // Footer hint line.
  if (footer != nullptr) {
    gfx.setTextColor(1);
    gfx.setCursor(2, (int)(height - FOOTER_H));
    gfx.print(footer);
  }
}

}  // namespace ui
