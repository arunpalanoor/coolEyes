// Canvas.h - a small anti-aliased shape renderer for an RGB565 framebuffer.
//
// Plain C++: no Arduino or display calls. Shapes are set up in float (a few
// points each); everything done per pixel is integer maths, because chips such
// as the ESP32-C6 have no floating point unit.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace moody {

struct Color {
  uint8_t r, g, b;
};

inline uint16_t toRgb565(Color c) {
  return (uint16_t)(((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3));
}

struct Point {
  float x, y;
};

inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline Point mix(Point a, Point b, float t) { return {mix(a.x, b.x, t), mix(a.y, b.y, t)}; }

// A closed outline made of lines and curves. Coordinates are in pixels, with
// (0, 0) the top left corner of the screen. Outlines should not cross
// themselves. Points past kMaxPoints are ignored.
class Path {
 public:
  static const int kMaxPoints = 96;
  static const int kOne = 256;  // points are stored in 1/256 pixel

  struct Fixed {
    int32_t x, y;
  };

  void clear() { count_ = 0; }
  void moveTo(Point p) { clear(); lineTo(p); }
  void lineTo(Point p);
  // Cubic Bezier curve from the current point, drawn as `segments` lines.
  void cubicTo(Point c1, Point c2, Point end, int segments = 16);
  // Replaces the path with an ellipse.
  void ellipse(Point centre, float rx, float ry);

  int count() const { return count_; }
  const Fixed &operator[](int i) const { return pts_[i]; }

 private:
  Fixed pts_[kMaxPoints];
  int count_ = 0;
  Point last_ = {0, 0};
};

// What a shape is filled with. Subclass it to make gradients or patterns.
class Paint {
 public:
  virtual ~Paint() {}
  // Write the colours of pixels x0 .. x1-1 of row y to out[0] .. out[x1-x0-1].
  virtual void row(int y, int x0, int x1, Color *out) const = 0;
};

class SolidPaint : public Paint {
 public:
  explicit SolidPaint(Color c) : color_(c) {}
  void row(int, int x0, int x1, Color *out) const override {
    for (int n = x1 - x0; n > 0; n--) *out++ = color_;
  }

 private:
  Color color_;
};

class Canvas {
 public:
  Canvas() {}
  ~Canvas() { release(); }
  Canvas(const Canvas &) = delete;
  Canvas &operator=(const Canvas &) = delete;

  // `frame` is width * height pixels, owned by the caller. Also allocates a
  // few kB of working memory; returns false if that fails.
  bool begin(uint16_t *frame, int width, int height);

  int width() const { return w_; }
  int height() const { return h_; }

  void clear(Color c);

  // Fill a shape. With `clip`, only the part inside the clip shape is drawn,
  // which is how a pupil stays inside an eye without painting over anything.
  void fill(const Path &shape, const Paint &paint, const Path *clip = nullptr);
  void fill(const Path &shape, Color c, const Path *clip = nullptr) {
    fill(shape, SolidPaint(c), clip);
  }

  // Add a soft light around (and under) a shape. `radius` is in pixels.
  void glow(const Path &shape, float radius, Color c);

 private:
  struct Box {
    int x0, y0, x1, y1;
  };
  void release();
  static Box bounds(const Path &p, int shift, int w, int h);
  static void coverRow(const Path &p, int shift, int y, int w, int32_t *cells);

  uint16_t *fb_ = nullptr;
  int w_ = 0, h_ = 0;
  int gw_ = 0, gh_ = 0;         // size of the low resolution glow map
  int32_t *cells_ = nullptr;    // one row of shape coverage
  int32_t *clipCells_ = nullptr;
  Color *colors_ = nullptr;     // one row of paint
  uint8_t *glow_ = nullptr;
  uint8_t *glowLine_ = nullptr;
};

}  // namespace moody
