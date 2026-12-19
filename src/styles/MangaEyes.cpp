#include "MangaEyes.h"

#include <math.h>
#include <string.h>

const cool::MangaEyes mangaEyes;

namespace cool {
namespace {

const Color kPaper = {253, 241, 230};
const Color kInk = {44, 30, 42};
const Color kWhite = {255, 255, 255};
const Color kLidShadow = {212, 218, 236};  // on the eye white, under the upper lid
const Color kBlush = {255, 172, 170};
const Color kBlushLines = {236, 120, 124};
const Color kMouth = {142, 52, 66};
const Color kTongue = {240, 120, 128};

const float kDesignW = 320, kDesignH = 170;
const int kSamples = 16;  // points along each lid

// One mood's face, as in CatEyes: eye points are relative to the eye's
// centre with +x towards the outside of the face. Only floats: blend() relies
// on it.
struct Shape {
  Point inner, outer;
  Point upperIn, upperOut;  // upper lid curve
  Point lowerIn, lowerOut;  // lower lid curve
  Point iris;
  float irisRx, irisRy;
  Point browIn, browMid, browOut;
  float browWidth;
  float mouthHalfW, mouthUpper, mouthLower;  // + bends down
};

const Shape kShapes[MOOD_COUNT] = {
    /* NEUTRAL */
    {{-30, 0}, {31, -6}, {-27, -36}, {22, -40}, {-26, 31}, {27, 28}, {0, 4}, 20, 26,
     {-25, -47}, {0, -57}, {29, -51}, 4.2f, 6, 2.5f, 5},
    /* ANGRY */
    {{-30, 2}, {31, -9}, {-14, -8}, {18, -32}, {-26, 31}, {27, 28}, {-1, 7}, 17, 23,
     {-31, -27}, {-3, -37}, {30, -49}, 5.2f, 8, -4, -1.5f},
    /* HAPPY: the eyes become arches (see drawArch); this row is for brows and mouth */
    {{-30, 0}, {31, -6}, {-27, -36}, {22, -40}, {-26, 31}, {27, 28}, {0, 4}, 20, 26,
     {-25, -52}, {0, -63}, {29, -56}, 4.2f, 12, -2, 17},
    /* SLEEPY */
    {{-30, 4}, {31, 2}, {-24, -5}, {22, -7}, {-26, 29}, {27, 27}, {0, 9}, 20, 26,
     {-27, -41}, {0, -47}, {29, -40}, 3.6f, 4, 1, 3.5f},
};

Shape blend(const float *weight, float skipHappy) {
  const int n = sizeof(Shape) / sizeof(float);
  float sum[n] = {0}, one[n], total = 0;
  for (int m = 0; m < MOOD_COUNT; m++) {
    const float w = m == HAPPY ? weight[m] * (1 - skipHappy) : weight[m];
    total += w;
    memcpy(one, &kShapes[m], sizeof(one));
    for (int i = 0; i < n; i++) sum[i] += w * one[i];
  }
  Shape s;
  for (int i = 0; i < n; i++) sum[i] /= total > 0.001f ? total : 1;
  memcpy(&s, sum, sizeof(s));
  return s;
}

float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

Color mixColor(Color a, Color b, float t) {
  return {(uint8_t)mix(a.r, b.r, t), (uint8_t)mix(a.g, b.g, t), (uint8_t)mix(a.b, b.b, t)};
}

Point bezier(Point a, Point b, Point c, Point d, float t) {
  const float u = 1 - t;
  const float ka = u * u * u, kb = 3 * u * u * t, kc = 3 * u * t * t, kd = t * t * t;
  return {ka * a.x + kb * b.x + kc * c.x + kd * d.x, ka * a.y + kb * b.y + kc * c.y + kd * d.y};
}

// A line along `pts` that is width[i] wide at point i.
void stroke(Canvas &canvas, const Point *pts, const float *width, int n, Color c,
            const Path *clip = nullptr) {
  Path band;
  for (int pass = 0; pass < 2; pass++) {
    for (int k = 0; k < n; k++) {
      const int i = pass == 0 ? k : n - 1 - k;
      const Point a = pts[i > 0 ? i - 1 : i], b = pts[i < n - 1 ? i + 1 : i];
      float nx = a.y - b.y, ny = b.x - a.x;
      const float len = sqrtf(nx * nx + ny * ny);
      if (len > 0) { nx /= len; ny /= len; }
      const float h = (pass == 0 ? 0.5f : -0.5f) * width[i];
      const Point p = {pts[i].x + nx * h, pts[i].y + ny * h};
      if (k == 0 && pass == 0) band.moveTo(p);
      else band.lineTo(p);
    }
  }
  canvas.fill(band, c, clip);
}

// The iris: dark at the top, light at the bottom, like a lit glass ball.
class IrisPaint : public Paint {
 public:
  IrisPaint(Color base, float top, float bottom) : top_(top), height_(bottom - top) {
    dark_ = mixColor(base, {16, 20, 48}, 0.55f);
    light_ = mixColor(base, kWhite, 0.38f);
  }
  void row(int y, int x0, int x1, Color *out) const override;
  bool flat(int y, Color *c) const override {
    const float t = clamp01((y + 0.5f - top_) / height_);
    *c = mixColor(dark_, light_, t * t);
    return true;
  }

 private:
  float top_, height_;
  Color dark_, light_;
};

void IrisPaint::row(int y, int x0, int x1, Color *out) const {
  const float t = clamp01((y + 0.5f - top_) / height_);
  const Color c = mixColor(dark_, light_, t * t);
  for (int n = x1 - x0; n > 0; n--) *out++ = c;
}

struct Placer {
  float cx, cy, side, scale;
  Point operator()(Point p) const { return {cx + side * p.x * scale, cy + p.y * scale}; }
};

// Height of a lid (samples left to right or right to left) at screen x.
float lidAt(const Point *lid, float x) {
  const bool rightward = lid[0].x < lid[kSamples].x;
  for (int i = 0; i < kSamples; i++) {
    const Point a = lid[i], b = lid[i + 1];
    const bool inside = rightward ? (x >= a.x && x <= b.x) : (x <= a.x && x >= b.x);
    if (inside && a.x != b.x) return mix(a.y, b.y, (x - a.x) / (b.x - a.x));
  }
  return (fabsf(x - lid[0].x) < fabsf(x - lid[kSamples].x)) ? lid[0].y : lid[kSamples].y;
}

void drawEye(Canvas &canvas, const Shape &s, const Placer &place, float open, float gazeX,
             float gazeY, Color irisColor, float twinkle) {
  const float u = place.scale;
  const float kMeet = 0.75f;
  // Both lids move to a line near the lower lid, so a shut eye is shut.
  const Point meetIn = mix(s.upperIn, s.lowerIn, kMeet), meetOut = mix(s.upperOut, s.lowerOut, kMeet);
  const Point upIn = mix(meetIn, s.upperIn, open), upOut = mix(meetOut, s.upperOut, open);
  const Point lowIn = mix(meetIn, s.lowerIn, open), lowOut = mix(meetOut, s.lowerOut, open);

  Point top[kSamples + 1], bottom[kSamples + 1];
  for (int i = 0; i <= kSamples; i++) {
    const float t = (float)i / kSamples;
    top[i] = place(bezier(s.inner, upIn, upOut, s.outer, t));
    bottom[i] = place(bezier(s.inner, lowIn, lowOut, s.outer, t));
  }

  // The opening between the lids. Everything inside the eye is clipped to it,
  // and nothing is painted over the lids, so the background can be anything.
  Path opening;
  opening.moveTo(top[0]);
  for (int i = 1; i <= kSamples; i++) opening.lineTo(top[i]);
  for (int i = kSamples - 1; i > 0; i--) opening.lineTo(bottom[i]);
  canvas.fill(opening, kWhite);

  Path shadow;
  shadow.moveTo(top[0]);
  for (int i = 1; i <= kSamples; i++) shadow.lineTo(top[i]);
  for (int i = kSamples; i >= 0; i--) shadow.lineTo({top[i].x, top[i].y + 7 * u});
  canvas.fill(shadow, kLidShadow, &opening);

  // Iris and pupil follow the gaze; the lights move half as far.
  const Point look = {gazeX * place.side * 9, gazeY * 7};
  const Point c = place({s.iris.x + look.x, s.iris.y + look.y});
  const float rx = s.irisRx * u, ry = s.irisRy * u;
  Path dot;
  dot.ellipse(c, rx, ry);
  canvas.fill(dot, mixColor(irisColor, kInk, 0.7f), &opening);
  dot.ellipse(c, rx - 1.6f * u, ry - 1.6f * u);
  canvas.fill(dot, IrisPaint(irisColor, c.y - ry, c.y + ry), &opening);
  dot.ellipse({c.x, c.y - 0.08f * ry}, 0.45f * rx, 0.48f * ry);
  canvas.fill(dot, mixColor(irisColor, kInk, 0.82f), &opening);

  // Lights: a big one top left, a small one lower right, and a twinkling
  // star. The light comes from the upper left for both eyes. A low lid pushes
  // the big one down so it is never cut in half.
  const Point shine = {c.x - 0.18f * look.x * u * place.side, c.y};
  const float lid = lidAt(top, shine.x - 0.38f * rx);
  const float big = 0.3f * rx * clamp01(open * 1.6f - 0.3f);
  if (big > 0.6f) {
    float y = c.y - 0.42f * ry;
    if (y < lid + big * 1.2f + 1.5f * u) y = lid + big * 1.2f + 1.5f * u;
    dot.ellipse({shine.x - 0.38f * rx, y}, big, big * 1.2f);
    canvas.fill(dot, kWhite, &opening);
    dot.ellipse({shine.x + 0.42f * rx, c.y + 0.5f * ry}, big * 0.45f, big * 0.45f);
    canvas.fill(dot, kWhite, &opening);
    const float r = big * 0.75f * twinkle;
    const Point at = {shine.x + 0.38f * rx, c.y - 0.2f * ry};
    Path star;
    for (int i = 0; i < 8; i++) {
      const float a = i * 0.785398f, k = i % 2 ? 0.28f : 1.0f;
      const Point p = {at.x + cosf(a) * r * k, at.y + sinf(a) * r * k};
      if (i == 0) star.moveTo(p);
      else star.lineTo(p);
    }
    canvas.fill(star, kWhite, &opening);
  }

  // Upper lashes: thickest towards the outside, ending in a flick.
  float width[kSamples + 1];
  for (int i = 0; i <= kSamples; i++) {
    const float t = (float)i / kSamples;
    width[i] = (2.2f + 3.6f * t * t) * u;
  }
  stroke(canvas, top, width, kSamples + 1, kInk);
  Path flick;
  flick.moveTo(top[kSamples - 3]);
  flick.lineTo(place({s.outer.x + 9, s.outer.y - 9}));
  flick.lineTo(place({s.outer.x + 1, s.outer.y + 2}));
  flick.lineTo({top[kSamples - 3].x, top[kSamples - 3].y + 2 * u});
  canvas.fill(flick, kInk);

  // Lower lashes: a fine line on the outer half.
  const int from = kSamples / 2;
  for (int i = from; i <= kSamples; i++) {
    const float t = (float)(i - from) / (kSamples - from);
    width[i] = (0.6f + 1.4f * t) * u;
  }
  stroke(canvas, bottom + from, width + from, kSamples + 1 - from, kInk);
}

// The happy eye: a closed arch with a little lash.
void drawArch(Canvas &canvas, const Placer &place, float amount) {
  const int n = 14;
  Point pts[n];
  float width[n];
  const float h = 30 * amount;
  for (int i = 0; i < n; i++) {
    const float t = (float)i / (n - 1);
    pts[i] = place(bezier({-27, 8}, {-18, 8 - h}, {18, 8 - h}, {27, 6}, t));
    width[i] = (1.2f + 4.6f * sinf(3.14159f * t)) * place.scale;
  }
  stroke(canvas, pts, width, n, kInk);
  Path flick;
  flick.moveTo(place({22, 1 - h * 0.2f}));
  flick.lineTo(place({33, -3 - h * 0.2f}));
  flick.lineTo(place({27, 7}));
  canvas.fill(flick, kInk);
}

void drawBrow(Canvas &canvas, const Shape &s, const Placer &place) {
  const int n = 10;
  Point pts[n];
  float width[n];
  for (int i = 0; i < n; i++) {
    const float t = (float)i / (n - 1);
    // a quadratic curve through the middle point
    const Point ctl = {2 * s.browMid.x - 0.5f * (s.browIn.x + s.browOut.x),
                       2 * s.browMid.y - 0.5f * (s.browIn.y + s.browOut.y)};
    const float a = (1 - t) * (1 - t), b = 2 * (1 - t) * t, c = t * t;
    pts[i] = place({a * s.browIn.x + b * ctl.x + c * s.browOut.x,
                    a * s.browIn.y + b * ctl.y + c * s.browOut.y});
    width[i] = s.browWidth * (0.35f + 0.65f * sinf(3.14159f * (0.15f + 0.7f * t))) * (1.1f - 0.5f * t) *
               place.scale;
  }
  stroke(canvas, pts, width, n, kInk);
}

void drawCheek(Canvas &canvas, const Placer &place, float happy) {
  Path cheek;
  cheek.ellipse(place({0, 0}), 17 * place.scale, 8 * place.scale);
  canvas.fill(cheek, mixColor(kPaper, kBlush, 0.35f + 0.65f * happy));
  if (happy < 0.05f) return;
  const Color line = mixColor(kBlush, kBlushLines, happy);
  for (int i = -1; i <= 1; i++) {
    Point pts[2] = {place({i * 8.0f - 2.5f, 4.5f}), place({i * 8.0f + 2.5f, -4.5f})};
    const float width[2] = {1.6f * place.scale, 1.6f * place.scale};
    stroke(canvas, pts, width, 2, line);
  }
}

void drawMouth(Canvas &canvas, const Shape &s, Point at, float u) {
  // The lower curve stays a little below the upper one, so a shut mouth is a line.
  const float lower = s.mouthLower > s.mouthUpper + 1.6f ? s.mouthLower : s.mouthUpper + 1.6f;
  const float w = s.mouthHalfW * u, up = s.mouthUpper * u, low = lower * u;
  Path mouth;
  mouth.moveTo({at.x - w, at.y});
  mouth.cubicTo({at.x - w * 0.5f, at.y + up}, {at.x + w * 0.5f, at.y + up}, {at.x + w, at.y});
  mouth.cubicTo({at.x + w * 0.7f, at.y + low * 1.3f}, {at.x - w * 0.7f, at.y + low * 1.3f}, {at.x - w, at.y});
  canvas.fill(mouth, kMouth);
  const float open = clamp01((s.mouthLower - s.mouthUpper - 4) / 10);
  if (open <= 0) return;
  Path tongue;
  tongue.ellipse({at.x, at.y + low}, w * 0.6f * open, 0.45f * low * open);
  canvas.fill(tongue, kTongue, &mouth);
}

}  // namespace

void MangaEyes::draw(Canvas &canvas, const FaceState &face) const {
  const float sx = canvas.width() / kDesignW, sy = canvas.height() / kDesignH;
  const float u = sx < sy ? sx : sy;
  const float midX = canvas.width() / 2.0f, midY = canvas.height() / 2.0f;
  const float leanX = face.gazeX * 5 * u, leanY = face.gazeY * 3 * u;

  // Happy swaps the whole eye for an arch: the round eye shuts, then the arch
  // grows, so the change never pops.
  const float happy = face.weight[HAPPY];
  const float eyeAmount = clamp01(1 - 2 * happy), archAmount = clamp01(2 * happy - 1);
  const Shape eyes = blend(face.weight, 1);   // without the happy row
  const Shape rest = blend(face.weight, 0);   // brows and mouth include it

  // Sparkle: a slow pulse, a little out of step between the eyes.
  const float phase = (face.timeMs % 2600) / 2600.0f * 6.28318f;

  canvas.clear(kPaper);
  for (int i = 0; i < 2; i++) {
    const float side = i == LEFT_EYE ? -1.0f : 1.0f;
    const Placer place = {midX + side * 70 * u + leanX, midY - 6 * u + leanY, side, u};
    drawCheek(canvas, {midX + side * 96 * u + leanX * 0.6f, midY + 40 * u + leanY * 0.6f, side, u}, happy);
    if (eyeAmount > 0)
      drawEye(canvas, eyes, place, face.open[i] * eyeAmount, face.gazeX, face.gazeY, iris_,
              0.7f + 0.3f * sinf(phase + i * 0.9f));
    if (archAmount > 0) drawArch(canvas, place, archAmount);
    drawBrow(canvas, rest, place);
  }
  drawMouth(canvas, rest, {midX + leanX * 0.6f, midY + 53 * u + leanY * 0.6f}, u);
}

}  // namespace cool
