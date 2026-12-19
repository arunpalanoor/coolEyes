#include "Canvas.h"

#include <math.h>
#include <string.h>

#include <new>

namespace cool {

// ------------------------------------------------------------------- Path

void Path::newOutline(Point p) {
  if (outlines_ >= kMaxOutlines) {
    full_ = true;
    return;
  }
  starts_[outlines_++] = count_;
  lineTo(p);
}

void Path::lineTo(Point p) {
  last_ = p;
  if (outlines_ == 0) starts_[outlines_++] = count_;  // lineTo without moveTo
  if (full_ || count_ >= kMaxPoints) return;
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

void Path::roundRect(Point c, float hw, float hh, float r) {
  clear();
  addRoundRect(c, hw, hh, r, false);
}

void Path::addRoundRect(Point c, float hw, float hh, float r, bool hole) {
  if (r > hw) r = hw;
  if (r > hh) r = hh;
  if (r < 0) r = 0;
  const float k = r - 0.5523f * r;  // control points, measured from the corner
  const float x0 = c.x - hw, x1 = c.x + hw, y0 = c.y - hh, y1 = c.y + hh;
  // Each corner is a curve {start, control, control, end}, going clockwise
  // from the top left.
  const Point corner[4][4] = {
      {{x0, y0 + r}, {x0, y0 + k}, {x0 + k, y0}, {x0 + r, y0}},
      {{x1 - r, y0}, {x1 - k, y0}, {x1, y0 + k}, {x1, y0 + r}},
      {{x1, y1 - r}, {x1, y1 - k}, {x1 - k, y1}, {x1 - r, y1}},
      {{x0 + r, y1}, {x0 + k, y1}, {x0, y1 - k}, {x0, y1 - r}},
  };
  const int segments = r < 5 ? 3 : r > 10 ? 6 : (int)(r * 0.6f);
  if (!hole) {
    newOutline(corner[0][0]);
    for (int i = 0; i < 4; i++) {
      if (i) lineTo(corner[i][0]);
      cubicTo(corner[i][1], corner[i][2], corner[i][3], segments);
    }
  } else {  // the same corners, backwards
    newOutline(corner[3][3]);
    for (int i = 3; i >= 0; i--) {
      if (i < 3) lineTo(corner[i][3]);
      cubicTo(corner[i][2], corner[i][1], corner[i][0], segments);
    }
  }
}

// ------------------------------------------------------------------- setup

void Canvas::release() {
  delete[] cells_;
  delete[] clipCells_;
  delete[] colors_;
  delete[] glow_;
  delete[] glowLine_;
  delete[] glowRow_;
  delete[] edges_;
  glowRow_ = nullptr;
  edges_ = nullptr;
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
  glowRow_ = new (std::nothrow) int16_t[gw_];
  edges_ = new (std::nothrow) EdgeList[2];
  if (!cells_ || !clipCells_ || !colors_ || !glow_ || !glowLine_ || !glowRow_ || !edges_) {
    release();
    return false;
  }
  fb_ = frame;
  drawn_ = changed_ = {0, 0, 0, 0};
  cleared_ = false;
  return true;
}

void Canvas::clear(Color c) {
  if (!fb_) return;
  const uint16_t v = toRgb565(c);
  // If the last clear was the same colour, only what was drawn since needs it.
  Box b = {0, 0, w_, h_};
  if (cleared_ && v == toRgb565(clearColor_)) b = drawn_;
  for (int y = b.y0; y < b.y1; y++) {
    uint16_t *px = fb_ + y * w_;
    for (int x = b.x0; x < b.x1; x++) px[x] = v;
  }
  join(changed_, b);
  drawn_ = {0, 0, 0, 0};
  cleared_ = true;
  clearColor_ = c;
}

void Canvas::join(Box &a, const Box &b) {
  if (b.x0 >= b.x1 || b.y0 >= b.y1) return;
  if (a.x0 >= a.x1 || a.y0 >= a.y1) {
    a = b;
    return;
  }
  if (b.x0 < a.x0) a.x0 = b.x0;
  if (b.y0 < a.y0) a.y0 = b.y0;
  if (b.x1 > a.x1) a.x1 = b.x1;
  if (b.y1 > a.y1) a.y1 = b.y1;
}

void Canvas::touch(int x0, int y0, int x1, int y1) {
  const Box b = {x0, y0, x1, y1};
  join(drawn_, b);
  join(changed_, b);
}

Rect Canvas::takeChanged() {
  const Box b = changed_;
  changed_ = {0, 0, 0, 0};
  if (b.x0 >= b.x1 || b.y0 >= b.y1) return {0, 0, 0, 0};
  return {b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0};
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
void Canvas::prepare(EdgeList &list, const Path &p, int shift) {
  list.count = list.next = list.actives = 0;
  for (int o = 0; o < p.outlines(); o++) {
    const int first = p.outlineStart(o), end = p.outlineEnd(o);
    if (end - first < 3) continue;
    int32_t ax = p[end - 1].x >> shift, ay = p[end - 1].y >> shift;
    for (int i = first; i < end; i++) {
      const int32_t bx = p[i].x >> shift, by = p[i].y >> shift;
      Edge e = {ax, ay, bx, by, 1};
      ax = bx;
      ay = by;
      if (e.y0 == e.y1) continue;
      if (e.y0 > e.y1) e = {e.x1, e.y1, e.x0, e.y0, -1};
      // insert, keeping the list sorted by top
      int k = list.count++;
      while (k > 0 && list.edge[k - 1].y0 > e.y0) {
        list.edge[k] = list.edge[k - 1];
        k--;
      }
      list.edge[k] = e;
    }
  }
}

void Canvas::coverRow(EdgeList &list, int y, int left, int n, int32_t *cells) {
  const int32_t rowTop = (int32_t)y * 256, rowEnd = rowTop + 256;
  // drop the edges that ended above this row, add the ones that start in it
  int kept = 0;
  for (int i = 0; i < list.actives; i++)
    if (list.edge[list.active[i]].y1 > rowTop) list.active[kept++] = list.active[i];
  list.actives = kept;
  for (; list.next < list.count && list.edge[list.next].y0 < rowEnd; list.next++)
    if (list.edge[list.next].y1 > rowTop) list.active[list.actives++] = (uint8_t)list.next;

  for (int i = 0; i < list.actives; i++) {
    const Edge &e = list.edge[list.active[i]];
    const int32_t x0 = e.x0, y0 = e.y0, x1 = e.x1, y1 = e.y1, dir = e.dir;
    // the part of the edge inside this row
    const int32_t ya = y0 < rowTop ? rowTop : y0, yb = y1 > rowEnd ? rowEnd : y1;
    int32_t xa = x0 + mulDiv(x1 - x0, ya - y0, y1 - y0);
    int32_t xb = x0 + mulDiv(x1 - x0, yb - y0, y1 - y0);
    if (xa > xb) { const int32_t t = xa; xa = xb; xb = t; }

    // share its height out over the pixels it passes through
    const int32_t height = yb - ya, span = xb - xa;
    int32_t used = 0, x = xa;
    // cells[] starts at cell `left`
    for (int cell = xa >> 8;; cell++) {
      const int32_t cellEnd = (cell + 1) * 256;
      const bool last = xb <= cellEnd;
      const int32_t xe = last ? xb : cellEnd;
      const int32_t upto = last ? height : mulDiv(height, xe - xa, span);
      const int32_t d = (upto - used) * dir;
      used = upto;
      const int c = cell - left;
      if (c < 0) {
        cells[0] += d * 256;
      } else if (c < n) {
        const int32_t right = d * ((x - cell * 256) + (xe - cell * 256)) / 2;
        cells[c] += d * 256 - right;
        cells[c + 1] += right;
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
  if (b.x0 >= b.x1 || b.y0 >= b.y1) return;
  touch(b.x0, b.y0, b.x1, b.y1);

  prepare(edges_[0], shape, 0);
  if (clip) prepare(edges_[1], *clip, 0);
  const int n = b.x1 - b.x0;
  const size_t rowBytes = (n + 2) * sizeof(int32_t);
  for (int y = b.y0; y < b.y1; y++) {
    memset(cells_, 0, rowBytes);
    coverRow(edges_[0], y, b.x0, n, cells_);
    if (clip) {
      memset(clipCells_, 0, rowBytes);
      coverRow(edges_[1], y, b.x0, n, clipCells_);
    }
    Color one;
    const bool flat = paint.flat(y, &one);
    const uint16_t one565 = toRgb565(one);
    if (!flat) paint.row(y, b.x0, b.x1, colors_);

    // Coverage only changes where an edge passes, so the pixels between two
    // edges share one alpha and are done as a run.
    uint16_t *px = fb_ + y * w_ + b.x0;
    int32_t sum = 0, clipSum = 0;
    for (int i = 0; i < n;) {
      sum += cells_[i];
      int32_t alpha = toAlpha(sum);
      int end = i + 1;
      if (clip) {
        clipSum += clipCells_[i];
        alpha = (alpha * toAlpha(clipSum)) >> 8;
        while (end < n && cells_[end] == 0 && clipCells_[end] == 0) end++;
      } else {
        while (end < n && cells_[end] == 0) end++;
      }
      if (alpha >= 256) {
        if (flat) {
          for (int k = i; k < end; k++) px[k] = one565;
        } else {
          for (int k = i; k < end; k++) px[k] = toRgb565(colors_[k]);
        }
      } else if (alpha > 0) {
        for (int k = i; k < end; k++) {
          const Color s = flat ? one : colors_[k];
          const Color d = fromRgb565(px[k]);
          px[k] = toRgb565({lerp8(d.r, s.r, alpha), lerp8(d.g, s.g, alpha), lerp8(d.b, s.b, alpha)});
        }
      }
      i = end;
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
  prepare(edges_[0], shape, 2);
  for (int y = b.y0; y < b.y1; y++) {
    memset(cells_, 0, (w_ + 2) * sizeof(int32_t));
    coverRow(edges_[0], y, 0, gw_, cells_);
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
  if (px0 >= px1 || py0 >= py1) return;
  touch(px0, py0, px1, py1);
  const int gs = x0 > 0 ? x0 - 1 : 0, ge = x1 < gw_ ? x1 : gw_ - 1;
  for (int y = py0; y < py1; y++) {
    int gy = (2 * y - 3) >> 3, fy = (2 * y - 3) & 7;
    if (gy < 0) { gy = 0; fy = 0; }
    const uint8_t *top = glow_ + gy * gw_, *bot = gy + 1 < gh_ ? top + gw_ : top;
    for (int g = gs; g <= ge; g++) glowRow_[g] = (int16_t)(top[g] * (8 - fy) + bot[g] * fy);
    for (int x = px0; x < px1; x++) {
      int gx = (2 * x - 3) >> 3, fx = (2 * x - 3) & 7;
      if (gx < 0) { gx = 0; fx = 0; }
      const int gx1 = gx + 1 < gw_ ? gx + 1 : gx;
      const int32_t v0 = glowRow_[gx], v1 = glowRow_[gx1];
      if ((v0 | v1) == 0) {  // no glow in this cell: skip its 4 pixels
        x = 4 * gx + 5;
        continue;
      }
      const int32_t a = (v0 * (8 - fx) + v1 * fx) >> 6;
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

}  // namespace cool
