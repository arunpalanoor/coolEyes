#include "BotEyes.h"

#include <string.h>

const cool::BotEyes botEyes;
const cool::BotEyes botVisor(cool::kBotWhite, cool::BotEyes::VISOR);

namespace cool {
namespace {

const float kDesignW = 320, kDesignH = 170;
const float kHalfW = 36, kHalfH = 40, kRadius = 16;  // one eye, in design pixels
const float kRing = 6.5f;                            // outline thickness

// How a mood cuts into the eye. Only floats: blend() relies on it.
struct Shape {
  float lidInner, lidOuter;  // how far the upper lid comes down, 0 .. 1 of the eye
  float cheek;               // how far a curved cheek pushes up from below, 0 .. 1
  float pupil;               // pupil size, 1 = normal
};

const Shape kShapes[MOOD_COUNT] = {
    /* NEUTRAL */ {0, 0, 0, 1},
    /* ANGRY   */ {0.44f, 0.06f, 0, 0.8f},
    /* HAPPY   */ {0, 0, 0.5f, 1.05f},
    /* SLEEPY  */ {0.5f, 0.42f, 0, 0.9f},
};

Shape blend(const float *weight) {
  const int n = sizeof(Shape) / sizeof(float);
  float sum[n] = {0}, one[n];
  for (int m = 0; m < MOOD_COUNT; m++) {
    memcpy(one, &kShapes[m], sizeof(one));
    for (int i = 0; i < n; i++) sum[i] += weight[m] * one[i];
  }
  Shape s;
  memcpy(&s, sum, sizeof(s));
  return s;
}

Color scale(Color c, float k) {
  return {(uint8_t)(c.r * k), (uint8_t)(c.g * k), (uint8_t)(c.b * k)};
}

// Lines of colour with dark gaps, like an old screen.
class Scanlines : public Paint {
 public:
  Scanlines(Color c) : bright_(c), dim_(scale(c, 0.22f)) {}
  void row(int y, int x0, int x1, Color *out) const override {
    const Color c = y % 3 == 2 ? dim_ : bright_;
    for (int n = x1 - x0; n > 0; n--) *out++ = c;
  }
  bool flat(int y, Color *c) const override {
    *c = y % 3 == 2 ? dim_ : bright_;
    return true;
  }

 private:
  Color bright_, dim_;
};

}  // namespace

void BotEyes::draw(Canvas &canvas, const FaceState &face) const {
  const float sx = canvas.width() / kDesignW, sy = canvas.height() / kDesignH;
  const float u = sx < sy ? sx : sy;
  const float midX = canvas.width() / 2.0f, midY = canvas.height() / 2.0f;
  const Shape s = blend(face.weight);

  canvas.clear({0, 0, 0});
  if (look_ == VISOR) {
    Path panel;
    panel.roundRect({midX, midY}, 134 * u, 56 * u, 34 * u);
    canvas.glow(panel, 14 * u, scale(color_, 0.12f));
    canvas.fill(panel, scale(color_, 0.09f));
  }

  for (int i = 0; i < 2; i++) {
    const float side = i == LEFT_EYE ? -1.0f : 1.0f;  // towards the outside of the face
    // The whole eye moves with the gaze.
    const float cx = midX + (side * 58 + face.gazeX * 14) * u;
    float cy = midY + face.gazeY * 10 * u;

    // A blink squashes the eye into a bar.
    const float open = face.open[i];
    const float hh = (3 + (kHalfH - 3) * open) * u, hw = (kHalfW + 2 * (1 - open)) * u;
    cy += (kHalfH * u - hh) * 0.25f;
    const float top = cy - hh, bottom = cy + hh, height = 2 * hh;

    // Mood: the part that shows below a (slanted) upper lid and above a
    // (curved) cheek. Nothing is painted over the eye, so a visor shows
    // through.
    const float lidIn = top + s.lidInner * height, lidOut = top + s.lidOuter * height;
    const float wide = hw + 8 * u, cheek = s.cheek * height * 1.25f;
    Path opening;
    opening.moveTo({cx - side * wide, lidIn});
    opening.lineTo({cx + side * wide, lidOut});
    opening.lineTo({cx + side * wide, bottom + 2 * u});
    opening.cubicTo({cx + side * wide * 0.4f, bottom + 2 * u - cheek},
                    {cx - side * wide * 0.4f, bottom + 2 * u - cheek},
                    {cx - side * wide, bottom + 2 * u}, 12);

    // The glow follows the part that shows, roughly.
    const float lidMid = (lidIn + lidOut) / 2;
    const float shownTop = lidMid > top ? lidMid : top, shownBottom = bottom - cheek * 0.75f;
    if (shownBottom > shownTop + 2 * u) {
      Path light;
      const float halfShown = (shownBottom - shownTop) / 2;
      light.roundRect({cx, shownTop + halfShown}, hw, halfShown, kRadius * u);
      canvas.glow(light, 18 * u, scale(color_, look_ == VISOR ? 0.4f : 0.5f));
    }

    Path eye;
    eye.roundRect({cx, cy}, hw, hh, kRadius * u);
    if (look_ == VISOR) {
      canvas.fill(eye, Scanlines(color_), &opening);
      continue;
    }

    // OUTLINE: a ring, and a pupil that looks a little further than the eye.
    // Inside the ring is dark glass, so the glow stays outside.
    const float ring = kRing * u;
    Path glass;
    glass.roundRect({cx, cy}, hw - ring, hh - ring, (kRadius - 5) * u);
    canvas.fill(glass, scale(color_, 0.07f), &opening);
    if (hh > ring * 1.6f) eye.addRoundRect({cx, cy}, hw - ring, hh - ring, (kRadius - 5) * u, true);
    canvas.fill(eye, color_, &opening);

    // Where a lid or a cheek cuts the eye, the ring follows the cut, so the
    // outline stays closed.
    Path outer, band;
    outer.roundRect({cx, cy}, hw, hh, kRadius * u);
    if (lidMid > top + 0.5f * u) {
      band.moveTo({cx - side * wide, lidIn});
      band.lineTo({cx + side * wide, lidOut});
      band.lineTo({cx + side * wide, lidOut + ring});
      band.lineTo({cx - side * wide, lidIn + ring});
      canvas.fill(band, color_, &outer);
    }
    if (cheek > 0.5f * u) {
      const float by = bottom + 2 * u;
      band.moveTo({cx - side * wide, by});
      band.cubicTo({cx - side * wide * 0.4f, by - cheek}, {cx + side * wide * 0.4f, by - cheek},
                   {cx + side * wide, by}, 12);
      band.lineTo({cx + side * wide, by + ring});
      band.cubicTo({cx + side * wide * 0.4f, by - cheek + ring}, {cx - side * wide * 0.4f, by - cheek + ring},
                   {cx - side * wide, by + ring}, 12);
      canvas.fill(band, color_, &outer);
    }

    const float pw = 13 * s.pupil * u, ph = 19 * s.pupil * u * (hh / (kHalfH * u));
    if (ph > 1.5f * u) {
      const float px = cx + face.gazeX * (hw - ring - pw - 4 * u);
      const float py = cy + face.gazeY * (hh - ring - ph - 4 * u > 0 ? hh - ring - ph - 4 * u : 0);
      // It stays a little inside any lid or cheek edge.
      const float gap = ring + 2.5f * u, by = bottom + 2 * u - gap;
      Path inside;
      inside.moveTo({cx - side * wide, lidIn + gap});
      inside.lineTo({cx + side * wide, lidOut + gap});
      inside.lineTo({cx + side * wide, by});
      inside.cubicTo({cx + side * wide * 0.4f, by - cheek}, {cx - side * wide * 0.4f, by - cheek},
                     {cx - side * wide, by}, 12);
      Path pupil;
      pupil.roundRect({px, py}, pw, ph, 8 * u);
      canvas.fill(pupil, color_, &inside);
    }
  }
}

}  // namespace cool
