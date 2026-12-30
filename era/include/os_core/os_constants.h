// ============================================================
// os_constants.h — OS-wide constants (brand-free)
// ============================================================
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace os {

// Firmware version — intentionally separate from any brand/model identity
// (future Robot Identity storage also stays separate from versioning).
// 0.6.0 = 0.5.0 Dasai Mochi face pack + Era Pet Mood System.
// 0.6.1 = 0.6.0 with the mood-chain/watchdog fixes (host-verified only).
// 0.6.2 = hardware-verified fixes for the two remaining field issues
//         (no text over the face; reliable playback).
// 0.6.3 = SINGLE FACE ENGINE: the original Era vector face engine and
//         all 14 of its expressions were REMOVED from the firmware.
//         Dasai Mochi is the only face engine and the boot face is the
//         pack's Default expression. The Faces app launches a selection
//         animation directly (no details/name-card screen). The legacy
//         serial emotion/action words map onto approved pack
//         expressions as bounded previews. One display owner, one
//         player, one registry, one random selector, one lifecycle.
// 0.6.4 = TWO TARGETED FIXES on 0.6.3 (nothing else changed):
//         (1) the two duplicate face menu entries ("Face" and
//         "Faces") are removed from navigation — the menu exits to
//         the home face with the universal LONG_HOLD back gesture,
//         the on-device selector app is gone and the resting
//         expression is selected via website/serial; (2) passive
//         buzzer audio: the old tone path (ledcChangeFrequency +
//         ledcWrite) left the pin at only ~20% duty depth on the
//         passive-buzzer profile (40% ceiling x 50% default volume)
//         — a quarter of the symmetric square wave's energy, played
//         off the buzzer's resonance: effectively silent on
//         hardware. Tones now start with the canonical Core 3.x
//         ledcWriteTone() (50% symmetric drive) and volume is a
//         duty-depth correction; the profile ceiling is 50% and the
//         profile default volume is 100 (also: settings defaults now
//         really take the profile's audio.volume, which the contract
//         always documented). Every sound event path (boot beep,
//         touch feedback, timer alerts, Sound Test) starts and stops
//         reliably and ends silent. See the 0.6.4 report.
// 0.6.5 = NAVIGATION REGRESSION FIX on 0.6.4 (nothing else changed):
//         the 0.6.4 menu gesture adjustment made every deliberate
//         app-open gesture land on the home face. Select moved from
//         the classic mid-press HOLD (fired at 600 ms while still
//         down, so the app opened while the finger was holding — the
//         gesture every earlier release trained) to a narrow release
//         window [600, 1200) ms, and EVERY menu release >= 1200 ms
//         (LONG_HOLD) was hard-wired to enterHome(). The natural
//         "hold ~1-2 s and release" select — invited by the 0.6.4
//         menu hold-bar that fills toward the 1200 ms mark —
//         classified as LONG_HOLD and returned to the Home Face;
//         Clock/Games/Timer/Sound Test/Settings/Website were all
//         unreachable. Fix: the menu select now absorbs the over-held
//         gesture (releases in [600, TOUCH_MENU_BACK_MS) all select)
//         and the back-to-face gesture is the DELIBERATE long hold
//         (>= TOUCH_MENU_BACK_MS = 2000 ms). APP screens keep the
//         exact 0.6.2/0.6.3 language (LONG_HOLD >= 1200 ms exits an
//         app; the games hub still consumes all gestures). The
//         routing is now a pure, host-tested module
//         (os_core/shell_nav) — the layer 0.6.4 never tested — with
//         the full navigation regression suite (menu launches, back
//         gestures, one-gesture-one-action, registry IDs). See the
//         0.6.5 report.
// 0.7.0 = OPTIONAL GYROSCOPE INPUT on 0.6.5 (touch navigation and
//         every other subsystem unchanged): a MPU6050 (GY-521)
//         accelerometer/gyro may be attached to the shared display
//         I2C bus as a SECOND, strictly optional input source —
//         tilt navigation. The provisional GyroInput stub is
//         replaced by a register-correct driver: WHO_AM_I identity
//         check, full init sequence, 14-byte burst read, and the
//         data-ready sampling protocol (a frame is read only after
//         the sensor's INT_STATUS.DATA_RDY flag, so every accepted
//         sample is a genuinely new 100 Hz measurement; calibration
//         collects 50 distinct fresh frames under an init deadline;
//         a stall watchdog and the 5-consecutive-bus-error rule
//         auto-disable a failing sensor). Decisions come from a
//         pure, host-tested tilt engine (hal/gyro_math): per-axis
//         bias + variance gate, atan2 tilt angle, EMA smoothing,
//         motion gate, 22 deg trigger / 12 deg release hysteresis,
//         3-consecutive-sample debounce, 250 ms rate limit,
//         UP/DOWN menu mapping. Gesture language mirrors touch:
//         HOME tilt opens the menu, MENU tilt = prev/next row, and
//         the tilt ALSO navigates the ACTIVE APP's own selectable
//         list (games hub select screen, settings list, timer preset
//         screen) through the shared App::acceptsGyroNav() routing —
//         games in-game and non-list apps never receive gyro events,
//         and a tilt can never leak into root-menu navigation while
//         an app list is active. Wake policy: the tilt that wakes
//         the device from soft sleep is consumed by the power
//         manager ALONE and never also navigates (500 ms nav
//         cooldown + the engine's fresh-neutral re-arm). Boot
//         policy (startup navigation fix): the same gate covers
//         POWER-ON — the initialization tilt fired while the robot
//         is still being handled/settled after the face appears
//         (GYRO_BOOT_COOLDOWN_MS = 1000 ms) never opens the menu
//         by itself, so Era always boots into the Dasai Mochi face
//         and stays there until the deliberate long press or a
//         deliberate post-window tilt. An absent,
//         mis-wired, or failing sensor never blocks boot — the OS
//         continues touch-only. The gyro is enabled in the two
//         Super Mini hardware profiles and disabled everywhere else
//         (enabling elsewhere = JSON edit + rebuild, never an OS
//         change). Host-tested only; physical tilt navigation is
//         HARDWARE-PENDING (see docs/GYRO-MPU6050.md).
constexpr const char* FIRMWARE_VERSION = "0.7.0";

// Frame cadence (~30 fps) inherited from the verified face engine tests.
constexpr uint32_t FRAME_MS = 33;

// Boot screen dwell time (includes the startup reveal animation).
constexpr uint32_t BOOT_SCREEN_MS = 1400;
constexpr uint32_t BOOT_ANIM_STEPS = 8;  // reveal steps inside the dwell

// Serial CLI line length limit.
constexpr size_t CLI_LINE_MAX = 64;

// Input semantics (single-touch + optional gyro):
constexpr uint32_t TOUCH_TAP_MS = 600;      // tap / hold boundary
constexpr uint32_t TOUCH_HOLD_MS = 600;     // classic hold-to-enter threshold
constexpr uint32_t TOUCH_MEDIUM_MS = 1200;  // medium / long hold boundary
// APP-screen gesture language (pattern mode; UNCHANGED since 0.6.2):
// TAP = action, MEDIUM_HOLD = secondary action (settings adjust, game
// symbol B), LONG_HOLD = back (universal app-screen exit).
// MENU gesture language (0.6.5 regression fix): TAP = next row,
// MEDIUM_HOLD = select, and — new — an over-held LONG_HOLD below the
// back threshold is ALSO a select (0.6.4 sent that whole band to the
// home face, making apps unreachable). The menu's back-to-face
// gesture is the deliberate long hold:
constexpr uint32_t TOUCH_MENU_BACK_MS = 2000;  // menu back-to-face hold

// Wake feedback chirps (buzzer behavior preserved in 0.6.3; the old
// Era-face startle/sleepy wake sequences are gone with that engine).
constexpr uint32_t AUDIO_WAKE_CHIRP_HZ = 2093;  // startled wake chirp
constexpr uint32_t AUDIO_WAKE_CHIRP_MS = 70;
constexpr uint32_t AUDIO_WAKE_SOFT_HZ = 784;    // gentle wake chirp
constexpr uint32_t AUDIO_WAKE_SOFT_MS = 60;

// Timer app (see apps/timer_model.h):
constexpr uint32_t TIMER_ALERT_MS = 3000;   // buzzer alert window

// Audio (profiles with PWM audio output; see hal/audio_hal.h):
constexpr uint32_t AUDIO_BOOT_BEEP_HZ = 1000;   // boot-confirmation beep
constexpr uint32_t AUDIO_BOOT_BEEP_MS = 80;
constexpr uint32_t AUDIO_CLI_BEEP_MS = 400;     // serial `beep <hz>` duration
constexpr uint32_t AUDIO_TOUCH_BEEP_HZ = 1200;  // touch feedback (nav tap)
constexpr uint32_t AUDIO_TOUCH_BEEP_MS = 40;
constexpr uint32_t AUDIO_SELECT_BEEP_HZ = 1600;  // selection/confirm beep
constexpr uint32_t AUDIO_SELECT_BEEP_MS = 70;

// Touch long-contact threshold: a HOME contact held at least this long
// (before the 600 ms menu hold opens) is a deliberate touch; with the
// per-contact gate it produces exactly one random reaction.
constexpr uint32_t TOUCH_LONG_MS = 350;

// 0.7.0 gyro wake policy: a tilt gesture that wakes the device from
// soft sleep is consumed by the power manager ALONE — the same event
// must never also navigate (waking straight into the menu was a
// review finding). After a wake, gyro events are ignored by
// NAVIGATION for this cooldown window (touch behavior is untouched);
// the tilt engine's hysteresis additionally requires the device to
// return to neutral before it can fire again, so the gesture that
// woke the device is fully spent before normal tilt navigation
// resumes. 500 ms > the 250 ms engine rate limit on purpose.
constexpr uint32_t GYRO_WAKE_COOLDOWN_MS = 500;

// 0.7.0 gyro boot policy (startup navigation fix): the same policy
// class as the wake cooldown, applied to POWER-ON. The boot-time
// orientation is whatever the robot happens to be at while it is
// plugged in (lying on its side, leaning, held in hand); the driver's
// calibration measures ONLY gyro bias — never orientation — so the
// tilt engine starts ARMED and seeds its filter from that boot-time
// tilt. Without a gate, a device tilted-but-calm at power-on fires
// UP/DOWN within ~30 ms of the face appearing and the HOME rule "any
// gyro event opens the menu" opens the Function/Menu BY ITSELF right
// after boot (owner report: Era powers on into the menu instead of
// the Dasai Mochi face). During this window after the face appears,
// gyro events are consumed by startup alone: the initialization tilt
// and the power-on hand-off (the robot is still being moved/released
// for a moment after the face shows) can never navigate. The window
// is 1000 ms — twice the wake cooldown, because at wake the device
// already lies still where it fell asleep, while at power-on it is
// still being handled; 1 s remains far below any deliberate
// post-boot navigation timing. Touch is NEVER gated here: the touch
// decoder starts sampling only when the main loop polls (all boot
// screen dwell and gyro calibration are long over), and the deliberate
// 600 ms long-press contract is untouched. While the window swallows
// the navigation copy of a tilt, the engine itself still latches
// (fire once per completed tilt), so no event is queued for replay;
// deliberate HOME tilt navigation resumes unchanged right after —
// the engine must first see neutral (|angle| < 12°) anyway, so a
// device left lying tilted stays silent until it is deliberately
// straightened and re-tilted.
constexpr uint32_t GYRO_BOOT_COOLDOWN_MS = 1000;

}  // namespace os
