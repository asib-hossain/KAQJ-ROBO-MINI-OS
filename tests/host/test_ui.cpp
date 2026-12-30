// ============================================================
// test_ui.cpp — boot screen reveal animation + scrolling list view
// (host build with the GFX stub; pixel-count assertions on a real
// 1-bit framebuffer)
// ============================================================
#include "os_config/device_identity.h"
#include "ui/boot_screen.h"
#include "ui/list_view.h"
#include "ui/main_menu.h"
#include "ui/theme.h"

#include "test_main.h"

void run_ui_tests() {
  // ---- list view window math (pure) ----
  CHECK(ui::listVisibleRows(64) == 4);
  CHECK(ui::listVisibleRows(20) == 0);
  CHECK(ui::listFirstVisible(0, 6, 4) == 0);
  CHECK(ui::listFirstVisible(3, 6, 4) == 0);
  CHECK(ui::listFirstVisible(4, 6, 4) == 1);   // window follows selection
  CHECK(ui::listFirstVisible(5, 6, 4) == 2);
  CHECK(ui::listFirstVisible(2, 3, 4) == 0);   // short list: no scrolling
  CHECK(ui::listFirstVisible(5, 6, 0) == 0);   // degenerate: safe

  // ---- list view rendering (title bar, rows, footer) ----
  {
    Adafruit_GFX gfx(128, 64);
    ui::ListViewRow rows[6];
    const char* labels[6] = {"One", "Two", "Three", "Four", "Five", "Six"};
    for (int i = 0; i < 6; i++) {
      rows[i].label = labels[i];
      rows[i].value = nullptr;
    }
    ui::drawListView(gfx, 128, 64, "Title", rows, 6, 0, "hint line");
    // Title bar is an inverted strip: full bar minus the scroll notch
    // and the inverted-text glyph holes ("Title" = 5 chars).
    CHECK(gfx.pixelCountIn(0, 0, 128, 11) > 1100);
    // Row region has content, footer has content.
    CHECK(gfx.pixelCountIn(0, 13, 128, 40) > 100);
    CHECK(gfx.pixelCountIn(0, 56, 128, 8) > 20);

    // Selected row (0) is inverted: a full-width bar at row y=12..21.
    CHECK(gfx.pixelCountIn(0, 12, 128, 10) > 1000);

    // Scrolling: selecting the last item moves the window (the first
    // visible row is no longer the selected one).
    Adafruit_GFX gfx2(128, 64);
    ui::drawListView(gfx2, 128, 64, "Title", rows, 6, 5, "hint line");
    CHECK(gfx2.pixelCountIn(0, 12, 128, 10) < 1000);  // row 0 not selected
    // The selection bar is now on the last visible row (y=42..51).
    CHECK(gfx2.pixelCountIn(0, 42, 128, 10) > 1000);
  }

  // ---- main menu renders with the device identity (6 items) ----
  {
    const uint8_t mac[6] = {0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC};
    const device::DeviceIdentity dev = device::make(mac);
    os::MenuModel menu;
    menu.reset();
    menu.next();
    menu.next();
    menu.next();
    menu.next();
    menu.next();  // last item selected -> scrolled window
    Adafruit_GFX gfx(128, 64);
    ui::drawMainMenu(gfx, 128, 64, dev, menu);
    CHECK(gfx.pixelCountIn(0, 0, 128, 11) > 900);
    CHECK(gfx.pixelCountIn(0, 56, 128, 8) > 20);  // footer (model name)
  }

  // ---- boot screen: text-only, animated reveal ----
  {
    Adafruit_GFX gfx(128, 64);
    // progress 0: blank apart from layout work (model line hidden).
    ui::drawBootScreen(gfx, 128, 64, 0.0f);
    CHECK(gfx.pixelCount() < 500);  // quiet start (nothing big revealed)

    // progress 0.5: partial reveal of the large model name.
    ui::drawBootScreen(gfx, 128, 64, 0.5f);
    const uint32_t mid = gfx.pixelCount();

    // progress 1.0: fully revealed + underline.
    ui::drawBootScreen(gfx, 128, 64, 1.0f);
    const uint32_t full = gfx.pixelCount();
    CHECK(full > mid);                       // reveal grows monotonically
    CHECK(gfx.pixelCountIn(0, 55, 128, 1) > 30);  // underline drawn

    // The reveal is a wipe: at 1.0 the model region is densely lit.
    CHECK(gfx.pixelCountIn(0, 26, 128, 28) > 200);

    // Boot screen draws no robot logo bitmap (text-only design):
    // the top 12 rows stay dark except the small brand line at y=14.
    CHECK(gfx.pixelCountIn(0, 0, 128, 12) == 0);
  }

  // ---- theme registry untouched ----
  CHECK(ui::resolveTheme("classic-dark") == ui::defaultTheme());
  CHECK(ui::resolveTheme("classic-light") != nullptr);
}
