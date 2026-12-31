// ============================================================
// boot_sequence.cpp — boot steps 4-8: display HAL init (with
// graceful headless degradation), boot screen, input subsystem,
// NVS settings + the Dasai Mochi face engine start, home screen entry.
// Serial anchors match docs/BOOT-AND-SERIAL-CONTRACT.md §1.
// 0.6.3 SINGLE FACE ENGINE: Dasai Mochi is the only face renderer.
// The robot boots straight into the pack's Default expression; the
// original Era face engine no longer exists to initialize or fall
// back to.
// ============================================================
#include <Arduino.h>

#include <esp_random.h>

#include "apps/app_registry.h"
#include "apps/clock_app.h"
#include "apps/settings_app.h"
#include "hal/audio_hal.h"
#include "hal/gyro_input.h"
#include "hal/touch_input.h"
#include "hal/tune.h"
#include "facepack/dasai_mochi.h"
#include "os_config/device_identity.h"
#include "os_config/hardware_profile.h"
#include "os_core/os_constants.h"
#include "net/era_web.h"
#include "os_core/shell.h"
#include "ui/boot_screen.h"

using namespace shell_rt;

Shell shell_rt::shell;

namespace {

// 0.6.0 Era Pet Mood System plumbing (pack-on behavior only).
// Randomness: the ESP32 hardware RNG (no seed, no pattern); host tests
// inject deterministic scripted sources instead. ESP-only compile unit.
class EspMoodRng : public facepack::MoodRng {
 public:
  uint32_t next() override { return esp_random(); }
};
EspMoodRng g_espMoodRng;

// Mood sound effects: short one-shot note schedules through the
// existing non-blocking TuneSequencer + AudioOutput. Nothing here
// blocks; idle stays silent (duty 0 between/after notes). Missing or
// failed audio makes play() a no-op (non-fatal by design).
// 0.7.0/0.7.1 emotion-sound update: each note carries its own
// intensity level (duty-depth share) — soft whisper vs strong growl
// per the mood's pattern — scaled per tone WITHOUT touching the
// global volume setting, so menu-confirm, wake, game and timer
// sounds are untouched. cancel() drops the pending burst notes the
// moment the displayed emotion changes (the engine's sound cycle
// calls it, also when switching between two sounding moods) — no
// growl tail can linger into another emotion. The note currently
// sounding still ends at its own <= ms window (duty 0 afterwards, or
// is replaced by the next burst's first tone): one finite note, not
// a sequence, and never a cut into the single shared AudioOutput
// while another surface may be using it.
class MoodTunePlayer : public facepack::MoodSoundHook {
 public:
  void bind(hal::AudioOutput* audio) { audio_ = audio; }

  void play(facepack::MoodSound s, uint32_t now) override {
    (void)now;
    if (audio_ == nullptr || !audio_->present()) return;
    uint8_t count = 0;
    const facepack::MoodNote* notes = facepack::moodSoundTune(s, &count);
    if (notes == nullptr || count == 0 ||
        count > facepack::MOOD_SOUND_MAX_NOTES) {
      return;
    }
    for (uint8_t i = 0; i < count; i++) {
      notes_[i].hz = notes[i].hz;
      notes_[i].ms = notes[i].ms;
      notes_[i].level = notes[i].level;
    }
    seq_.play(notes_, count);  // member array: valid until finished
  }

  // 0.7.0: the engine cancels pending repetitions the tick the
  // displayed emotion changes. Stopping the sequencer means no further
  // burst note is scheduled; the in-flight note finishes alone.
  void cancel(uint32_t now) override {
    (void)now;
    seq_.stop();
  }

  // Advance the schedule from the main loop (never blocks).
  void tick(uint32_t now) {
    if (audio_ != nullptr && audio_->present()) seq_.tick(now, *audio_);
  }

 private:
  hal::AudioOutput* audio_ = nullptr;
  hal::TuneSequencer seq_;
  hal::TuneNote notes_[facepack::MOOD_SOUND_MAX_NOTES];
};
MoodTunePlayer g_moodTune;

}  // namespace

void shell_rt::serviceMoodSound(uint32_t now) { g_moodTune.tick(now); }

void shell_rt::enterHome(uint32_t now) {
  shell.screen = Screen::HOME;
  // 0.6.3: nothing to restart — the Dasai Mochi mood engine owns the
  // resting-face / reaction lifecycle and keeps running continuously.
  (void)now;
}

// Website-layer configuration application (loop context). Only fields
// the firmware truly supports exist in EraRemoteConfig by construction:
// theme id (mono invert) and contrast are live; the face section now
// carries ONLY the Dasai Mochi selection (0.6.3 — the legacy face.
// auto-emotion fields are accepted but can no longer select anything:
// the original Era face engine was removed from the firmware).
void shell_rt::applyWebConfig(const net::EraRemoteConfig& cfg, uint32_t now) {
  shell.theme = ui::resolveTheme(cfg.theme);
  if (shell.display != nullptr) shell.display->setInvert(shell.theme->invert);
  // Contrast flows through the OS settings store so the local Settings
  // app stays the single control surface (last writer wins).
  shell.settings.contrast = cfg.contrast;
  // ---- face pack (optional field) ----
  // The pack IS the face engine; cfg.facePack.enabled (the old
  // "original face" selector) is intentionally ignored — there is no
  // second engine to select anymore. A present facePack.expression is
  // validated on-device already (parse rejects unknown expressions).
  // Configs saved before 0.5.0 (no facePack object) leave the local
  // selection untouched.
  if (cfg.facePackSet) {
    shell.settings.facePackIndex = cfg.facePack.index;
  }
  if (shell.store != nullptr) shell.store->save(shell.settings);
  applySettings(now);
}

void shell_rt::applySettings(uint32_t now) {
  if (shell.display) shell.display->setContrast(shell.settings.contrast);
  // Fail-safe selection clamp: a corrupted NVS index must never
  // disable the ONLY face engine — out-of-range values fall back to
  // the Default expression (index 0).
  if (shell.settings.facePackIndex >= facepack::DASAI_EXPRESSION_COUNT) {
    shell.settings.facePackIndex = 0;
  }
  // ---- 0.6.3 Dasai Mochi face pack: the ONLY face engine ----
  // Always configured on 128x64 panels regardless of any stored
  // enable flag (the old "original face" selection is not
  // representable anymore). The artwork is fixed 128x64: headless
  // (no display) stays headless — there is no renderer to fall back
  // to, and the mood engine simply idles until a panel exists.
  const bool packPanelOk = shell.display != nullptr &&
                           hw::profile().displayWidth == 128 &&
                           hw::profile().displayHeight == 64;
  facepack::configure(packPanelOk, shell.settings.facePackIndex, now);
  if (shell.power) shell.power->applySettings(shell.settings);
  if (shell.audio) shell.audio->setVolume(shell.settings.volume);
  if (shell.gamesHubApp) {
    shell.gamesHubApp->setGameSounds(shell.settings.gameSounds);
  }
  (void)now;
}

void shell_rt::bootSteps4to8() {
  const device::DeviceIdentity& identity = device::instance();
  const hw::HardwareProfile& profile = hw::profile();
  char buf[96];

  // ---- 4. display HAL (degrade to headless on failure) ----
  bootLogStep(4, "display init");
  shell.display = hal::createDisplayHal();
  if (shell.display && shell.display->begin()) {
    snprintf(buf, sizeof(buf), "[BOOT] display ready: %s",  // anchor
             shell.display->info());
    bootLog(buf);
  } else {
    delete shell.display;
    shell.display = nullptr;
  }
  shell.headless = (shell.display == nullptr);
  if (shell.headless) bootLog("display init failed");  // degraded anchor

  // ---- 5. boot screen (text splash + subtle reveal animation) ----
  bootLogStep(5, "boot screen");
  if (!shell.headless) {
    shell.theme = ui::resolveTheme(identity.brand->homeScreenTheme);
    if (shell.theme->invert) shell.display->setInvert(true);
    shell.display->setContrast(0xCF);
    // Subtle startup animation: the small brand line is visible from
    // the first frame, the large model name wipes in, then an
    // underline grows. Stepped over the same total dwell as before.
    const uint32_t stepMs = os::BOOT_SCREEN_MS / os::BOOT_ANIM_STEPS;
    for (uint32_t s = 0; s < os::BOOT_ANIM_STEPS; s++) {
      ui::drawBootScreen(shell.display->gfx(), profile.displayWidth,
                         profile.displayHeight,
                         (float)(s + 1) / (float)os::BOOT_ANIM_STEPS);
      shell.display->present();
      delay(stepMs);
    }
    snprintf(buf, sizeof(buf), "[BOOT] boot screen: %s (%s theme)",
             identity.brand->bootScreenText, shell.theme->id);
    bootLog(buf);
  } else {
    bootLog("[BOOT] boot screen skipped (headless)");
  }

  // ---- 6. input subsystem (touch + optional gyro probe) ----
  bootLogStep(6, "input");
  shell.touch = new hal::TouchInput(profile);
  shell.gyro = new hal::GyroInput(profile);
  const bool touchOk = shell.touch->begin();
  if (profile.touch == hw::TouchType::NONE || profile.touchPin < 0) {
    bootLog("[BOOT] input: touch none");
  } else {
    snprintf(buf, sizeof(buf), "[BOOT] input: touch %s on GPIO%d (%s)",
             touchOk ? "ready" : "init-failed", (int)profile.touchPin,
             profile.pinStatus);
    bootLog(buf);
  }
  const bool gyroOk = shell.gyro->begin();
  snprintf(buf, sizeof(buf), "[BOOT] input: gyro %s (%s)",
           gyroOk ? "ready" : "not present (optional)", profile.gyroDriver);
  bootLog(buf);

  // ---- 6. audio output (optional hardware; never boot-fatal) ----
  // PWM output drives the analog input of an external amplifier
  // (PAM8403); NONE profiles and init failures just log and continue.
  shell.audio = new hal::AudioOutput(profile);
  if (profile.audio == hw::AudioOutputType::NONE) {
    bootLog("[BOOT] audio: none (profile)");
  } else if (shell.audio->begin()) {
    // 0.6.4: the log also shows the effective duty depth at this
    // volume (of 1024) so a silent-buzzer hardware test can be
    // diagnosed from the serial log alone.
    snprintf(buf, sizeof(buf),
             "[BOOT] audio: pwm ready on GPIO%d (volume %u%%, duty %u/1024)",
             (int)profile.audioPin, (unsigned)shell.audio->volume(),
             (unsigned)hal::pwmDutyFor(profile, shell.audio->volume()));
    bootLog(buf);
  } else {
    bootLog("[BOOT] audio: init-failed (continuing without audio)");  // degraded anchor
  }
  // 0.6.0 Pet Mood System: hardware RNG + one-shot sound effects, wired
  // before the first facepack::configure() (applySettings below).
  facepack::setMoodRng(&g_espMoodRng);
  g_moodTune.bind(shell.audio);
  facepack::setMoodSoundHook(&g_moodTune);

  // ---- 7. settings (NVS) + Dasai Mochi face engine start ----
  bootLogStep(7, "settings + face engine");
  shell.store = os::createPlatformSettingsStore();
  // First boot: no saved settings exist yet -> defaults are initialized
  // (and written to NVS where possible). NEVER fatal, never blocks.
  if (shell.store->load(&shell.settings)) {
    bootLog("[BOOT] settings: restored from nvs");
  } else {
    bootLog("[BOOT] settings: first boot, defaults initialized");
  }

  shell.clockApp = static_cast<os::ClockApp*>(os::appByIndex(0));
  shell.settingsApp = static_cast<os::SettingsApp*>(os::appByIndex(2));
  shell.soundTestApp = static_cast<os::SoundTestApp*>(os::appByIndex(3));
  shell.gamesHubApp = static_cast<os::GamesHubApp*>(os::appByIndex(4));
  shell.timerApp = static_cast<os::TimerApp*>(os::appByIndex(5));
  shell.websiteApp = static_cast<os::WebsiteApp*>(os::appByIndex(6));
  if (shell.websiteApp != nullptr) shell.websiteApp->setActions(web::appActions());
  if (shell.soundTestApp != nullptr) shell.soundTestApp->bindAudio(shell.audio);
  if (shell.gamesHubApp != nullptr) shell.gamesHubApp->bindAudio(shell.audio);
  if (shell.timerApp != nullptr) shell.timerApp->bindAudio(shell.audio);
  for (uint8_t i = 0; i < os::appCount(); i++) {
    os::App* app = os::appByIndex(i);
    if (app) app->begin();
  }

  // Soft clock: seeded from build time; serial `time_set` corrects it.
  shell.clockApp->clock().begin(
      os::ClockModel::buildTimeToEpoch(__DATE__, __TIME__), millis());

  shell.power = new os::PowerManager(shell.display, shell.touch, shell.gyro);
  shell.power->begin(shell.settings, millis());

  // 0.6.3 SINGLE FACE ENGINE: no ui::FaceEngine to bind or start.
  // applySettings() below configures the Dasai Mochi pack on 128x64
  // panels — the mood engine begins on the resting Default expression
  // and the player starts its clip from frame 0 immediately.
  applySettings(millis());
  // 0.6.4 additive anchor: the volume that will ACTUALLY sound (the
  // step-6 line shows the profile default; a restored NVS volume wins
  // from here on) + its effective duty depth, so a silent-buzzer
  // hardware test is diagnosable from the serial log alone.
  if (shell.audio != nullptr && shell.audio->present()) {
    snprintf(buf, sizeof(buf), "[BOOT] audio: volume %u%% (duty %u/1024)",
             (unsigned)shell.audio->volume(),
             (unsigned)hal::pwmDutyFor(profile, shell.audio->volume()));
    bootLog(buf);
  }
  if (facepack::active()) {
    snprintf(buf, sizeof(buf),
             "[BOOT] face engine: dasai-mochi (Default: %s)",
             facepack::DASAI_EXPRESSION_NAMES[facepack::expressionIndex()]);
  } else {
    snprintf(buf, sizeof(buf), "%s",
             "[BOOT] face engine: dasai-mochi (headless: no panel)");
  }
  bootLog(buf);

  // ---- website connection layer (0.4.0): identity, Wi-Fi, sync ----
  // Applies the persisted website configuration (theme/contrast/face
  // pack selection), then starts the background task. 0.6.3: there is
  // no separate startup-face dwell — the pack's Default expression IS
  // the startup face.
  web::begin();
  shell.cli.setWifiHook([](Stream* serial) {
    web::cliReport(
        [](const char* line, void* ctx) {
          static_cast<Stream*>(ctx)->println(line);
        },
        serial);
  });
  // 0.6.2 face playback diagnostics (serial `face`): one snapshot of
  // the active face engine, current expression, animation id, frame
  // index, player state, display owner, temporary reaction state,
  // watchdog state and the last playback error.
  shell.cli.setFaceHook([](Stream* serial) {
    facepack::PackDiagnostics d;
    facepack::faceDiagnostics(&d, millis());
    char buf[80];
    // 0.6.3: the engine is always the Dasai Mochi pack; the display
    // owner is home-screen-dependent (menu/app own the screen there).
    const char* owner = shell.screen != shell_rt::Screen::HOME
                            ? "menu/app"
                            : "dasai-mochi-pack";
    snprintf(buf, sizeof(buf), "engine: dasai-mochi (single engine)");
    serial->println(buf);
    snprintf(buf, sizeof(buf), "display-owner: %s (screen: %s)", owner,
             shell.screen == shell_rt::Screen::HOME
                 ? "home"
                 : (shell.screen == shell_rt::Screen::MENU ? "menu" : "app"));
    serial->println(buf);
    if (d.enabled) {
      snprintf(buf, sizeof(buf),
               "expression: %s (%u/25)",
               facepack::DASAI_EXPRESSION_NAMES[facepack::currentExpression()],
               (unsigned)facepack::currentExpression());
      serial->println(buf);
      snprintf(buf, sizeof(buf),
               "player: %s anim-id: %d frame: %u/%u @%ums",
               d.playerRunning ? "running" : "stopped",
               d.animId >= facepack::DASAI_EXPRESSION_COUNT
                   ? -1
                   : (int)d.animId,
               (unsigned)d.frameIndex, (unsigned)d.frameCount,
               (unsigned)d.frameMs);
      serial->println(buf);
      static const char* kTransients[] = {"none", "touch-reaction",
                                          "auto-peek", "serial-preview"};
      static const char* kPhases[] = {"calm", "bored", "angry"};
      snprintf(buf, sizeof(buf), "mood: phase=%s transient=%s",
               kPhases[d.moodPhase % 3], kTransients[d.moodTransient % 4]);
      serial->println(buf);
      snprintf(buf, sizeof(buf),
               "transient-end-in: %ums watchdog: %s (cap-in %ums)",
               (unsigned)d.transientRemainMs,
               d.watchdogArmed ? "armed" : "idle",
               (unsigned)d.watchdogRemainMs);
      serial->println(buf);
    } else {
      serial->println("expression: n/a (headless: no panel)");
      serial->println("player: stopped");
    }
    static const char* kErrors[] = {"none", "start-failed", "decode-failed",
                                    "error-latch"};
    snprintf(buf, sizeof(buf),
             "recovery: failed-starts=%u recoveries=%u watchdog-rescues=%u",
             (unsigned)d.failedStarts, (unsigned)d.recoveries,
             (unsigned)d.watchdogRecoveries);
    serial->println(buf);
    snprintf(buf, sizeof(buf), "error-latch: %s last-error: %s",
             d.errorLatch ? "YES" : "no", kErrors[d.lastError & 3]);
    serial->println(buf);
    snprintf(buf, sizeof(buf), "touch-contacts: %u",
             (unsigned)shell.packTouchGate.contactSeq());
    serial->println(buf);
  });
  bootLog("[BOOT] website layer ready (offline-first)");

  // ---- 8. home screen ----
  bootLogStep(8, "home screen");
  if (!shell.headless) enterHome(millis());
  bootLog("[BOOT] home screen ready");

  // Boot-confirmation beep: only on profiles whose PWM audio initialized;
  // harmless (silent pin) when no amplifier is connected.
  if (shell.audio != nullptr && shell.audio->present()) {
    shell.audio->tone(os::AUDIO_BOOT_BEEP_HZ, os::AUDIO_BOOT_BEEP_MS);
  }

  // Serial CLI wiring (0.6.3: no FaceEngine pointer — the face
  // commands reach the pack through the facepack glue directly).
  shell.cli.begin(&Serial, shell.store, &shell.settings, shell.display,
                  shell.clockApp, shell.audio);
  shell.bootDoneAt = millis();
}

void shell_rt::runShellBoot() {
  bootSteps1to3();
  bootSteps4to8();
}
