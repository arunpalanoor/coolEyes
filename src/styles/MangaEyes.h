// MangaEyes.h - big shiny anime eyes on a light background.
#pragma once
#include "../moody/Style.h"

namespace moody {

class MangaEyes : public Style {
 public:
  // Any iris colour; the gradient and outline are made from it.
  constexpr explicit MangaEyes(Color iris = {58, 132, 214}) : iris_(iris) {}
  void draw(Canvas &canvas, const FaceState &face) const override;

 private:
  Color iris_;
};

}  // namespace moody

extern const moody::MangaEyes mangaEyes;
