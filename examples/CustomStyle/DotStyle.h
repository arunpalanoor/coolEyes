// DotStyle.h - a small coolEyes style of its own.
//
// A cute round face on a coloured background: big shiny eyes close together,
// pink cheeks and a little mouth. When happy, the whole eye is replaced by an
// arch.
#pragma once
#include <CoolEyes.h>
#include <math.h>

class DotStyle : public cool::Style {
 public:
  // This style does not animate by itself, so unchanged frames can be skipped.
  bool usesTime() const override { return false; }

  void draw(cool::Canvas &canvas, const cool::FaceState &face) const override {
    using cool::Color;
    using cool::Path;
    const Color background = {255, 204, 92}, ink = {58, 36, 46}, white = {255, 255, 255};
    const Color cheek = {255, 148, 112}, tongue = {240, 92, 92};
    const float angry = face.weight[ANGRY], happy = face.weight[HAPPY], sleepy = face.weight[SLEEPY];

    // Designed for 320 x 170 and scaled to fit.
    const float sx = canvas.width() / 320.0f, sy = canvas.height() / 170.0f, u = sx < sy ? sx : sy;
    const float faceX = canvas.width() / 2.0f + face.gazeX * 12 * u;
    const float faceY = canvas.height() / 2.0f + face.gazeY * 10 * u;
    canvas.clear(background);

    for (int i = 0; i < 2; i++) {
      const float side = i == LEFT_EYE ? -1.0f : 1.0f;  // towards the outside of the face
      const float x = faceX + side * 41 * u, y = faceY - 10 * u;
      Path shape;

      shape.ellipse({faceX + side * 82 * u, y + 37 * u}, 15 * u, 8.5f * u);
      canvas.fill(shape, cheek);

      if (face.mood == HAPPY) {  // a different drawing, not a bent version of the round eye
        shape.moveTo({x - 27 * u, y + 13 * u});
        shape.cubicTo({x - 20 * u, y - 31 * u}, {x + 20 * u, y - 31 * u}, {x + 27 * u, y + 13 * u});
        shape.cubicTo({x + 14 * u, y - 13 * u}, {x - 14 * u, y - 13 * u}, {x - 27 * u, y + 13 * u});
        canvas.fill(shape, ink);
        continue;
      }

      // A blink squashes the eye flat.
      const float open = face.open[i];
      const float rx = (30 - 3 * open) * u, ry = (3 + 33 * open) * u;

      // Mood lids: only draw what shows below a slanted edge, rounded when
      // sleepy. Nothing is painted over, so any background works.
      const float lid = y - ry + 2 * ry * (0.22f * angry + 0.46f * sleepy);
      const float slant = (9 * angry - 5 * sleepy) * open * u;  // + lowers the inner end
      Path opening;
      opening.moveTo({x - side * 34 * u, lid + slant});
      const float round = 16 * sleepy * open * u;
      opening.cubicTo({x - side * 14 * u, lid - round}, {x + side * 14 * u, lid - round},
                      {x + side * 34 * u, lid - slant});
      opening.lineTo({x + side * 34 * u, y + 40 * u});
      opening.lineTo({x - side * 34 * u, y + 40 * u});

      shape.ellipse({x, y}, rx, ry);
      canvas.fill(shape, ink, &opening);

      // Two lights, the big one kept below the lid. They go out as the eye shuts.
      const float big = 10.5f * open * (1 - 0.45f * sleepy) * u;
      float lightY = y - 0.38f * ry;
      const float highest = lid + fabsf(slant) - 0.6f * round + big + 2 * u;
      if (angry + sleepy > 0.01f && lightY < highest) lightY = highest;
      shape.ellipse({x - 9 * u, lightY}, big * 0.85f, big);
      canvas.fill(shape, white, &opening);
      shape.ellipse({x + 9 * u, y + 0.45f * ry}, 4.5f * open * u, 5 * open * u);
      canvas.fill(shape, white, &opening);
    }

    // The mouth: two curves with the same ends. Happy drops the lower one.
    const float w = (9 + 7 * happy - 2 * sleepy) * u, y = faceY + 31 * u;
    const float upper = (8 - 14 * angry - 4 * happy - 5 * sleepy) * u;
    const float lower = upper + (4 + 22 * happy) * u;
    Path mouth, inside;
    mouth.moveTo({faceX - w, y});
    mouth.cubicTo({faceX - w * 0.5f, y + upper}, {faceX + w * 0.5f, y + upper}, {faceX + w, y});
    mouth.cubicTo({faceX + w * 0.8f, y + lower}, {faceX - w * 0.8f, y + lower}, {faceX - w, y});
    canvas.fill(mouth, ink);
    inside.ellipse({faceX, y + 21 * u}, 10 * u * happy, 8 * u * happy);
    canvas.fill(inside, tongue, &mouth);
  }
};
