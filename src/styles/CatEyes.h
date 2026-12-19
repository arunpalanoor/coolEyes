// CatEyes.h - glowing slanted eyes looking out of the dark.
#pragma once
#include "../cool/Style.h"

namespace cool {

class CatEyes : public Style {
 public:
  void draw(Canvas &canvas, const FaceState &face) const override;
  bool usesTime() const override { return false; }
};

}  // namespace cool

extern const cool::CatEyes catEyes;
