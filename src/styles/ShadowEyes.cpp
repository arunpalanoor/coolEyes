#include "ShadowEyes.h"

#include <math.h>
#include <string.h>

const moody::ShadowEyes shadowEyes{};

namespace moody {
namespace {

const Color kBackground = {0, 0, 0};
const Color kWhite = {250, 252, 255};
const Color kShade = {104, 108, 122};  // the eye right under the upper lid
const Color kGlow = {58, 64, 82};
const Color kPupil = {0, 0, 0};
const Color kHighlight = {236, 240, 250};
const Color kMouth = {128, 132, 146};
const float kGlowTaper = 0.28f;  // how much the glow thins towards the corners, 0 = not at all

// The face is designed on a 320 x 170 screen and scaled to fit others.
const float kDesignW = 320, kDesignH = 170;

// One mood's face. Eye points are relative to the eye's centre, +x towards the
// outside of the face and +y down, so one table serves both eyes. An eye is
// two curves that meet in its corners: the upper lid and the lower lid.
// Only floats in here: blend() relies on it.
struct Shape {
  Point inner, outer;       // corners
  Point upperIn, upperOut;  // curve control points of the upper lid
  Point lowerIn, lowerOut;  // ... and of the lower lid
  Point pupil;              // resting place of the pupil
  float pupilRx, pupilRy;
  float shadeDepth;         // how far the lid's shadow reaches down
  float mouthY, mouthHalfW;
  float mouthBend;          // + smiles, - frowns
  float mouthTilt;          // raises the right end
  float mouthThick;
};

const Shape kShapes[MOOD_COUNT] = {
    /* NEUTRAL */
    {{-46, 17}, {55, -19}, {-35, -28}, {22, -47}, {-14, 40}, {42, 32}, {1, -2}, 13, 17, 30,
     146, 24, 1.5f, 1.5f, 2.2f},
    /* ANGRY */
    {{-49, 25}, {58, -31}, {-28, 4}, {16, -24}, {-18, 41}, {48, 28}, {-3, 8}, 9.5f, 12, 20,
     147, 22, -2, 1, 3},
    /* HAPPY */
    {{-48, 23}, {52, 18}, {-42, -38}, {38, -43}, {-22, 4}, {24, 1}, {1, -4}, 14, 17, 22,
     142, 31, 11, 0, 2.6f},
    /* SLEEPY */
    {{-47, 8}, {51, 19}, {-28, -10}, {24, -6}, {-26, 34}, {22, 42}, {0, 15}, 13, 16, 24,
     147, 10, 1, 0, 2.6f},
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

// White, darkening to grey towards the upper lid and following its curve.
class LidShade : public Paint {
 public:
  // The first `count` points of `eye` are the upper lid, in either direction.
  LidShade(const Path &eye, int count, float depth) {
    const bool rightward = eye[0].x < eye[count - 1].x;
    const int dir = rightward ? 1 : -1;
    const int last = rightward ? count - 1 : 0;
    int i = rightward ? 0 : count - 1;
    left_ = eye[i].x >> 8;
    int32_t right = (eye[last].x >> 8) + 1;
    if (right <= left_) right = left_ + 1;
    step_ = (kColumns << 16) / (right - left_);
    for (int c = 0; c <= kColumns; c++) {
      const int32_t x = left_ * 256 + (right - left_) * 256 * c / kColumns;
      while (i != last - dir && eye[i + dir].x < x) i += dir;
      const Path::Fixed a = eye[i], b = eye[i + dir];
      const int32_t to = x < a.x ? a.x : x > b.x ? b.x : x;
      lidY_[c] = b.x > a.x ? a.y + (b.y - a.y) * (to - a.x) / (b.x - a.x) : a.y;
    }
    perPixel_ = (int32_t)((64 << 4) / (depth < 1 ? 1 : depth));
    for (int k = 0; k <= 64; k++) {
      const float t = k / 64.0f, s = t * (2 - t);  // quick at first, then fading out
      ramp_[k] = {(uint8_t)mix(kShade.r, kWhite.r, s), (uint8_t)mix(kShade.g, kWhite.g, s),
                  (uint8_t)mix(kShade.b, kWhite.b, s)};
    }
  }

  void row(int y, int x0, int x1, Color *out) const override {
    const int32_t middle = y * 256 + 128;
    const int32_t end = (kColumns << 16) - 1;
    int32_t pos = (x0 - left_) * step_ + step_ / 2;
    for (int x = x0; x < x1; x++, pos += step_) {
      const int32_t p = pos < 0 ? 0 : pos > end ? end : pos;
      const int c = p >> 16;
      const int32_t lid = lidY_[c] + (((lidY_[c + 1] - lidY_[c]) * ((p & 0xFFFF) >> 8)) >> 8);
      int32_t below = middle - lid;
      if (below < 0) below = 0;
      if (below > 65535) below = 65535;
      const uint32_t k = ((uint32_t)below * (uint32_t)perPixel_) >> 12;
      *out++ = ramp_[k > 64 ? 64 : k];
    }
  }

 private:
  static const int kColumns = 48;
  int32_t left_, step_, perPixel_;
  int32_t lidY_[kColumns + 1];
  Color ramp_[65];
};

// Height (in pixels) of the part of an outline from point `from` to `to` at x.
float edgeY(const Path &p, int from, int to, float x) {
  const int32_t fx = (int32_t)(x * Path::kOne);
  int i = from;
  while (i < to - 1 && (p[i + 1].x < fx) == (p[from].x < fx)) i++;
  const Path::Fixed a = p[i], b = p[i + 1];
  const float t = a.x == b.x ? 0 : (float)(fx - a.x) / (b.x - a.x);
  return mix((float)a.y, (float)b.y, t < 0 ? 0 : t > 1 ? 1 : t) / Path::kOne;
}

struct Placer {  // from design coordinates to the screen
  float cx, cy, side, scale;
  Point operator()(Point p) const { return {cx + side * p.x * scale, cy + p.y * scale}; }
};

void drawEye(Canvas &canvas, const Shape &s, const Placer &place, float open, float gazeX,
             float gazeY) {
  // Both lids travel to a meeting line near the lower lid. It keeps a little
  // thickness, so a shut eye is a thin curved line instead of nothing.
  const float kMeet = 0.74f, kHalfLine = 2.6f;
  const Point meetIn = mix(s.upperIn, s.lowerIn, kMeet);
  const Point meetOut = mix(s.upperOut, s.lowerOut, kMeet);
  const Point upIn = mix(meetIn, s.upperIn, open), upOut = mix(meetOut, s.upperOut, open);
  const Point lowIn = mix(meetIn, s.lowerIn, open), lowOut = mix(meetOut, s.lowerOut, open);
  const float shut = (1 - open) * (1 - open);
  const float half = kHalfLine * shut * shut;

  const int kSegments = 22;
  Path eye, opening;  // opening: without the line, so the pupil leaves that whole
  eye.moveTo(place(s.inner));
  eye.cubicTo(place({upIn.x, upIn.y - half}), place({upOut.x, upOut.y - half}), place(s.outer), kSegments);
  eye.cubicTo(place({lowOut.x, lowOut.y + half}), place({lowIn.x, lowIn.y + half}), place(s.inner), kSegments);
  opening.moveTo(place(s.inner));
  opening.cubicTo(place(upIn), place(upOut), place(s.outer), kSegments);
  opening.cubicTo(place(lowOut), place(lowIn), place(s.inner), kSegments);

  // The glow comes from a copy of the eye with its corners pulled in, which
  // makes it thin out towards the ends of the eye.
  const Point middle = mix(mix(upIn, upOut, 0.5f), mix(lowIn, lowOut, 0.5f), 0.5f);
  const Point glowIn = mix(s.inner, middle, kGlowTaper), glowOut = mix(s.outer, middle, kGlowTaper);
  Path light;
  light.moveTo(place(glowIn));
  light.cubicTo(place({upIn.x, upIn.y - half}), place({upOut.x, upOut.y - half}), place(glowOut), kSegments);
  light.cubicTo(place({lowOut.x, lowOut.y + half}), place({lowIn.x, lowIn.y + half}), place(glowIn), kSegments);
  canvas.glow(light, 26 * place.scale, kGlow);
  const float depth = s.shadeDepth * place.scale * (0.35f + 0.65f * open);
  canvas.fill(eye, LidShade(eye, kSegments + 1, depth));

  // The pupil slides along the slant of the eye.
  const float slope = (s.outer.y - s.inner.y) / (s.outer.x - s.inner.x);
  const float along = gazeX * place.side * 24;
  const Point at = {s.pupil.x + along, s.pupil.y + along * slope * 0.35f + gazeY * 11};
  Path dot;
  dot.ellipse(place(at), s.pupilRx * place.scale, s.pupilRy * place.scale);
  canvas.fill(dot, kPupil, &opening);

  // The light comes from the upper left for both eyes, so it is not mirrored.
  // A low lid pushes it down, so that it is never cut in half, and it shrinks
  // away as the eye shuts.
  Point shine = place(at);
  shine.x -= 0.36f * s.pupilRx * place.scale;
  shine.y -= 0.40f * s.pupilRy * place.scale;
  const float lid = edgeY(opening, 0, kSegments, shine.x);
  const float room = edgeY(opening, kSegments, 2 * kSegments, shine.x) - lid;
  float r = 0.2f * s.pupilRx * place.scale;
  if (r > 0.2f * room) r = 0.2f * room;
  if (r < 0.7f) return;
  const float highest = lid + r * 1.15f + 1.5f * place.scale;
  if (shine.y < highest) shine.y = highest;
  dot.ellipse(shine, r, r * 1.15f);
  canvas.fill(dot, kHighlight, &opening);
}

void drawMouth(Canvas &canvas, const Shape &s, const Placer &place) {
  const float w = s.mouthHalfW, bend = s.mouthBend * 1.33f, t = s.mouthThick * 0.67f;
  const Point l = {-w, s.mouthTilt - s.mouthBend * 0.5f};
  const Point r = {w, -s.mouthTilt - s.mouthBend * 0.5f};
  Path mouth;
  mouth.moveTo(place(l));
  mouth.cubicTo(place({-w * 0.4f, l.y + bend - t}), place({w * 0.4f, r.y + bend - t}), place(r));
  mouth.cubicTo(place({w * 0.4f, r.y + bend + t}), place({-w * 0.4f, l.y + bend + t}), place(l));
  canvas.fill(mouth, kMouth);
}

}  // namespace

void ShadowEyes::draw(Canvas &canvas, const FaceState &face) const {
  const Shape s = blend(face.weight);
  const float sx = canvas.width() / kDesignW, sy = canvas.height() / kDesignH;
  const float scale = sx < sy ? sx : sy;
  const float midX = canvas.width() / 2.0f, midY = canvas.height() / 2.0f;
  // The whole face leans a little towards where it looks.
  const float leanX = face.gazeX * 5 * scale, leanY = face.gazeY * 3 * scale;

  canvas.clear(kBackground);
  for (int i = 0; i < 2; i++) {
    const float side = i == LEFT_EYE ? -1.0f : 1.0f;
    const Placer place = {midX + side * 74 * scale + leanX, midY - 15 * scale + leanY, side, scale};
    drawEye(canvas, s, place, face.open[i], face.gazeX, face.gazeY);
  }
  const float mouthY = midY + (s.mouthY - kDesignH / 2) * scale + leanY * 0.6f;
  drawMouth(canvas, s, {midX + leanX * 0.6f, mouthY, 1, scale});
}

}  // namespace moody
