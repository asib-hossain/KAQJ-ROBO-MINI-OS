// ============================================================
// boot_screen.h — boot splash (text-only premium branding)
//
// Design (owner spec): the brand word in small letters at the
// top, the robot model name large below it. No robot logo, no robot
// icon, no mascot. Minimal, cute, polished. progress 0..1 drives the
// subtle startup reveal animation (wipe-in of the large model name and
// its underline); the small brand line is visible from the start.
// All text comes from the branding module — no literals here.
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

namespace ui {

// Draw one animation frame of the boot splash. progress 0.0 = blank
// (except the small brand line fading in at the very start), 1.0 =
// fully revealed. Returns immediately (no blocking); the caller steps
// progress and re-presents.
void drawBootScreen(Adafruit_GFX& gfx, uint8_t width, uint8_t height,
                    float progress);

}  // namespace ui
