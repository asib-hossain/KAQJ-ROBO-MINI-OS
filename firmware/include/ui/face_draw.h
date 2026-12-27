// ============================================================
// face_draw.h — FaceEngine drawing primitives (internal interface)
//
// The verified renderer (test-005/006 lineage): rounded-rect eyes with
// lid/heart parameters, drawn into a 1-bit GFX surface. Definitions in
// face_engine_draw.cpp; FaceEngine delegates its draw phase here.
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include <stdint.h>

namespace ui {

void feDrawEyes(Adafruit_GFX* gfx, uint8_t width, uint8_t height,
                const float cur[9], float gx, float gy, float blinkFactor,
                float bob);

}  // namespace ui
