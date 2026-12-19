// BotEyes.h - glowing robot eyes made of rounded rectangles.
#pragma once
#include "../cool/Style.h"

namespace cool {

// Neon colours that look good with BotEyes.
const Color kBotWhite = {236, 242, 255};
const Color kNeonCyan = {0, 232, 255};
const Color kNeonGreen = {64, 255, 128};
const Color kNeonOrange = {255, 148, 24};

class BotEyes : public Style {
 public:
  enum Look : uint8_t {
    OUTLINE,  // outlined eyes with a pupil that moves inside
    VISOR,    // solid eyes made of scanlines, behind a dim glass panel
  };
  constexpr explicit BotEyes(Color color = kBotWhite, Look look = OUTLINE)
      : color_(color), look_(look) {}
  void draw(Canvas &canvas, const FaceState &face) const override;
  bool usesTime() const override { return false; }

 private:
  Color color_;
  Look look_;
};

}  // namespace cool

extern const cool::BotEyes botEyes;   // white, OUTLINE
extern const cool::BotEyes botVisor;  // white, VISOR
