# Passive Buzzer Wiring — `c3-super-mini-sh1106-passive-buzzer`

How to wire a **passive buzzer** to the ESP32-C3 Super Mini for the
`c3-super-mini-sh1106-passive-buzzer` hardware profile. The buzzer replaces the
PAM8403 amplifier + speaker on the same audio pin; the OLED (I2C), face UI,
menu, clock and touch behavior are unchanged.

**Status: SOFTWARE-VERIFIED ONLY.** Config validation, host unit tests and the
ESP32-C3 cross-build pass. The buzzer path itself has **not** been physically
tested yet — do the first power-up with the volume low and read the safety
notes below.

---

## 1. What you need

| Item | Notes |
|---|---|
| ESP32-C3 Super Mini | as already used by the OS profiles |
| SH1106 OLED 1.3" 128×64, I2C 0x3C | SDA GPIO4, SCL GPIO5 (unchanged) |
| TTP223 touch module | OUT to GPIO6 (unchanged) |
| **Passive buzzer** (3–5 V type) | must be **passive** — see §4 |
| 100 Ω resistor (± anything from 47 Ω to 220 Ω) | series current limiter, see §5 |
| Breadboard / jumper wires | short leads preferred |

## 2. Wiring

A passive buzzer has only two pins and needs **no supply pin** — the GPIO
itself provides the audio signal. The firmware drives GPIO7 with a LEDC
square wave at the tone frequency; the buzzer diaphragm follows it.

```
ESP32-C3 Super Mini            Passive buzzer
GPIO7  ----[R1 100R]----------- (+)  positive / longer lead
                               (-)  negative / shorter lead
GND    ------------------------ (-)  (same pin as above)
```

- **Positive lead** → GPIO7, ideally through the 100 Ω series resistor R1.
- **Negative lead** → GND of the ESP32-C3 board (any GND pin; common ground is
  mandatory because the signal reference is the GPIO).
- Polarity matters for magnetic buzzers (sound quality/loudness); a piezo
  transducer is polarity-symmetric but still mark and keep consistent wiring.
- Keep leads short (< 10 cm). A long GPIO lead is an antenna — it works, but
  can pick up noise and can radiate.
- **Nothing else changes**: OLED stays on GPIO4/5 (I2C 0x3C), touch stays on
  GPIO6, and the PAM8403 module and speaker are removed entirely for this
  profile.

## 3. Pin usage summary (this profile)

| Signal | GPIO | Direction |
|---|---|---|
| OLED I2C SDA | GPIO4 | I2C data |
| OLED I2C SCL | GPIO5 | I2C clock |
| TTP223 OUT | GPIO6 | input (active high) |
| **Passive buzzer +** | **GPIO7** | LEDC PWM output (tone frequency) |
| Buzzer − | GND | return path |

GPIO7 idles **LOW (LEDC duty 0)** whenever no tone is playing — the buzzer is
completely silent at idle and draws no audio current between beeps.

## 4. Compatible buzzer requirements

- **Must be a passive buzzer** (piezo transducer or magnetic transducer
  *without* internal oscillator). The firmware supplies the frequency; a
  passive unit reproduces the melodies and the pitch sweep in Sound Test.
- **Do not use an active buzzer** (the sealed units with a built-in oscillator
  that beep at one fixed pitch from DC). It cannot play the test sequence and
  sounds wrong; it may also draw more current than a passive unit. If you only
  hear one fixed tone regardless of `beep <hz>`, you have an active buzzer.
- Rated voltage 3–5 V. Driven from a 3.3 V GPIO it will be quieter than at 5 V.
- Coil resistance ≥ 50 Ω recommended (most small magnetic buzzers are
  12–50 Ω — with low-coil types the 100 Ω series resistor is **not
  optional**). Piezo types draw very little current and are always safe.
- Frequency response: typical magnetic passive buzzers are audible roughly
  100 Hz–10 kHz and loudest at their mechanical resonance (usually 2–4 kHz).
  The Sound Test notes (523–1568 Hz) are clearly distinguishable but quieter
  than a resonance-frequency beep; `beep 2700` is a good "maximum loudness"
  sanity check on most units.

## 5. Electrical limits and safety notes

- ESP32-C3 GPIOs tolerate **3.3 V only**. Never connect the buzzer between
  GPIO7 and 5 V — that would push 5 V into the GPIO. Power the board from
  USB as usual; the buzzer needs no external rail.
- ESP32-C3 GPIO absolute maximum current is ~40 mA (recommended less). R1 =
  100 Ω limits the peak current to roughly 3.3 V / (100 Ω + coil). Firmware
  adds a second layer of protection: the **duty ceiling**.
- The profile sets `audio.maxDutyPercent = 50` (0.6.4): even at `volume 100`
  the LEDC duty never exceeds 50 % of full scale — the symmetric square wave,
  the maximum single-ended drive — so average current into the buzzer is
  bounded (duty × peak current). The ceiling is configurable in
  `config/profiles/c3-super-mini-sh1106-passive-buzzer.json`
  (`audio.maxDutyPercent`, valid range 1–50; `volume` scales below it).
- 0.6.4 drive fix: the old build started each tone at only ~20 % duty depth
  (40 % ceiling × 50 % default volume) — a quarter of the symmetric wave's
  energy, played off the buzzer's resonance: effectively silent on hardware.
  Tones now start with the Core 3.x canonical `ledcWriteTone()` (50 %
  symmetric drive) and the volume applies a duty-depth correction. The
  profile's default volume is 100 (full symmetric drive); `volume <0-100>`
  scales down from there and persists in NVS.
- Idle is guaranteed silent: the HAL writes duty 0 whenever no tone runs, and
  boot, touch, menu and app code all use short self-expiring beeps
  (40–400 ms) that stop automatically. A *continuous* buzz is a fault
  symptom, not a feature — power off if you see one.
- Piezo buzzers are capacitive (no DC path); magnetic buzzers are a coil. The
  capped square wave keeps the coil's DC component small, but do not leave a
  hot-smelling or unusually loud buzzer powered.
- Audio failures are non-fatal: if LEDC init ever fails, the OS logs
  `[BOOT] audio: init-failed (continuing without audio)` and boots without
  sound. Silence never blocks boot.

## 6. Flashing

- Application only: flash **`firmware.bin`** at offset **`0x10000`**
  (verified from this build: bootloader `0x0000`, partitions `0x8000`,
  boot_app0 `0xe000`, app `0x10000`).
- Or flash the convenience **`firmware.factory.bin`** at offset `0x0000`
  (all four images merged).
- Use esptool or the flasher you already use for the other profiles:

```
esptool.py --chip esp32c3 --port /dev/ttyUSB0 --baud 921600 \
  write_flash 0x10000 firmware.bin
```

## 7. How to test the buzzer

### 7.1 Serial commands (115200 baud, USB serial)

```
help            -> lists commands incl. "Audio: beep <hz>, volume <0-100>"
volume 50       -> sets duty-scaling volume (0-100, persists in NVS)
beep 1000       -> 400 ms tone at 1 kHz (blocking beep command)
beep 2700       -> loudest tone on most passive buzzers (resonance check)
volume 100      -> maximum: full 50 % symmetric drive (0.6.4 default)
volume 0        -> complete silence — good first test!
```

Suggested first power-up sequence: `volume 0` → `beep 1000` (must be silent;
proves wiring is safe) → `volume 30` → `beep 1000` → `volume 100` →
`beep 2700`. 0.6.4 boots at volume 100 — a device that already saved a lower
volume keeps it; raise it with `volume 100` (serial) or Settings → Volume.

### 7.2 On-device

1. **Boot beep** — one short ~1 kHz / 80 ms confirmation beep ~a second after
   power-up (only on profiles whose audio initialized).
2. **Touch feedback** — every tap gives a 40 ms 1200 Hz beep; a hold/confirm
   gives a 70 ms 1600 Hz beep. Short and clean; never continuous.
3. **Sound Test** — hold to open the menu, tap to reach "Sound Test", hold to
   select. Tap the screen once: it plays a 5-note ascending sequence
   **C5–G5–C6–E6–G6** (523 / 784 / 1047 / 1319 / 1568 Hz, 120–160 ms each,
   40 ms silent gaps ≈ 0.8 s total) with `note n/5` shown while it runs.
   Each note should be clearly distinguishable from the previous one.
4. The Sound Test screen shows `audio: buzzer` on this profile,
   `audio: none` when audio failed to init.

### 7.3 What the results mean

| Observation | Meaning |
|---|---|
| Boot beep + all test tones audible | wiring + profile OK |
| Everything silent, `audio: buzzer` shown, boot log shows `duty 512/1024` at volume 100 | buzzer wiring/polarity issue, dead buzzer, or the series resistor is much larger than 100 Ω (firmware drives the pin regardless — scope GPIO7 to confirm the 50 % square wave) |
| `audio: none` on Sound Test | LEDC init failed — check serial boot log line `[BOOT] audio:` |
| One fixed pitch only | you wired an *active* buzzer, not a passive one |
| Loud at `beep 2700`, quiet at 523 Hz | normal for magnetic passive buzzers |
| Continuous buzz that never stops | fault — power off and report; firmware never holds duty ≠ 0 at idle |

## 8. Current limitations

- Software-verified only: the exact buzzer interaction has **not** been
  exercised on physical hardware in this round (no simulation either, per
  project policy). Treat §7 as the owner's acceptance test.
- Square-wave drive = bright, overtone-rich tone, not a pure sine; loudness
  is limited by 3.3 V drive and the duty ceiling.
- One tone at a time (single LEDC channel on GPIO7), mono.
- Below 50 % duty the waveform becomes asymmetric — that is the volume
  mechanism, it slightly changes timbre; it does not harm the buzzer.
- Volume setting persists in NVS; the amplifier-profile pot gain no longer
  exists, so `volume <0-100>` is the only loudness control.
