// ============================================================
// app_registry.cpp — application registry
//
// Adding an app for a future milestone = one instance + one row here.
// Menu-slot indices: 0 clock, 1 legacy Jump game (menu-free), 2
// settings, 3 sound test, 4 games hub, 5 timer, 6 website.
// 0.6.4: the FacesApp slot (7) is REMOVED — the two duplicate face
// menu rows are gone and the on-device selector app with them; the
// resting expression is selected over the wire vocabulary.
// ============================================================
#include "apps/app_registry.h"

#include "apps/clock_app.h"
#include "apps/game_app.h"
#include "apps/games_hub.h"
#include "apps/settings_app.h"
#include "apps/sound_test_app.h"
#include "apps/timer_app.h"
#include "apps/website_app.h"
#include "os_core/settings_store.h"

namespace os {

namespace {

// Owned static instances; SettingsApp borrows the platform store.
SettingsStore* platformStore() { return createPlatformSettingsStore(); }

struct AppSlots {
  ClockApp clock;
  GameApp game;
  SettingsApp settings{platformStore()};
  SoundTestApp soundTest{nullptr};  // audio bound by the shell at boot
  GamesHubApp gamesHub;             // audio bound by the shell at boot
  TimerApp timer;                   // audio bound by the shell at boot
  WebsiteApp website;               // WebActions bound by the shell at boot
};

AppSlots& slots() {
  static AppSlots s;
  return s;
}

}  // namespace

App* appByIndex(uint8_t index) {
  switch (index) {
    case 0: return &slots().clock;
    case 1: return &slots().game;
    case 2: return &slots().settings;
    case 3: return &slots().soundTest;
    case 4: return &slots().gamesHub;
    case 5: return &slots().timer;
    case 6: return &slots().website;
    default: return nullptr;
  }
}

uint8_t appCount() { return 7; }

}  // namespace os
