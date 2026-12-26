// ============================================================
// game_app.h — "Jump" game application (renderer)
// ============================================================
#pragma once

#include <Adafruit_GFX.h>

#include "apps/app.h"
#include "apps/game_logic.h"

namespace os {

class GameApp : public App {
 public:
  GameApp() = default;
  const char* id() const override { return "game"; }
  const char* title() const override { return "Game"; }
  void begin() override;
  void update(uint32_t now, hal::InputEvent ev) override;
  void draw(Adafruit_GFX& gfx) override;

 private:
  GameLogic logic_;
  uint32_t lastTick_;
  uint32_t overSince_;
};

}  // namespace os
