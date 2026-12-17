#include "Canvas.h"

#include <math.h>
#include <string.h>

#include <new>

namespace moody {

// ------------------------------------------------------------------- Path

void Path::lineTo(Point p) {
  last_ = p;
  if (count_ >= kMaxPoints) return;
  pts_[count_].x = (int32_t)lroundf(p.x * kOne);
  pts_[count_].y = (int32_t)lroundf(p.y * kOne);
  count_++;
}

void Path::cubicTo(Point c1, Point c2, Point end, int segments) {
  const Point a = last_;
  for (int i = 1; i < segments; i++) {
    const float t = (float)i / segments, u = 1 - t;
    const float ka = u * u * u, kb = 3 * u * u * t, kc = 3 * u * t * t, kd = t * t * t;
    lineTo({ka * a.x + kb * c1.x + kc * c2.x + kd * end.x,
            ka * a.y + kb * c1.y + kc * c2.y + kd * end.y});
  }
  lineTo(end);
}

void Path::ellipse(Point c, float rx, float ry) {
  const float k = 0.5523f;  // control point distance that makes a Bezier a quarter circle
  moveTo({c.x + rx, c.y});
  cubicTo({c.x + rx, c.y + k * ry}, {c.x + k * rx, c.y + ry}, {c.x, c.y + ry}, 10);
  cubicTo({c.x - k * rx, c.y + ry}, {c.x - rx, c.y + k * ry}, {c.x - rx, c.y}, 10);
  cubicTo({c.x - rx, c.y - k * ry}, {c.x - k * rx, c.y - ry}, {c.x, c.y - ry}, 10);
  cubicTo({c.x + k * rx, c.y - ry}, {c.x + rx, c.y - k * ry}, {c.x + rx, c.y}, 10);
}

// ------------------------------------------------------------------- setup

void Canvas::release() {
  delete[] cells_;
  delete[] clipCells_;
  delete[] colors_;
  delete[] glow_;
  delete[] glowLine_;
  cells_ = clipCells_ = nullptr;
  colors_ = nullptr;
  glow_ = glowLine_ = nullptr;
  fb_ = nullptr;
}

bool Canvas::begin(uint16_t *frame, int width, int height) {
  release();
  if (!frame || width <= 0 || height <= 0) return false;
  w_ = width;
  h_ = height;
  gw_ = (width + 3) / 4 + 1;
  gh_ = (height + 3) / 4 + 1;
  cells_ = new (std::nothrow) int32_t[width + 2];
  clipCells_ = new (std::nothrow) int32_t[width + 2];
  colors_ = new (std::nothrow) Color[width];
  glow_ = new (std::nothrow) uint8_t[gw_ * gh_];
  glowLine_ = new (std::nothrow) uint8_t[gw_ > gh_ ? gw_ : gh_];
  if (!cells_ || !clipCells_ || !colors_ || !glow_ || !glowLine_) {
    release();
    return false;
  }
  fb_ = frame;
  return true;
}

void Canvas::clear(Color c) {
  if (!fb_) return;
  const uint16_t v = toRgb565(c);
  for (int i = 0, n = w_ * h_; i < n; i++) fb_[i] = v;
}

// ------------------------------------------------------------------- coverage
//
// How much of each pixel a shape covers is worked out exactly, not by
// sampling. Every edge adds its signed height to the pixel it passes through,
// split between that pixel and the next according to where it crosses. A
// running sum along the row then gives each pixel's coverage (65536 = full).

Canvas::Box Canvas::bounds(const Path &p, int shift, int w, int h) {
  if (p.count() < 3) return {0, 0, 0, 0};
  int32_t x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
  for (int i = 1; i < p.count(); i++) {
    if (p[i].x < x0) x0 = p[i].x;
    if (p[i].x > x1) x1 = p[i].x;
    if (p[i].y < y0) y0 = p[i].y;
    if (p[i].y > y1) y1 = p[i].y;
  }
  const int s = 8 + shift;
  Box b = {(int)(x0 >> s), (int)(y0 >> s), (int)(x1 >> s) + 1, (int)(y1 >> s) + 1};
  if (b.x0 < 0) b.x0 = 0;
  if (b.y0 < 0) b.y0 = 0;
  if (b.x1 > w) b.x1 = w;
  if (b.y1 > h) b.y1 = h;
  return b;
}

static inline int32_t mulDiv(int32_t a, int32_t b, int32_t d) {
  if (a < 32768 && a > -32768 && b < 32768 && b > -32768) return a * b / d;
  return (int32_t)((int64_t)a * b / d);
}

// `shift` draws the path 2^shift times smaller (used by the glow map).
void Canvas::coverRow(const Path &p, int shift, int y, int w, int32_t *cells) {
  const int32_t rowTop = (int32_t)y * 256, rowEnd = rowTop + 256;
  const int n = p.count();
  int32_t ax = p[n - 1].x >> shift, ay = p[n - 1].y >> shift;
  for (int i = 0; i < n; i++) {
    const int32_t bx = p[i].x >> shift, by = p[i].y >> shift;
    int32_t x0 = ax, y0 = ay, x1 = bx, y1 = by;
    ax = bx;
    ay = by;
    if (y0 == y1) continue;
    int32_t dir = 1;
    if (y0 > y1) {
      int32_t t = y0; y0 = y1; y1 = t;
      t = x0; x0 = x1; x1 = t;
      dir = -1;
    }
    if (y1 <= rowTop || y0 >= rowEnd) continue;

    // the part of the edge inside this row
    const int32_t ya = y0 < rowTop ? rowTop : y0, yb = y1 > rowEnd ? rowEnd : y1;
    int32_t xa = x0 + mulDiv(x1 - x0, ya - y0, y1 - y0);
    int32_t xb = x0 + mulDiv(x1 - x0, yb - y0, y1 - y0);
    if (xa > xb) { const int32_t t = xa; xa = xb; xb = t; }

    // share its height out over the pixels it passes through
    const int32_t height = yb - ya, span = xb - xa;
    int32_t used = 0, x = xa;
    for (int cell = xa >> 8;; cell++) {
      const int32_t cellEnd = (cell + 1) * 256;
      const bool last = xb <= cellEnd;
      const int32_t xe = last ? xb : cellEnd;
      const int32_t upto = last ? height : mulDiv(height, xe - xa, span);
      const int32_t d = (upto - used) * dir;
      used = upto;
      if (cell < 0) {
        cells[0] += d * 256;
      } else if (cell < w) {
        const int32_t right = d * ((x - cell * 256) + (xe - cell * 256)) / 2;
        cells[cell] += d * 256 - right;
        cells[cell + 1] += right;
      }
      if (last) break;
      x = xe;
    }
  }
}

static inline int32_t toAlpha(int32_t sum) {  // 0 .. 256
  if (sum < 0) sum = -sum;
  sum = (sum + 128) >> 8;
  return sum > 256 ? 256 : sum;
}

static inline Color fromRgb565(uint16_t v) {
  const uint8_t r = v >> 11, g = (v >> 5) & 63, b = v & 31;
  return {(uint8_t)((r << 3) | (r >> 2)), (uint8_t)((g << 2) | (g >> 4)),
          (uint8_t)((b << 3) | (b >> 2))};
}

static inline uint8_t lerp8(int32_t a, int32_t b, int32_t alpha) {
  return (uint8_t)(a + (((b - a) * alpha) >> 8));
}

// ------------------------------------------------------------------- drawing

void Canvas::fill(const Path &shape, const Paint &paint, const Path *clip) {
  if (!fb_) return;
  Box b = bounds(shape, 0, w_, h_);
  if (clip) {
    const Box c = bounds(*clip, 0, w_, h_);
    if (c.x0 > b.x0) b.x0 = c.x0;
    if (c.y0 > b.y0) b.y0 = c.y0;
    if (c.x1 < b.x1) b.x1 = c.x1;
    if (c.y1 < b.y1) b.y1 = c.y1;
  }
  if (b.x0 >= b.x1) return;

  const size_t rowBytes = (w_ + 2) * sizeof(int32_t);
  for (int y = b.y0; y < b.y1; y++) {
    memset(cells_, 0, rowBytes);
    coverRow(shape, 0, y, w_, cells_);
    int32_t sum = 0, clipSum = 0;
    if (clip) {
      memset(clipCells_, 0, rowBytes);
      coverRow(*clip, 0, y, w_, clipCells_);
    }
    for (int x = 0; x < b.x0; x++) {
      sum += cells_[x];
      if (clip) clipSum += clipCells_[x];
    }
    paint.row(y, b.x0, b.x1, colors_);

    uint16_t *px = fb_ + y * w_ + b.x0;
    const Color *src = colors_;
    for (int x = b.x0; x < b.x1; x++, px++, src++) {
      sum += cells_[x];
      int32_t alpha = toAlpha(sum);
      if (clip) {
        clipSum += clipCells_[x];
        alpha = (alpha * toAlpha(clipSum)) >> 8;
      }
      if (alpha == 0) continue;
      if (alpha >= 256) {
        *px = toRgb565(*src);
      } else {
        const Color d = fromRgb565(*px);
        *px = toRgb565({lerp8(d.r, src->r, alpha), lerp8(d.g, src->g, alpha),
                        lerp8(d.b, src->b, alpha)});
      }
    }
  }
}

// Running average over 2 * r + 1 values, `step` apart.
static void boxBlur(uint8_t *v, int n, int step, int r, uint8_t *line) {
  for (int i = 0; i < n; i++) line[i] = v[i * step];
  const int32_t scale = 65536 / (2 * r + 1);
  int32_t sum = 0;
  for (int i = 0; i < r && i < n; i++) sum += line[i];
  for (int i = 0; i < n; i++) {
    if (i + r < n) sum += line[i + r];
    if (i - r - 1 >= 0) sum -= line[i - r - 1];
    v[i * step] = (uint8_t)((sum * scale) >> 16);
  }
}

// The glow is a blurred copy of the shape. Blurring at a quarter of the
// resolution and scaling back up smoothly looks the same and is far cheaper.
void Canvas::glow(const Path &shape, float radius, Color c) {
  if (!fb_) return;
  const Box b = bounds(shape, 2, gw_, gh_);
  if (b.x0 >= b.x1 || b.y0 >= b.y1) return;
  int r = (int)lroundf(radius / 8);  // two passes of r quarter-size cells each
  if (r < 1) r = 1;

  memset(glow_, 0, gw_ * gh_);
  for (int y = b.y0; y < b.y1; y++) {
    memset(cells_, 0, (w_ + 2) * sizeof(int32_t));
    coverRow(shape, 2, y, gw_, cells_);
    int32_t sum = 0;
    for (int x = 0; x < b.x1; x++) {
      sum += cells_[x];
      const int32_t a = toAlpha(sum);
      glow_[y * gw_ + x] = a > 255 ? 255 : (uint8_t)a;
    }
  }
  const int x0 = b.x0 - 2 * r < 0 ? 0 : b.x0 - 2 * r, x1 = b.x1 + 2 * r > gw_ ? gw_ : b.x1 + 2 * r;
  const int y0 = b.y0 - 2 * r < 0 ? 0 : b.y0 - 2 * r, y1 = b.y1 + 2 * r > gh_ ? gh_ : b.y1 + 2 * r;
  for (int pass = 0; pass < 2; pass++) {
    for (int y = y0; y < y1; y++) boxBlur(glow_ + y * gw_ + x0, x1 - x0, 1, r, glowLine_);
    for (int x = x0; x < x1; x++) boxBlur(glow_ + y0 * gw_ + x, y1 - y0, gw_, r, glowLine_);
  }

  // Dark gradients show steps in RGB565, so spread the rounding (dithering).
  static const uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  // Cell (i, j) is centred on pixel 4i + 1.5, 4j + 1.5; weights are in 1/8ths.
  const int px0 = x0 * 4, px1 = x1 * 4 < w_ ? x1 * 4 : w_;
  const int py0 = y0 * 4, py1 = y1 * 4 < h_ ? y1 * 4 : h_;
  for (int y = py0; y < py1; y++) {
    int gy = (2 * y - 3) >> 3, fy = (2 * y - 3) & 7;
    if (gy < 0) { gy = 0; fy = 0; }
    const uint8_t *top = glow_ + gy * gw_, *bot = gy + 1 < gh_ ? top + gw_ : top;
    for (int x = px0; x < px1; x++) {
      int gx = (2 * x - 3) >> 3, fx = (2 * x - 3) & 7;
      if (gx < 0) { gx = 0; fx = 0; }
      const int gx1 = gx + 1 < gw_ ? gx + 1 : gx;
      const int32_t a = ((top[gx] * (8 - fx) + top[gx1] * fx) * (8 - fy) +
                         (bot[gx] * (8 - fx) + bot[gx1] * fx) * fy) >> 6;
      if (a == 0) continue;
      uint16_t &px = fb_[y * w_ + x];
      const Color d = fromRgb565(px);
      const int dither = kBayer[y & 3][x & 3];
      int rr = d.r + ((c.r * a) >> 8) + (dither >> 1);
      int gg = d.g + ((c.g * a) >> 8) + (dither >> 2);
      int bb = d.b + ((c.b * a) >> 8) + (dither >> 1);
      px = toRgb565({(uint8_t)(rr > 255 ? 255 : rr), (uint8_t)(gg > 255 ? 255 : gg),
                     (uint8_t)(bb > 255 ? 255 : bb)});
    }
  }
}

}  // namespace moody
