// ============================================================
// test_settings.cpp — settings defaults + memory store roundtrip +
// the touch-only navigation fix (every option reachable; adjust
// applies ONLY to the selected item; values wrap).
//
// 0.6.3 SINGLE FACE ENGINE: the "Auto emotions" item was removed with
// the original Era face engine. OsSettings no longer carries
// autoEmotions / facePackEnabled — the pack is the only face engine
// and facePackIndex selects the resting expression directly.
// 0.6.4 BUZZER FIX: the factory volume comes from the hardware
// profile's audio.volume field (the host suite compiles the
// C3_SSD1306 profile: audioVolume 50), so the assertion is written
// against the selected profile, not a magic number.
// ============================================================
#include "apps/settings_app.h"
#include "os_config/hardware_profile.h"
#include "os_core/settings_store.h"

#include "test_main.h"

using namespace os;

namespace {

SettingsApp& app() {
  static MemorySettingsStore store;
  static SettingsApp a(&store);
  return a;
}

}  // namespace

void run_settings_tests() {
  // ---- factory defaults ----
  const OsSettings def = defaultSettings();
  CHECK(def.contrast == 0xCF);
  CHECK(def.sleepTimeout == SleepTimeout::OFF);
  CHECK(def.volume == hw::profile().audioVolume);  // profile-driven (0.6.4)
  CHECK(def.volume == 50);  // host suite profile (c3-ssd1306) keeps 50
  CHECK(def.gameSounds == true);
  CHECK(def.facePackIndex == 0);  // resting face = Dasai Mochi Default

  // ---- timeout mapping ----
  CHECK(sleepTimeoutSeconds(SleepTimeout::OFF) == 0);
  CHECK(sleepTimeoutSeconds(SleepTimeout::S30) == 30);
  CHECK(sleepTimeoutSeconds(SleepTimeout::S60) == 60);
  CHECK(sleepTimeoutSeconds(SleepTimeout::S120) == 120);

  // ---- memory store: first load returns defaults ----
  MemorySettingsStore store;
  OsSettings s{};
  const bool hadStored = store.load(&s);
  CHECK(!hadStored);
  CHECK(s.contrast == 0xCF);
  CHECK(s.volume == 50);

  // ---- roundtrip ----
  s.contrast = 0x80;
  s.sleepTimeout = SleepTimeout::S60;
  s.volume = 77;
  s.gameSounds = false;
  s.facePackIndex = 9;
  CHECK(store.save(s));
  OsSettings loaded{};
  const bool ok = store.load(&loaded);
  CHECK(ok);
  CHECK(loaded.contrast == 0x80);
  CHECK(loaded.sleepTimeout == SleepTimeout::S60);
  CHECK(loaded.volume == 77);
  CHECK(loaded.gameSounds == false);
  CHECK(loaded.facePackIndex == 9);

  // ================= navigation fix (touch-only) =================
  SettingsApp& a = app();
  OsSettings cur = def;
  a.begin();
  a.setSettings(cur);

  // The bug: TAP used to adjust the first item forever, so only the
  // first option worked. Now TAP moves the selection down; every
  // option is reachable by tapping through the list. 0.6.3: the list
  // is Contrast, Sleep, Volume, Game sfx, About (5 items).
  const SettingsItem order[] = {
      SettingsItem::CONTRAST,      SettingsItem::SLEEP_TIMEOUT,
      SettingsItem::VOLUME,        SettingsItem::GAME_SFX,
      SettingsItem::ABOUT,
  };
  for (int i = 0; i < 5; i++) {
    CHECK(a.model().current() == order[i]);
    a.update(1000, hal::InputEvent::TAP);  // navigate
  }
  // Wrap-around back to the first item.
  CHECK(a.model().current() == SettingsItem::CONTRAST);
  a.update(1000, hal::InputEvent::TAP);
  CHECK(a.model().current() == SettingsItem::SLEEP_TIMEOUT);

  // UP/DOWN (gyro profiles) still move the selection both ways.
  a.update(1000, hal::InputEvent::UP);
  CHECK(a.model().current() == SettingsItem::CONTRAST);
  a.update(1000, hal::InputEvent::UP);
  CHECK(a.model().current() == SettingsItem::ABOUT);
  a.update(1000, hal::InputEvent::DOWN);
  CHECK(a.model().current() == SettingsItem::CONTRAST);

  // ---- contrast adjusts ONLY when Contrast is selected ----
  a.update(1000, hal::InputEvent::TAP);  // -> Sleep
  const uint8_t contrastBefore = a.settings().contrast;
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);  // adjusts Sleep, not contrast
  CHECK(a.settings().contrast == contrastBefore);
  CHECK(a.settings().sleepTimeout == SleepTimeout::S30);  // OFF -> S30

  // Contrast selected: MEDIUM_HOLD adjusts it (+16, wrap at 255).
  a.update(1000, hal::InputEvent::TAP);  // -> Volume
  a.update(1000, hal::InputEvent::TAP);  // -> Game sfx
  a.update(1000, hal::InputEvent::TAP);  // -> About
  a.update(1000, hal::InputEvent::TAP);  // -> Contrast
  CHECK(a.model().current() == SettingsItem::CONTRAST);
  a.setSettings(cur);  // contrast 0xCF (207), volume 50, timeout OFF
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.settings().contrast == (uint8_t)(0xCF + 16));
  CHECK(a.dirty());

  // Contrast wrap: from 255 +16 -> 15.
  OsSettings top = def;
  top.contrast = 255;
  a.begin();
  a.setSettings(top);
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.settings().contrast == 15);

  // ---- volume adjust + wrap (selected Volume) ----
  a.begin();
  a.setSettings(def);  // volume 50
  a.update(1000, hal::InputEvent::TAP);  // Sleep
  a.update(1000, hal::InputEvent::TAP);  // Volume
  CHECK(a.model().current() == SettingsItem::VOLUME);
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.settings().volume == 60);
  // 100 -> wrap to 0.
  OsSettings maxVol = def;
  maxVol.volume = 100;
  a.setSettings(maxVol);
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.settings().volume == 0);

  // ---- game sfx toggles (0.3.1) ----
  a.begin();
  a.setSettings(def);  // gameSounds true
  a.update(1000, hal::InputEvent::TAP);  // Sleep
  a.update(1000, hal::InputEvent::TAP);  // Volume
  a.update(1000, hal::InputEvent::TAP);  // Game sfx
  CHECK(a.model().current() == SettingsItem::GAME_SFX);
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.settings().gameSounds == false);
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.settings().gameSounds == true);

  // ---- sleep timeout cycles through every slot ----
  a.begin();
  a.setSettings(def);
  a.update(1000, hal::InputEvent::TAP);  // -> Sleep
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);  // OFF -> S30
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);  // S30 -> S60
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);  // S60 -> S120
  CHECK(a.settings().sleepTimeout == SleepTimeout::S120);
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);  // S120 -> OFF (wrap)
  CHECK(a.settings().sleepTimeout == SleepTimeout::OFF);

  // ---- About page toggles with the adjust gesture ----
  a.begin();
  a.setSettings(def);
  for (int i = 0; i < 4; i++) a.update(1000, hal::InputEvent::TAP);
  CHECK(a.model().current() == SettingsItem::ABOUT);
  CHECK(!a.aboutPage());
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(a.aboutPage());
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);
  CHECK(!a.aboutPage());

  // ---- dirty flag lifecycle ----
  a.begin();
  a.setSettings(def);
  CHECK(!a.dirty());
  a.update(1000, hal::InputEvent::MEDIUM_HOLD);  // adjust contrast
  CHECK(a.dirty());
  a.setSettings(a.settings());  // shell ack clears the flag
  CHECK(!a.dirty());
}
