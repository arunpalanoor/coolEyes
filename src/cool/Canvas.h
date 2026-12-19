// Canvas.h - a small anti-aliased shape renderer for an RGB565 framebuffer.
//
// Plain C++: no Arduino or display calls. Shapes are set up in float (a few
// points each); everything done per pixel is integer maths, because chips such
// as the ESP32-C6 have no floating point unit.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace cool {

struct Color {
  uint8_t r, g, b;
};

inline uint16_t toRgb565(Color c) {
  return (uint16_t)(((c.r & 0xF8) << 8) | ((c.g & 0xFC) << 3) | (c.b >> 3));
}

struct Point {
  float x, y;
};

// A rectangle of pixels. Empty when w or h is 0.
struct Rect {
  int x, y, w, h;
};

inline float mix(float a, float b, float t) { return a + (b - a) * t; }
inline Point mix(Point a, Point b, float t) { return {mix(a.x, b.x, t), mix(a.y, b.y, t)}; }

// A shape made of closed outlines of lines and curves. Coordinates are in
// pixels, with (0, 0) the top left corner of the screen. Outlines should not
// cross themselves. A second outline inside the first, going round the other
// way, cuts a hole (addRoundRect does this). Points past kMaxPoints and
// outlines past kMaxOutlines are ignored.
class Path {
 public:
  static const int kMaxPoints = 96;
  static const int kMaxOutlines = 4;
  static const int kOne = 256;  // points are stored in 1/256 pixel

  struct Fixed {
    int32_t x, y;
  };

  void clear() { count_ = 0; outlines_ = 0; full_ = false; }
  // Starts the path again at p.
  void moveTo(Point p) { clear(); newOutline(p); }
  // Keeps what is there and starts another outline at p.
  void newOutline(Point p);
  void lineTo(Point p);
  // Cubic Bezier curve from the current point, drawn as `segments` lines.
  void cubicTo(Point c1, Point c2, Point end, int segments = 16);
  // Replaces the path with an ellipse.
  void ellipse(Point centre, float rx, float ry);
  // Replaces the path with a rectangle with rounded corners, given its centre,
  // half width and half height.
  void roundRect(Point centre, float halfW, float halfH, float radius);
  // Adds one, or with hole = true cuts one out of what is there.
  void addRoundRect(Point centre, float halfW, float halfH, float radius, bool hole);

  int count() const { return count_; }
  const Fixed &operator[](int i) const { return pts_[i]; }
  int outlines() const { return outlines_; }
  int outlineStart(int i) const { return starts_[i]; }
  int outlineEnd(int i) const { return i + 1 < outlines_ ? starts_[i + 1] : count_; }

 private:
  Fixed pts_[kMaxPoints];
  int count_ = 0;
  int starts_[kMaxOutlines];
  int outlines_ = 0;
  bool full_ = false;  // out of outlines: ignore points until the next moveTo
  Point last_ = {0, 0};
};

// What a shape is filled with. Subclass it to make gradients or patterns.
class Paint {
 public:
  virtual ~Paint() {}
  // Write the colours of pixels x0 .. x1-1 of row y to out[0] .. out[x1-x0-1].
  virtual void row(int y, int x0, int x1, Color *out) const = 0;
  // Optional, for speed: if all of row y is one colour, set *c and return true.
  virtual bool flat(int y, Color *c) const { (void)y; (void)c; return false; }
};

class SolidPaint : public Paint {
 public:
  explicit SolidPaint(Color c) : color_(c) {}
  void row(int, int x0, int x1, Color *out) const override {
    for (int n = x1 - x0; n > 0; n--) *out++ = color_;
  }
  bool flat(int, Color *c) const override { *c = color_; return true; }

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

  // Fills the whole frame with c. Pixels already that colour are skipped, so
  // drawing does not write the whole frame each time.
  void clear(Color c);

  // Fill a shape. With `clip`, only the part inside the clip shape is drawn,
  // which is how a pupil stays inside an eye without painting over anything.
  void fill(const Path &shape, const Paint &paint, const Path *clip = nullptr);
  void fill(const Path &shape, Color c, const Path *clip = nullptr) {
    fill(shape, SolidPaint(c), clip);
  }

  // Add a soft light around (and under) a shape. `radius` is in pixels.
  void glow(const Path &shape, float radius, Color c);

  // The part of the frame that may have changed since the last call; the
  // next frame starts collecting from here. Send only this to the display.
  Rect takeChanged();
  // Forget what is on the frame, e.g. after drawing into it yourself. The
  // next clear() repaints all of it.
  void invalidate() { cleared_ = false; }

 private:
  struct Box {
    int x0, y0, x1, y1;
  };
  void release();
  void touch(int x0, int y0, int x1, int y1);
  static void join(Box &a, const Box &b);
  static Box bounds(const Path &p, int shift, int w, int h);
  // A path's edges sorted by their top, so each row only looks at the edges
  // that cross it. Rows must be asked for from the top down.
  struct Edge {
    int32_t x0, y0, x1, y1, dir;
  };
  struct EdgeList {
    Edge edge[Path::kMaxPoints];
    uint8_t active[Path::kMaxPoints];
    int count, next, actives;
  };
  static void prepare(EdgeList &list, const Path &p, int shift);
  // Coverage of row y for cells left .. left+n-1, written to cells[0 .. n].
  // Anything left of that goes to cells[0].
  static void coverRow(EdgeList &list, int y, int left, int n, int32_t *cells);

  uint16_t *fb_ = nullptr;
  int w_ = 0, h_ = 0;
  int gw_ = 0, gh_ = 0;         // size of the low resolution glow map
  int32_t *cells_ = nullptr;    // one row of shape coverage
  int32_t *clipCells_ = nullptr;
  Color *colors_ = nullptr;     // one row of paint
  uint8_t *glow_ = nullptr;
  uint8_t *glowLine_ = nullptr;
  int16_t *glowRow_ = nullptr;  // one row of the glow map, blended vertically
  EdgeList *edges_ = nullptr;   // [0] the shape, [1] the clip

  // Dirty-area bookkeeping, as boxes {x0, y0, x1, y1}.
  Box drawn_ = {0, 0, 0, 0};    // drawn since the last clear()
  Box changed_ = {0, 0, 0, 0};  // changed since the last takeChanged()
  bool cleared_ = false;        // the frame outside drawn_ is clearColor_
  Color clearColor_ = {0, 0, 0};
};

}  // namespace cool
