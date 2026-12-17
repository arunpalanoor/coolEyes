// ShadowEyes.h - glowing slanted eyes looking out of the dark.
#pragma once
#include "../moody/Style.h"

namespace moody {

class ShadowEyes : public Style {
 public:
  void draw(Canvas &canvas, const FaceState &face) const override;
};

}  // namespace moody

extern const moody::ShadowEyes shadowEyes;
