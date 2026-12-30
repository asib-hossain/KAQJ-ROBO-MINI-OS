// ============================================================
// list_view.h — scrolling vertical list renderer (brand-free)
//
// Shared renderer for the main menu and the Settings list. Layout on a
// 128x64 panel: 11 px inverted title bar, a scrolling window of 10 px
// rows (4 visible), 8 px footer hint line. Selection follows the
// window so every item of a long list stays reachable (scrolling).
// Pure draw code over Adafruit_GFX: host-testable via the GFX stub.
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include <stdint.h>

namespace ui {

struct ListViewRow {
  const char* label;  // left column (required)
  const char* value;  // right column (nullptr = no value shown)
};

// Pure window math: index of the first visible row so that `selected`
// stays inside the window (host-testable without a GFX surface).
uint8_t listFirstVisible(uint8_t selected, uint8_t count,
                         uint8_t visibleRows);

// Visible rows for a panel of the given height (title + footer reserved).
uint8_t listVisibleRows(uint8_t height);

// Render the list. rows == nullptr with count == 0 clears the body.
void drawListView(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                  const char* title, const ListViewRow* rows, uint8_t count,
                  uint8_t selected, const char* footer);

}  // namespace ui
