# Hardware Testing Checklist — Passive Buzzer (Era OS 0.6.4)

Everything below **requires the physical robot**; none of it can be proven
by host tests or compilation. Software verification already shows the
firmware now drives GPIO7 with a 50 %-duty (symmetric) square wave at the
tone frequency and returns the pin to duty 0 (constant LOW) after every
sound — but only your ears/scope can confirm sound on your wiring.

**Firmware:** `c3-super-mini-sh1106-passive-buzzer` build, version **0.6.4**.

## 0. Wiring sanity (30 seconds, power off)

- [ ] Buzzer **+** lead → GPIO7 (through the ~100 Ω series resistor per
      `PASSIVE-BUZZER-WIRING.md`; the resistor is optional for ≥50 Ω coil
      buzzers but recommended)
- [ ] Buzzer **−** lead → GND of the board (common ground)
- [ ] Buzzer is **passive** (no internal oscillator). A sealed unit that
      beeps one fixed pitch from DC is an *active* buzzer — it will not pass
      step 4 and cannot play melodies.
- [ ] OLED still on GPIO4/5 (I2C 0x3C), TTP223 still on GPIO6 — nothing else
      moved.

## 1. Flash + boot log (serial 115200)

- [ ] Flash `firmware.factory.bin` @ `0x0000` (or `firmware.bin` @ `0x10000`).
- [ ] Boot log shows BOTH lines:
      `[BOOT] audio: pwm ready on GPIO7 (volume 100%, duty 512/1024)`
      `[BOOT] audio: volume 100% (duty 512/1024)`
      → proves LEDC attached on GPIO7 and the full symmetric drive is set.
      If you see `audio: init-failed` or `duty 0/1024`, stop and report —
      that is a firmware/profile problem, not wiring.
- [ ] If the second line shows a lower volume (e.g. `volume 50%`), a saved
      NVS volume from an older build is winning: run `volume 100` once and
      re-check.

## 2. Safe-start check

- [ ] Serial: `volume 0` then `beep 1000` → **must be completely silent**
      (proves the wiring is safe and idle-silence works).
- [ ] Serial: `volume 100` then `beep 1000` → a clean 400 ms 1 kHz beep.

## 3. Frequency sweep (the "plays different frequencies reliably" check)

- [ ] `beep 523`, `beep 1047`, `beep 1568`, `beep 2093`, `beep 2700` — pitch
      must step audibly every time; `beep 2700` should be the LOUDEST
      (typical passive-buzzer resonance 2–4 kHz).
- [ ] After every beep the buzzer is silent — no hangover hum, no continuous
      tone. Any continuous buzz = power off and report (the firmware never
      holds duty ≠ 0 at idle).

## 4. On-device sound event paths

- [ ] **Boot beep:** one short ~1 kHz confirmation beep ~1 s after power-up.
- [ ] **Touch feedback:** tap anywhere on the face → menu opens (HOLD) —
      navigation is silent by design; enter Sound Test and tap: the 5-note
      melody (C5–G5–C6–E6–G6) plays with `note n/5` on screen.
- [ ] **Menu select:** MEDIUM_HOLD (press ~0.7 s and release) on a menu row →
      short 1600 Hz confirm beep + the app opens.
- [ ] **Timer alerts:** set a 1-minute timer → alarm melody sounds, then
      stops; the device is silent afterwards.
- [ ] **Games:** play Reaction/Tap — hit/miss cues sound short and clean.
- [ ] **Sound Test screen** shows `audio: buzzer` (not `audio: none`).

## 5. Regression checks (same session)

- [ ] Face animates at boot (Default expression), tap on the face gives
      exactly ONE random reaction per contact, back to Default afterwards.
- [ ] Menu shows exactly 6 rows: Clock, Games, Timer, Sound Test, Settings,
      Website — **no "Face" and no "Faces" row**.
- [ ] LONG_HOLD on the menu returns to the face.
- [ ] Website: set an expression remotely (`facePack.index`) → face changes
      and survives reboot.
- [ ] Settings → Volume adjust + wrap works; value persists across reboot.

## 6. If it is still completely silent

1. Scope GPIO7 during `beep 1000`:
   - **Square wave present (3.3 V, 50 % duty)** → firmware proven good; the
     problem is hardware: buzzer polarity, broken buzzer, series resistor
     too large, bad ground, or wrong pin (GPIO7 = physical pin labeled 7 on
     the Super Mini, NOT G/7 on some silk variants).
   - **Flat line** → capture the serial boot log and report (firmware side).
2. Try the buzzer directly between GPIO7 and GND without the resistor
   (short leads only) — some low-coil buzzers need the extra current.
3. Confirm the buzzer type with a multimeter: an *active* buzzer beeps from
   a DC source; a passive one is silent on DC.
