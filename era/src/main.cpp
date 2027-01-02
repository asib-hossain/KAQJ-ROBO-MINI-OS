// ============================================================
// main.cpp — M1 OS shell: input routing, rendering, main loop
//
// Boots via runShellBoot() (os_core/boot_sequence.cpp), then runs the
// screen state machine. Brand-facing strings come exclusively from the
// identity modules; the shell contains no brand literals.
//
// Gesture contract (TTP223 on GPIO6):
//   HOME  PRESS   = contact pulse — 0.6.3: starts the ONE random mood
//                   reaction for this contact (the face IS the Dasai
//                   Mochi pack; reactions start at contact start so
//                   they never depend on the release classification)
//   HOME  TAP     = reaction fallback for contacts that had no PRESS
//                   (toggle-latch TTP223 / consumed press); the
//                   per-contact gate dedups so ONE contact = ONE
//                   reaction — SILENT (no buzzer on the face)
//   HOME  long contact (>= TOUCH_LONG_MS, before the menu hold) =
//                   part of the same one-reaction-per-contact policy
//   HOME  HOLD    = open menu (silent; classic: fires once at 600 ms
//                   while still holding, with a live hold-progress bar)
//   MENU  TAP         = next menu item (wraps; silent)
//   MENU  MEDIUM_HOLD = select/open highlighted item (short confirm
//                   tone; release-classified 600-1200 ms, hold bar)
//   MENU  over-held LONG_HOLD (1200 ms..TOUCH_MENU_BACK_MS) = ALSO
//                   select (0.6.5: the regression fix — 0.6.4 sent
//                   this band to the home face, so the natural
//                   "hold ~1-2 s and release" select made every app
//                   unreachable)
//   MENU  LONG_HOLD   = back to the home face (release >= the
//                   TOUCH_MENU_BACK_MS = 2000 ms threshold; the
//                   universal back gesture completes the ladder
//                   APP->MENU->FACE with increasing hold depths)
//   APP  (pattern mode: release-classified gestures)
//   APP   TAP         = app action (app-defined)
//   APP   MEDIUM_HOLD = app secondary action (settings: adjust the
//                       selected option; games: pattern input B)
//   APP   LONG_HOLD   = return to the menu (universal back gesture;
//                       apps that consume all gestures handle their
//                       own LONG_HOLD, e.g. game inputs / hub exit)
//   PRESS everywhere = instant contact event (wake-from-sleep, game
//                       false starts)
//   GYRO UP/DOWN (0.7.0) = list navigation for the ACTIVE screen:
//                       root menu rows while the menu is open; inside
//                       an app, the app's OWN selectable list (games
//                       hub select screen, settings list, timer preset
//                       screen) when App::acceptsGyroNav() reports it
//                       active — delivered through the same app
//                       update() path as touch. Games (in-game) and
//                       non-list apps never receive gyro events, and
//                       a tilt can never leak into root-menu
//                       navigation while an app is active. Same-cycle
//                       priority (0.7.0): a tilt landing in the same
//                       poll as a release-classified touch gesture is
//                       consumed — the touch gesture wins (os::
//                       gateGyroForAppCycle), exactly one navigation
//                       action per polling cycle. Boot policy (0.7.0
//                       startup fix): for GYRO_BOOT_COOLDOWN_MS after
//                       the face appears the gyro channel is gated
//                       exactly like the wake channel — the tilt the
//                       engine fires from the boot-time orientation
//                       (the robot is still being handled/settled at
//                       power-on) is consumed by startup alone, so
//                       Era always boots into and STAYS on the Dasai
//                       Mochi face until the deliberate touch menu
//                       hold or a deliberate post-window tilt.
//   GYRO ROTATION (0.7.2 / Fix 6) = the Dizzy Mood gesture. A SECOND,
//                       SEPARATE pure classifier (hal/gyro_dizzy,
//                       fed beside the tilt engine on the same fresh
//                       100 Hz frames) detects a SUSTAINED VIGOROUS
//                       rotation / head-turning shake (rate well above
//                       the nav motion gate, dwell-debounced, settle-
//                       hysteresis released). A slow menu tilt can
//                       never fire it, and a vigorous shake is
//                       motion-gated out of the tilt engine — the two
//                       channels never confuse each other. On the
//                       home face (awake, pack on, outside the boot
//                       window, os::decideDizzyMoodAction priority
//                       decision) the confirmed gesture displays the
//                       dizzy face (the pack's "glitch" expression —
//                       no dedicated dizzy asset exists; nothing
//                       invented/overwritten) with its own rotating-
//                       style Grrr for as long as the dizzy condition
//                       lasts; sleep, navigation away from HOME or a
//                       lost sensor END it immediately (priority:
//                       startup/sleep > navigation > Dizzy > normal
//                       mood sound); when movement stops and the
//                       robot settles, the previous/default mood
//                       returns and its own sound behavior resumes.
//
// One gesture, one action (0.3.1): every screen transition arms the
// GestureGate, which swallows the remainder of the entering press
// (including its pattern-mode release classification). This is the fix
// for the owner-reported bug where the menu gesture that opened the
// games hub leaked a MEDIUM_HOLD into the hub and instantly launched
// the first game. Input HALs are still polled exactly once per loop
// here; PowerManager and the router both consume the same event.
// 0.7.0: the same contract now also covers the gyro+touch same-cycle
// conflict on app lists (touch wins, the tilt is consumed that cycle).
// ============================================================
#include <Arduino.h>

#include "apps/app_registry.h"
#include "facepack/dasai_mochi.h"
#include "facepack/eye_follow.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/gesture_gate.h"
#include "os_core/os_constants.h"
#include "os_core/shell_nav.h"
#include "net/era_web.h"
#include "os_core/shell.h"
#include "ui/main_menu.h"

using namespace shell_rt;

namespace {

// 0.3.1 navigation state (shell-level, not part of Shell so the struct
// stays serialisable for the boot report).
// 0.6.3: ui::TouchMoodPicker and the long-touch "curious reaction" are
// GONE with the original Era face engine. One face path remains: the
// Dasai Mochi mood engine (one random reaction per physical contact).
os::GestureGate gate;             // one gesture, one navigation action

// 0.7.0 gyro wake policy: the tilt gesture that wakes the device is
// consumed by the power manager ALONE. These track the most recent
// wake so handleInput receives gyro events only after the wake
// gesture is spent and the GYRO_WAKE_COOLDOWN_MS re-arm window has
// passed (pure decision: os::gateGyroForNav, host-tested). Touch
// events are never gated here — the wake touch path is untouched.
// 0.7.0 startup fix: the SAME gate also covers power-on — boot age
// (now - shell.bootDoneAt, set before the first loop iteration) is
// passed as the gate's boot window, so the initialization tilt the
// engine fires from the boot-time orientation can never open the
// Function/Menu by itself right after the face appears.
uint32_t gyroWakeAtMs = 0;
bool gyroHasWake = false;

// ---------------- Phase 1A: cosmetic gyro eye-follow ----------------
// The PURE facepack::EyeFollow mapper turns the roll angle of the
// gyro driver's read-only last-sample copy into a ±2 pixel HOME-face
// offset. Completely separate from gyro navigation: it shares zero
// state with the tilt engine, emits no events (a pixel offset is its
// only output) and never touches thresholds/debounce/cooldowns. The
// eligibility gate implements the Phase 1A freeze contract — the
// mapper is reset (offset 0) whenever the face is not the HOME face
// of an awake device with a healthy gyro and an enabled, non-dizzy
// pack: sleeping, menu/apps, dizzy override, gyro unavailable.
// (The pack-error latch freezes the offset on the render side —
// facepack::draw() paints the error pattern instead.) Runs once per
// loop, before render, so the offset lands on the same frame.
facepack::EyeFollow g_eyeFollow;
void serviceEyeFollow(uint32_t now) {
  const bool eligible = shell.screen == Screen::HOME &&
                        shell.power->state() != os::PowerState::SLEEPING &&
                        shell.gyro != nullptr && shell.gyro->ready() &&
                        facepack::active() && !facepack::dizzyActive();
  if (!eligible) {
    g_eyeFollow.reset();
    facepack::setEyeOffsetPx(0);
    return;
  }
  hal::GyroSample s;
  if (shell.gyro->lastSample(&s)) {
    // The roll plane (ax, az) is complementary to the navigation
    // plane (ay, az): a left/right lean moves ax while the nav angle
    // stays near neutral, so the cosmetic channel cannot shadow the
    // nav channel. Sign confirmation is HARDWARE-PENDING — the
    // one-line correction is EyeFollowTune::invert.
    g_eyeFollow.update(s.ax, s.az, now);
  }
  facepack::setEyeOffsetPx(g_eyeFollow.offsetPx());
}

// ---------------- Games Hub Gyro Game: read-only tilt feed ----------------
// The Gyro Game steers with the SAME raw accel frames the gyro driver
// already read for navigation: the shell copies the driver's
// lastSample() into the active games hub once per loop (a pure CPU
// copy — no new I2C traffic, no additional sensor polling, no second
// driver). Completely separate from gyro navigation, mirroring the
// Phase 1A eye-follow pattern:
//   - the game consumes the feed only while its own screen is
//     running; the hub reports acceptsGyroNav() == false on every
//     in-game screen, so a tilt can NEVER navigate the menu or the
//     select list during gameplay, and the pure GyroGameLogic module
//     emits no events at all (state changes are its only output —
//     no synthetic gyro navigation events);
//   - startup cooldown, wake policy, calibration, thresholds and
//     Dizzy detection are untouched.
// Runs once per loop, after input routing and before render, so the
// newest steering sample lands on the same frame the game drew.
void serviceGamesHubTilt() {
  if (shell.screen != Screen::APP || shell.activeApp != 4) return;
  if (shell.gamesHubApp == nullptr) return;
  if (shell.gyro == nullptr || !shell.gyro->ready()) return;
  hal::GyroSample s;
  if (shell.gyro->lastSample(&s)) {
    shell.gamesHubApp->feedTilt(s.ax, s.ay, s.az);
  }
}

// ---------------- audio feedback (non-blocking) ----------------
// Short beeps ride startTone() + tick(); never block the loop and go
// silent automatically when the tone window ends. Missing audio is a
// no-op (non-fatal by design).
// 0.3.1 sound policy: the home face and menu NAVIGATION are silent;
// tones play only for meaningful events (app/game selection, timer
// events, game cues, wake chirps). The buzzer is idle-silent by design
// (duty 0 between tones).
void selectFeedbackBeep() {
  if (shell.audio != nullptr && shell.audio->present()) {
    shell.audio->startTone(os::AUDIO_SELECT_BEEP_HZ,
                           os::AUDIO_SELECT_BEEP_MS, millis());
  }
}

void wakeChirp(uint32_t hz, uint32_t ms) {
  if (shell.audio != nullptr && shell.audio->present()) {
    shell.audio->startTone(hz, ms, millis());
  }
}

// ---------------- hold progress overlay ----------------
// Non-blocking 2 px bar along the top edge showing hold progress.
// markFrac < 0 = no threshold notch.
void drawHoldBar(Adafruit_GFX& gfx, uint8_t width, float frac,
                 float markFrac) {
  if (frac <= 0) return;
  if (frac > 1) frac = 1;
  const int fill = (int)(width * frac);
  if (fill > 0) gfx.fillRect(0, 0, (uint16_t)fill, 2, 1);
  if (markFrac >= 0 && markFrac <= 1) {
    const int mx = (int)(width * markFrac);
    if (mx > 0 && mx < width) {
      gfx.fillRect(mx, 0, 1, 2, (fill > mx) ? 0 : 1);
    }
  }
}

// ---------------- app helpers ----------------
void openApp(uint8_t index, uint32_t now) {
  shell.activeApp = index;
  os::App* app = os::appByIndex(index);
  if (app) app->begin();
  if (index == 2) shell.settingsApp->setSettings(shell.settings);
  shell.screen = Screen::APP;
  (void)now;
}

// ---------------- input routing ----------------
// 0.6.5: the screen decisions come from the PURE os_core/shell_nav
// module (host-tested by tests/host/test_shell_nav.cpp — the layer
// 0.6.4 never covered); this executor maps each decision to exactly
// the same statements the 0.6.4 branches ran.
void handleInput(uint32_t now, hal::InputEvent ev, hal::InputEvent gyroEv) {
  if (shell.power->state() == os::PowerState::SLEEPING) return;

  // GestureGate: swallow the remainder of a press that already caused
  // a mid-press screen transition (must run every poll; disarms after
  // swallowing the entering press's release classification, or when
  // the touch goes fully idle). A brand-new press is never blocked.
  if (gate.blocked(shell.touch != nullptr && shell.touch->pressed(),
                   ev != hal::InputEvent::NONE)) {
    return;
  }

  // Any touch or serial activity defers background website syncs so
  // animations stay smooth (0.6.3: there is no Era-face idle clock
  // left to notify — the mood engine arms its own clock on events).
  web::noteUserActivity(now);

  if (shell.screen == Screen::HOME) {
    // Home face: PRESS = start this contact's ONE random mood reaction
    // (reaction at contact start — never depends on the release
    // classification, works for momentary AND toggle-latch TTP223);
    // TAP = reaction fallback for contacts whose PRESS was consumed
    // (the gate dedups: one contact = one reaction); HOLD = menu.
    // All SILENT — the face reacts visually, the buzzer stays quiet on
    // the home screen. Decisions: pure os_core/shell_nav.
    switch (os::decideHomeAction(ev, shell.gyro->ready(), gyroEv)) {
      case os::NavAction::HOME_REACT_PRESS:
        shell.packTouchGate.onContactStart();
        facepack::onTouch(now);
        shell.packTouchGate.markReacted();
        break;
      case os::NavAction::HOME_REACT_TAP:
        // 0.6.3: this contact may already have reacted at PRESS time
        // (or mid-press for a deliberate long contact) — the release TAP
        // must not fire a second random expression.
        if (shell.packTouchGate.shouldReact()) {
          facepack::onTouch(now);
          shell.packTouchGate.markReacted();
        }
        break;
      case os::NavAction::OPEN_MENU:
        shell.menu.reset();
        shell.screen = Screen::MENU;  // silent: opening the menu is nav
        break;
      default:
        break;
    }
    return;
  }

  if (shell.screen == Screen::MENU) {
    // 0.6.5 menu language (release-classified): TAP = next row,
    // MEDIUM_HOLD = select, an over-held LONG_HOLD below the back
    // threshold = ALSO select (0.6.5 regression fix — 0.6.4 sent
    // that whole band to the home face and apps were unreachable),
    // LONG_HOLD >= TOUCH_MENU_BACK_MS = back to the home face.
    // Decisions live in the pure, host-tested os_core/shell_nav
    // module; the executor below runs the same statements 0.6.4 ran.
    const os::NavAction action = os::decideMenuAction(
        ev, shell.touch != nullptr ? shell.touch->lastGestureMs() : 0);
    if (action == os::NavAction::MENU_NEXT) {
      shell.menu.next();  // silent: navigating the list is not an event
    } else if (action == os::NavAction::MENU_SELECT) {
      // Opening an app is a meaningful selection: short confirm tone.
      selectFeedbackBeep();
      openApp(os::menuAppSlot(shell.menu.current()), now);
    } else if (action == os::NavAction::MENU_BACK_FACE) {
      // Universal back gesture (deliberate long hold): leave the menu
      // for the home face. Silent — navigation, not an event.
      enterHome(now);
    } else if (shell.gyro->ready()) {
      // Root-menu tilt row navigation (0.7.0 behavior — same UP/DOWN
      // mapping, now the pure host-tested decideMenuGyroAction):
      // silent list navigation, no touch action this poll wins first.
      const os::NavAction gyroAction = os::decideMenuGyroAction(gyroEv);
      if (gyroAction == os::NavAction::MENU_PREV) {
        shell.menu.prev();
      } else if (gyroAction == os::NavAction::MENU_NEXT) {
        shell.menu.next();
      }
    }
    return;
  }

  // APP screen (pattern mode). LONG_HOLD returns to the menu unless
  // the app consumes the whole gesture language (games hub). The app
  // may also request a menu return via exitRequested(). Both routes
  // are silent: leaving an app is navigation, not an event.
  os::App* app = os::appByIndex(shell.activeApp);
  if (app == nullptr) {
    shell.screen = Screen::MENU;
    return;
  }
  if (os::decideAppAction(ev, app->consumesAllGestures()) ==
      os::NavAction::APP_TO_MENU) {
    shell.screen = Screen::MENU;
    return;
  }
  // 0.7.0 gyro list navigation: route the tilt into the ACTIVE app's
  // own selectable list (games hub select screen, settings list,
  // timer preset screen) through the SAME update() path touch events
  // take — apps keep one event stream, so there is no per-app gyro
  // code. decideAppGyroAction delivers ONLY when the app reports an
  // active list (App::acceptsGyroNav): in-game screens and non-list
  // apps never see gyro events, and a tilt can never leak into the
  // root menu while an app is active. The wake policy upstream
  // (gateGyroForNav) has already spent the wake gesture, and the tilt
  // engine's hysteresis + rate limit yield exactly one event per
  // completed tilt — one gesture moves the list exactly one row.
  //
  // 0.7.0 same-cycle event priority (one gesture, one action): a tilt
  // landing in the SAME polling cycle as a release-classified touch
  // gesture would be a SECOND navigation action this cycle (every
  // list screen treats TAP and DOWN as the same action — two rows
  // moved, or a selection moved right before a launch). The touch
  // gesture wins, exactly as on the MENU screen (the else-if chain
  // runs the gyro row step only when the touch decision was NONE) and
  // on the HOME screen (every touch event is checked first). The gate
  // is transparent otherwise: gyro-only and touch-only cycles are
  // byte-identical to the pre-gate behavior (PRESS and NONE touch
  // events never block a tilt).
  const hal::InputEvent appGyroEv = os::gateGyroForAppCycle(ev, gyroEv);
  if (os::decideAppGyroAction(appGyroEv, app->acceptsGyroNav()) ==
      os::NavAction::APP_GYRO_EVENT) {
    app->update(now, appGyroEv);
  }
  app->update(now, ev);
  if (app->exitRequested()) {
    shell.screen = Screen::MENU;
    return;
  }
  if (shell.activeApp == 2 && shell.settingsApp->dirty()) {
    shell.store->save(shell.settingsApp->settings());
    shell.settings = shell.settingsApp->settings();
    applySettings(now);
    shell.settingsApp->setSettings(shell.settings);  // clear dirty flag
  }
}

// ---------------- Fix 6: Dizzy Mood service ----------------
// Runs once per loop iteration AFTER input routing (so a navigation
// transition made THIS cycle is already reflected in shell.screen —
// priority 2 over the dizzy mood) and BEFORE render (so the dizzy
// face starts on the same frame the gesture confirmed). Pure decision
// in os::decideDizzyMoodAction; the executor only applies its action.
void serviceDizzyMood(uint32_t now, bool woke) {
  const bool gyroReady = shell.gyro != nullptr && shell.gyro->ready();
  const hal::GyroDizzyEvent dizzyEv =
      gyroReady ? shell.gyro->takeDizzyEvent() : hal::GyroDizzyEvent::NONE;
  const os::DizzyMoodAction action = os::decideDizzyMoodAction(
      dizzyEv, facepack::dizzyActive(), woke,
      shell.power->state() == os::PowerState::SLEEPING,
      shell.screen == Screen::HOME, facepack::active(), gyroReady,
      now - shell.bootDoneAt);
  if (action == os::DizzyMoodAction::ENTER_DIZZY) {
    facepack::enterDizzy(now);
  } else if (action == os::DizzyMoodAction::EXIT_DIZZY) {
    facepack::exitDizzy(now);
  }
}

// ---------------- rendering ----------------
// Refresh the WebsiteApp snapshot from the web layer (copy-out only;
// cheap WiFi state reads, no radio traffic).
void refreshWebsiteSnapshot() {
  web::Status st;
  web::getStatus(&st);
  os::WebStatusSnapshot snap;
  snap.linkUp = st.linkUp;
  snprintf(snap.ssid, sizeof(snap.ssid), "%s", st.ssid);
  snprintf(snap.ip, sizeof(snap.ip), "%s", st.ip);
  snap.portalActive = st.portalActive;
  snprintf(snap.portalApName, sizeof(snap.portalApName), "%s",
           st.portalApName);
  snprintf(snap.portalIp, sizeof(snap.portalIp), "%s", st.portalIp);
  snap.paired = st.paired;
  snap.hasConfig = st.hasConfig;
  snap.appliedConfigVersion = st.appliedConfigVersion;
  snprintf(snap.syncState, sizeof(snap.syncState), "%s", st.syncState);
  snprintf(snap.lastError, sizeof(snap.lastError), "%s", st.lastError);
  snap.lastSyncAt = st.lastSyncAt;
  snap.nowMs = millis();
  shell.websiteApp->setSnapshot(snap);
}

void render(uint32_t now) {
  if (shell.headless) return;
  if (shell.power->state() == os::PowerState::SLEEPING) return;

  // Live hold-progress overlay (non-blocking): 0.6.5 the MENU fills
  // toward the TOUCH_MENU_BACK_MS back gesture with a notch at the
  // 600 ms select boundary; APP screens keep filling toward the
  // 1200 ms back gesture with the same notch. The HOME face screen
  // NEVER gets the overlay (the animation owns every pixel).
  bool contact = false;
  uint32_t contactStart = 0;
  if (shell.touch != nullptr && shell.touch->contactActive()) {
    contact = true;
    contactStart = shell.touch->contactStartMs();
  }

  switch (shell.screen) {
    case Screen::HOME: {
      // 0.6.3 SINGLE FACE ENGINE: the HOME face is the Dasai Mochi
      // animation — one renderer, one display owner. The facepack
      // paints the COMPLETE 128x64 frame (fillScreen + full-frame
      // bitmap) and NOTHING else lands on this screen: no hold bar,
      // no captions, no expression names, no debug text, no other
      // renderer. The old Era face engine no longer exists to fight
      // over the framebuffer.
      facepack::tick(now);
      facepack::draw(shell.display->gfx());
      shell.display->present();
      break;
    }
    case Screen::MENU:
      ui::drawMainMenu(shell.display->gfx(), hw::profile().displayWidth,
                       hw::profile().displayHeight, device::instance(),
                       shell.menu);
      if (contact) {
        // 0.6.5: fill toward the 2000 ms back gesture (the deliberate
        // menu exit), notch at the 600 ms select boundary.
        drawHoldBar(shell.display->gfx(),
                    hw::profile().displayWidth,
                    (float)(now - contactStart) /
                        (float)os::TOUCH_MENU_BACK_MS,
                    (float)os::TOUCH_HOLD_MS /
                        (float)os::TOUCH_MENU_BACK_MS);
      }
      shell.display->present();
      break;
    case Screen::APP: {
      os::App* app = os::appByIndex(shell.activeApp);
      if (app) {
        if (shell.activeApp == 6 && shell.websiteApp != nullptr) {
          refreshWebsiteSnapshot();
        }
        app->draw(shell.display->gfx());
        if (contact) {
          drawHoldBar(shell.display->gfx(),
                      hw::profile().displayWidth,
                      (float)(now - contactStart) /
                          (float)os::TOUCH_MEDIUM_MS,
                      (float)os::TOUCH_HOLD_MS /
                          (float)os::TOUCH_MEDIUM_MS);
        }
        shell.display->present();
      }
      break;
    }
  }
}

// ---------------- degraded headless heartbeat ----------------
void headlessHeartbeat(uint32_t now) {
  if (!shell.headless) return;
  if (now - shell.lastHeartbeat >= 2000) {  // 2 s heartbeat (verified path)
    shell.lastHeartbeat = now;
    Serial.println("[BOOT] heartbeat: headless mode, serial commands active");
  }
}

}  // namespace

void setup() { runShellBoot(); }

void loop() {
  const uint32_t now = millis();
  const Screen prevScreen = shell.screen;

  // App screens AND the menu (0.6.4) use the release-classified
  // gesture language (TAP / MEDIUM_HOLD=select / LONG_HOLD=back);
  // the home face keeps the classic tap/hold contract. Set before
  // polling.
  if (shell.touch != nullptr) {
    shell.touch->setPatternMode(shell.screen == Screen::APP ||
                                shell.screen == Screen::MENU);
  }

  // Serial first: bytes also count as activity for wake/idle logic.
  shell.cli.poll(now);
  shell.power->serialActivity = shell.cli.sawSerialActivity();
  shell.cli.clearActivity();

  // Website layer: applies pending remote configs in loop context and
  // runs the startup-face timer. Cheap, never blocks, never radios.
  web::service(now);
  if (shell.cli.sawSerialActivity()) web::noteUserActivity(now);

  // Poll every input HAL exactly once per loop; the same events feed
  // the power manager (wake/idle) and the screen router.
  const hal::InputEvent ev = shell.touch->poll(now);
  const hal::InputEvent gyroEv =
      shell.gyro->ready() ? shell.gyro->poll(now) : hal::InputEvent::NONE;

  const bool woke = shell.power->tick(now, ev, gyroEv);
  if (woke) {
    enterHome(now);
    gyroWakeAtMs = now;  // starts the gyro nav cooldown (0.7.0 wake policy)
    gyroHasWake = true;
    // Wake feedback (buzzer behavior preserved): sudden touch = short
    // startled chirp; serial / other wake = gentle chirp. 0.6.3: the
    // face itself is the Dasai Mochi animation — there is no Era-face
    // startle/sleepy wake sequence to run anymore.
    if (shell.power->wakeCause() == os::WakeCause::WAKE_INPUT) {
      wakeChirp(os::AUDIO_WAKE_CHIRP_HZ, os::AUDIO_WAKE_CHIRP_MS);
    } else {
      wakeChirp(os::AUDIO_WAKE_SOFT_HZ, os::AUDIO_WAKE_SOFT_MS);
    }
  }

  // CLI screen requests: face commands make the face visible again.
  if (shell.cli.request() == os::CliRequest::GO_HOME) {
    if (shell.screen != Screen::HOME) enterHome(now);
    shell.cli.clearRequest();
  }

  // Audio housekeeping: finishes non-blocking beeps (duty 0 = silence).
  if (shell.audio != nullptr) shell.audio->tick(now);
  // 0.6.0: advances the Pet Mood System's sound schedule (the
  // non-blocking note schedule started by facepack mood events).
  // 0.7.0/0.7.1/0.7.2 emotion-sound policy: the mood sound follows the
  // DISPLAYED emotion — only the assigned moods sound, and (0.7.2
  // Fix 6) each of them CONTINUOUSLY repeats its own low-band Grrr
  // phrase while its face stays displayed (never per frame; the
  // cycle interval always exceeds the burst), the dizzy mood sounds
  // its rotating-style Grrr while the gyro override is active, touch
  // itself never plays anything, and every other emotion stays
  // silent. Non-mood audio (menu confirm, wake, boot, games, timer)
  // is untouched.
  serviceMoodSound(now);

  // ---- 0.3.1 long-touch reaction (home face only) ----
  // 0.6.3: a contact held toward the menu threshold is still a valid
  // touch for the mood system, but the per-contact gate keeps the
  // one-touch-one-reaction contract exact: a contact that already
  // reacted at PRESS time never fires a second reaction here.
  {
    const bool homeContact =
        shell.screen == Screen::HOME &&
        shell.power->state() != os::PowerState::SLEEPING &&
        shell.touch != nullptr && shell.touch->contactActive();
    if (homeContact &&
        now - shell.touch->contactStartMs() >= os::TOUCH_LONG_MS &&
        shell.packTouchGate.shouldReact()) {
      facepack::onTouch(now);
      shell.packTouchGate.markReacted();
    }
  }

  // 0.7.0 wake policy: the gyro event that woke the device (and any
  // tilt event inside the short post-wake cooldown) is consumed by
  // the power manager alone and never reaches navigation; the touch
  // event passes unchanged. See os::gateGyroForNav (host-tested).
  // 0.7.0 startup fix: the same gate's BOOT window (bootAgeMs, from
  // shell.bootDoneAt — set at the end of runShellBoot(), before the
  // first loop iteration) swallows the tilt the engine fires from the
  // boot-time orientation, so a tilted-but-calm power-on cannot open
  // the Function/Menu by itself; deliberate tilt navigation resumes
  // unchanged after the window (touch is never gated).
  const uint32_t gyroWakeAge = gyroHasWake ? now - gyroWakeAtMs : UINT32_MAX;
  const uint32_t bootAgeMs = now - shell.bootDoneAt;
  handleInput(now, ev,
              os::gateGyroForNav(gyroEv, woke, gyroWakeAge, bootAgeMs));

  // ---- Fix 6: gyroscope Dizzy Mood (priority-aware, see above) ----
  serviceDizzyMood(now, woke);

  // ---- Phase 1A: cosmetic gyro eye-follow (HOME face only) ----
  // After input routing + the dizzy service (so THIS cycle's screen
  // transitions and dizzy state are already reflected in the
  // eligibility gate) and before render (the offset lands on the
  // same frame). Read-only gyro plumbing; no navigation interaction.
  serviceEyeFollow(now);

  // ---- Games Hub update: Gyro Game read-only tilt feed ----
  // Same ordering contract as the eye-follow service: after input
  // routing (a TAP that STARTED the game this cycle is already
  // reflected) and before render (the steering sample lands on the
  // frame the game draws). Read-only copy of the driver's last
  // sample; consumes nothing, emits nothing, touches no navigation.
  serviceGamesHubTilt();

  // ---- 0.3.1 one gesture, one action ----
  // A screen transition that happens MID-PRESS (classic HOLD into an
  // app, menu open, wake re-entry) arms the GestureGate: the entering
  // press's release — re-classified in pattern language — is swallowed
  // so exactly one navigation action happens per physical gesture.
  // Transitions caused by release-classified events (the press already
  // ended) never arm, so the next gesture works immediately.
  if (shell.screen != prevScreen && shell.touch != nullptr &&
      shell.touch->pressed()) {
    gate.arm();
  }

  render(now);
  headlessHeartbeat(now);
}
