# Gyroscope (MPU6050 / GY-521) Integration — Era OS 0.7.0

Optional tilt navigation for Era OS via a MPU6050 (GY-521 breakout)
sharing the display I2C bus. Introduced in 0.7.0 on top of the Era OS
0.6.5 checkpoint. **The gyro is strictly optional hardware**: every
boot probes the bus and continues touch-only when the sensor is
absent, mis-wired, or failing.

## 1. Hardware and wiring

| Signal | GY-521 pin | Owner board (ESP32-C3 Super Mini) |
| --- | --- | --- |
| VCC | VCC | 3V3 (do **not** use 5V; the bus is not 5 V tolerant) |
| GND | GND | GND |
| SDA | SDA | GPIO4 (shared with SH1106) |
| SCL | SCL | GPIO5 (shared with SH1106) |
| AD0 | AD0 | GND / open → I2C address **0x68** (tied high → 0x69, unsupported) |
| XCL / XDA | — | leave unconnected (aux bus unused) |

The MPU6050 and the SH1106 share the existing bus (`Wire` is started
at 400 kHz in `boot_report.cpp` before any HAL `begin()`). No extra
wiring beyond the four lines above; the touch pad (GPIO6) and buzzer
(GPIO7) are unaffected.

## 2. How it works

### Boot behavior (optional-hardware contract)

Boot step 6 (`boot_sequence.cpp`) constructs `hal::GyroInput` and calls
`begin()`:

1. ACK probe at the profile address (`gyroI2cAddr`, default 0x68) — a
   NACK (sensor absent) aborts silently.
2. `WHO_AM_I` (0x75) must read `0x68` — a real MPU-6050. Anything else
   (wrong wiring, different chip, AD0 high → 0x69 never ACKs at 0x68)
   aborts safely.
3. Register init per the datasheet: wake with clock = PLL (X-gyro
   reference), all axes enabled, DLPF 44 Hz, sample rate 100 Hz,
   ±250 dps gyro / ±2 g accel full scale.
4. Data-ready signaling enabled: `INT_ENABLE.DATA_RDY_EN = 1` (the INT
   pin is not wired — only the `INT_STATUS` register flag is polled).
5. Gyro bias calibration: **50 distinct data-ready frames** (~500 ms at
   100 Hz) while the boot screen is up. Per-axis mean becomes the bias;
   a per-axis standard-deviation gate rejects a device that was being
   moved (bias falls back to 0 — the engine still works via the
   absolute accel angle). The deadline (`gate.calTimeoutMs`, 1.5 s)
   rejects a sensor that cannot deliver 50 genuinely-fresh frames —
   init fails instead of calibrating on duplicate data.

Every failure path (absent sensor, wrong identity, bus error, init
timeout) returns `false` and the boot log prints
`[BOOT] input: gyro not present (optional)` — boot is never fatal.

**Startup navigation gate (0.7.0 startup fix).** The calibration above
measures ONLY gyro bias — never the device's orientation. The tilt
engine therefore starts ARMED and seeds its filter from whatever angle
the robot happens to be at while it is plugged in (lying on its side,
leaning, held in hand). Without a gate, a tilted-but-calm device fires
UP/DOWN within ~30 ms of the face appearing, and the HOME rule "any
gyro event opens the menu" opened the Function/Menu BY ITSELF right
after power-on (owner report: Era boots into the menu instead of the
Dasai Mochi face). The shell now treats boot exactly like a wake for
the gyro channel: `os::gateGyroForNav` also swallows gyro events for
`GYRO_BOOT_COOLDOWN_MS` (1000 ms, `os_constants.h`) after the boot
sequence completes (`shell.bootDoneAt`). The initialization tilt and
the power-on hand-off belong to startup alone; the engine still
latches behind the gate (one event per completed tilt — nothing is
queued for replay), touch is never gated, and deliberate tilt
navigation resumes unchanged after the window (the engine requires
neutral, |angle| < 12°, first anyway, so a device left lying tilted
stays silent until it is deliberately straightened and re-tilted).

### Sampling: the data-ready protocol (0.7.0 review fix)

The sensor delivers one new measurement every 10 ms (100 Hz), but the
shell loop runs at its own cadence — far faster while idle/sleeping,
slower while full frames render. Reading the registers on every loop
poll would feed the SAME stale frame to the tilt engine several times
(debounce advancing multiple steps per physical sample) and waste bus
time on duplicate reads.

The driver therefore polls the `INT_STATUS` (0x3A) register, rate-
limited to once per 4 ms: bit 0 (`DATA_RDY`) is set by the sensor
exactly when a NEW measurement is ready and clears when the register
is read. The 14-byte frame is read **only** after that flag was
observed, so:

- every accepted sample is a genuinely new 100 Hz measurement;
- calibration counts 50 distinct frames (never duplicates);
- the debounce counter advances exactly once per physical sample;
- I2C traffic stays bounded: one 1-byte status read per ≥4 ms plus at
  most one 14-byte frame read per new frame (≤100 per second).

Health handling: 5 consecutive bus failures auto-disable the sensor,
and a sensor that stops announcing frames for >250 ms (stall watchdog)
is auto-disabled too — both until the next boot, touch-only, non-fatal.
`poll()` never blocks; the only blocking I/O is at boot inside
`begin()`.

### Tilt pipeline (per accepted data-ready frame)

`era/src/hal/gyro_math.cpp` (pure, host-tested) implements:

1. **Angle**: absolute tilt in the mount plane — `atan2(accel Y, accel
   Z)` degrees (Y-Z plane default; `axisX` selects X-Z for 90°-rotated
   boards). Absolute = no drift; scale-invariant.
2. **Filtering**: EMA smoothing (α = 0.5) of the angle.
3. **Motion gate**: bias-corrected gyro magnitude > 45 °/s suppresses
   triggers and resets the debounce streak (picking the device up
   never navigates).
4. **Thresholds**: trigger at |angle| ≥ 22°, hysteresis re-arm below
   12°, and a 135° cap so a flipped/face-down device is ignored.
5. **Debounce**: 3 consecutive qualifying samples before an event.
6. **Rate limit**: ≥ 250 ms between events — one tilt gesture = one
   navigation step, matching the touch gesture semantics.

Events map to `InputEvent::UP` (top edge tilts toward the user /
menu.prev) and `InputEvent::DOWN` (tilts away / menu.next); `invert`
flips the mapping if a mount needs it. Tunables live in `GyroTune`
(`gyro_math.h`) as documented constants — no profile schema change.

### Input integration (unchanged contracts)

- HOME face: any validated gyro event opens the menu
  (`decideHomeAction`, `shell_nav.cpp`).
- MENU: UP = previous row, DOWN = next row (pure decision
  `decideMenuGyroAction`, `shell_nav.cpp`), TAP still steps, holds
  still select/back.
- APP — the ACTIVE app's own selectable list (0.7.0 list
  navigation): the shell asks the app's `acceptsGyroNav()` capability
  (`apps/app.h`) and routes the tilt through the app's normal
  `update()` path — one event stream per app, no per-app gyro code:
  - Games Hub SELECT screen: UP = previous game, DOWN = next game
    (silent, same one-row step as TAP). In-game screens report
    `acceptsGyroNav() == false`, so a tilt can never disturb a
    running game.
  - Settings: UP = previous item, DOWN = next item (selection ONLY —
    a tilt never adjusts a value; MEDIUM_HOLD still adjusts; a tilt
    while the About page is open closes it and moves the selection,
    the app's existing UP/DOWN semantics).
  - Timer SET screen: UP = previous preset, DOWN = next preset
    (`TimerModel::prevPreset`). RUNNING/PAUSED/DONE report false — a
    tilt can never disturb an active countdown or the alert.
  - Clock, Sound Test, Website and every other app: default false —
    they never receive gyro events.
  - While an app is active the root menu is never gyro-navigated
    (pure decision: `os::decideAppGyroAction`, host-tested); a tilt
    also cannot exit an app — LONG_HOLD still exits, exactly as
    before.
  - **Same-cycle event priority (0.7.0)**: the executor polls the
    touch and gyro HALs once per loop, so a release-classified touch
    gesture (TAP / MEDIUM_HOLD / LONG_HOLD) and a tilt can land in the
    SAME polling cycle. Because every list screen treats TAP and DOWN
    as the same action, delivering both meant two navigation actions
    in one cycle (DOWN + TAP moved two rows; UP + TAP netted zero;
    DOWN + MEDIUM_HOLD launched the newly highlighted entry). The
    shared routing layer now resolves the conflict deterministically —
    pure decision `os::gateGyroForAppCycle` (`shell_nav.cpp`,
    host-tested): the TOUCH gesture wins the cycle and the tilt is
    consumed, exactly the priority the MENU else-if chain and the HOME
    decision already apply. PRESS (the instant contact event — no
    app-list action) and NONE (an animation tick) never block a tilt,
    matching the MENU screen. The gate is stateless per cycle:
    gyro-only and touch-only cycles are byte-identical to the
    pre-gate behavior, and events arriving in consecutive cycles each
    act normally.
- Power manager: a gyro event wakes from soft sleep exactly like a
  touch event (only validated events reach it).
- **Wake policy (0.7.0 review fix)**: the tilt gesture that wakes the
  device is consumed by the power manager ALONE — the same event never
  reaches navigation (root menu OR app list), so waking cannot
  immediately open the menu or move a list. After a wake, gyro events
  are ignored by navigation for
  `GYRO_WAKE_COOLDOWN_MS` (500 ms, `os_constants.h`; touch is
  unaffected), and the tilt engine's hysteresis independently requires
  the device to return to neutral (|angle| < 12°) before it can fire
  again. Normal HOME-to-MENU opening, MENU UP/DOWN stepping and app
  list navigation resume unchanged right after (pure decision:
  `os::gateGyroForNav`, host-tested).
- **Boot policy (0.7.0 startup fix)**: the SAME gate covers POWER-ON
  (`GYRO_BOOT_COOLDOWN_MS` = 1000 ms after the face appears — see
  "Boot behavior" above). Power-on can never open the Function/Menu
  by itself: Era boots into the Dasai Mochi face and stays there until
  the deliberate 600 ms long press or a deliberate post-window tilt.
  The wake and boot windows compose (a wake during the boot window is
  covered by both); deliberate navigation resumes after both expire.
- One tilt = one row: the engine's hysteresis (fire at 22°, re-arm
  only below 12°), 3-sample debounce and 250 ms rate limit yield
  exactly one event per completed tilt gesture, and the shell delivers
  at most one gyro event per poll — a gesture can never skip several
  list entries.
- I2C robustness: 5 consecutive failed bus transactions auto-disable
  the sensor (`ready()==false`) until the next boot — hot-unplug safe;
  a hung sensor is caught by the data-ready stall watchdog.

## 3. Configuration (hardware profiles)

Profiles are JSON (`config/profiles/*.json`), compiled into
`hardware_profiles_gen.h` by `scripts/generate_config_headers.py`:

```json
"gyro": { "present": true, "driver": "mpu6050", "i2cAddress": "0x68" }
```

- `c3-super-mini-sh1106` and `c3-super-mini-sh1106-passive-buzzer`
  (owner boards): gyro **enabled**.
- All other profiles ship gyro **disabled** (enable = JSON edit +
  rebuild, never an OS change).

## 4. Resource cost

Measured with PlatformIO (esp32-c3-devkitm-1, 4 MB, `min_spiffs`
partitions), checkpoint vs this branch:

| Target | RAM | Flash (delta) |
| --- | --- | --- |
| c3-super-mini-sh1106-passive-buzzer | 43,508 B (13.3%) | 1,484,263 B (75.5%), **+4,656 B** vs checkpoint |
| c3-super-mini-sh1106 | 43,508 B (13.3%) | 1,484,119 B (75.5%) |
| c3-ssd1306 (control) | 43,508 B (13.3%) | 1,483,919 B (75.5%) |

Static RAM +8 B vs the checkpoint (the wake-tracking state in
main.cpp); the `GyroInput` object (including the sampling gate) stays
heap-allocated at boot (~+100 B heap). No new libraries were added —
the driver is register-level over the existing `Wire`.

## 5. Testing status (read before flashing)

**Done (host-verified):**
- 18,060,975 host assertions pass, 0 failures, including the
  `tests/host/test_gyro.cpp` suite: calibration mean/variance gate,
  angle math, X-Z plane option, debounce, hysteresis, rate limit,
  motion gate, bias subtraction, orientation/invert mapping, flipped-
  device suppression, EMA noise rejection — plus the 0.7.0 review
  suites: data-ready protocol simulations (fast loop = every frame
  accepted exactly once; slow loop = at most one frame per poll,
  duplicates structurally impossible), debounce advancing only on
  distinct fresh samples, 50-unique-frame calibration over the
  protocol, mid-calibration sensor death → deadline timeout, bus-
  error auto-disable strikes, stall watchdog, and the wake narrative
  (one wake gesture = one event, held tilt stays latched, neutral
  re-arm, fresh gesture fires).
- `tests/host/test_gyro_nav.cpp` — the list-navigation routing suite
  (191 assertions): root-menu UP/DOWN steps and wrap; Games Hub
  select-list UP/DOWN (select screen only, in-game never, tilt never
  launches); Settings list UP/DOWN (selection only, never adjusts,
  About-page semantics); Timer SET presets UP/DOWN (RUNNING/PAUSED/
  DONE reject tilts); touch-regression pins (menu/hub/settings/timer
  TAP & hold paths unchanged); no-duplicate events (engine: one
  sustained tilt = exactly one event, rate-limit trim window,
  neutral re-arm; routing: one event = one row); wake-policy
  integration (wake + cooldown tilts reach neither the root menu nor
  any app list; a wake cycle returns the shell to the home face);
  no root-menu navigation while an app list is active and vice versa;
  non-list apps never accept gyro nav. Same-cycle priority (§9-§11):
  the pure `gateGyroForAppCycle` table (touch gesture × tilt
  combinations); combined touch+gyro cycles through the full routing
  path for all three list screens (DOWN+TAP = one row, UP+TAP = the
  tap's one step, DOWN+MEDIUM_HOLD launches the pre-tilt selection
  unmoved, LONG_HOLD+tilt exits without movement, PRESS+tilt still
  navigates); consecutive-cycle sequences (no suppression leak, no
  replay); wake gesture followed by navigation (touch acts in the
  wake cycle, both channels navigate after the cooldown).
- `tests/host/test_shell_nav.cpp` gyro integration block + wake
  policy: gyro events open the menu only when `ready()`; the wake-poll
  event and the cooldown window are swallowed; after the cooldown
  HOME-to-MENU and MENU UP/DOWN pass unchanged; touch wake/navigation
  paths are byte-identical; a failed sensor leaves every touch path
  untouched.
- `tests/host/test_startup_nav.cpp` — the startup navigation suite
  (77 assertions): the pure boot-window gate table (window swallow,
  exact edge, NONE pass-through, wake precedence, never-woken device);
  power ON -> Face (boot state + stays); the tilted-at-boot
  reproduction (engine fires its initialization tilt, the gate eats
  it, the face never leaves, no replay while the tilt persists);
  Face + short touch = reaction only; Face + LONG PRESS = menu at
  exactly the 600 ms threshold (works inside the window too — touch
  is never gated); menu -> universal back -> Face; gyro movement
  during startup (carried through the window = motion gate, released
  tilted inside the window = swallowed + latched, tilt persisting
  past the window = silent); normal navigation after the window
  (HOME tilt opens the menu, MENU tilt steps rows, hub tilt steps the
  selection — wrap verified); touch-noise-at-boot structural
  regression (noise ended pre-poll is invisible; persistent contact
  is the deliberate gesture; sub-threshold glitch = TAP reaction,
  never navigation); wake-during-boot-window composition.
- `tests/host/test_profiles.cpp`: gyro profile wiring assertions.
- Firmware compiles for the owner targets + control target (table
  above); CI builds all 10 targets on push.

**NOT done (requires physical hardware):**
- No physical MPU6050/GY-521 was connected during this work. The tilt
  thresholds (22°/12°), rate limit (250 ms), motion gate (45 °/s) and
  the default Y-Z mount orientation are engineering defaults chosen
  from the register map and gesture model — they are marked
  HARDWARE-PENDING and may need a one-time tune on the real device.
- Physical checks still open: WHO_AM_I on the actual module, shared-bus
  behavior with the SH1106 at 400 kHz, real-tilt event feel, upside-
  down/left-right orientation sanity, sleep-wake via tilt.
- If left/right feel inverted on hardware, set `"invert": true` via
  `GyroTune` (one constant), or `axisX` if the board is mounted
  rotated; both are compile-time options in `gyro_math.h`.

## 6. Troubleshooting

| Symptom | Likely cause / fix |
| --- | --- |
| `[BOOT] input: gyro not present (optional)` | Sensor absent, mis-wired, or AD0 high (0x69). Check 3V3/GND/SDA4/SCL5 and AD0→GND. |
| Boot log shows not present although wired | Another device owns 0x68, or pull-ups missing (GY-521 has onboard 2.2 kΩ). |
| Gyro events fire while picking the device up | Raise/lower `motionDps` in `GyroTune`. |
| One tilt scrolls several rows | Raise `rateLimitMs` (default 250). |
| Nothing happens at 30° tilt | Lower `triggerDeg` (default 22) — physical tuning knob. |
