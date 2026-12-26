# M1 Remaining Limitations (honest)

1. **No physical hardware validation.** All results are compile- and
   host-test-level. Physical bring-up (HW-0 inventory, HW-3 I2C scan, HW-8
   SH1106) is behind the separate Owner hardware gate, unchanged from the
   M2 plan.
2. **SH1106 is compile-verified only.** The driver is datasheet-derived
   (page addressing, +2 column offset, VCOMH 0x35); Wokwi has no SH1106
   part. `info()` keeps the `(unverified)` marker until a hardware PASS.
3. **S3 pin map is PROVISIONAL** (`SDA=GPIO8/SCL=GPIO9`, touch GPIO6).
   Promotion requires HW-0 + HW-3 evidence; the profile JSONs carry the
   marker and build/QEMU/Wokwi results never promote it.
4. **Runtime simulation not executed by the implementer.** Wokwi harness is
   provided; the Owner runs the command sweep / screenshot / degraded
   scenarios against the pre-registered anchors.
5. **Soft sleep only.** Deep-sleep (RTC/GPIO wake) is deferred until
   hardware evidence; wake sources are touch/gyro/serial.
6. **Gyro navigation is provisional.** Implemented against the MPU-6050
   register set, disabled by default in all profiles; thresholds need
   hardware calibration.
7. **Clock is soft (no RTC).** Drifts with `millis()`; corrected via serial
   `time_set`. NTP is deliberately out of scope (no internet dependency).
8. **Branding changes require one rebuild** (compile-time defaults; no NVS
   identity overrides yet - see `docs/REBRANDING-GUIDE.md`).
9. **Single-app flash layout.** OTA-ready partitions + OTA mechanism belong
   to the approved M2 plan and later milestones, not re-implemented here.
10. **Face geometry is shared across models.** Per-model face packs (a
    future "ERA" face) would extend the branding module the same way logos
    do; not needed for M1's single model.
