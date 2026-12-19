// Style.h - what a style receives, and the one function it must provide.
#pragma once
#include "Canvas.h"

enum Mood : uint8_t { NEUTRAL, ANGRY, HAPPY, SLEEPY, MOOD_COUNT };

enum EyeSide : uint8_t { LEFT_EYE, RIGHT_EYE };  // as seen on the screen

namespace cool {

// Everything the behaviour side knows about this frame. All values are already
// smoothed. Nothing here says what an eye looks like: that is up to the style.
struct FaceState {
  // The mood asked for. Use it to swap in a completely different drawing.
  Mood mood;
  // How much of each mood to show, adding up to 1. During a change the old one
  // fades out while the new one fades in. Use it to blend shapes.
  float weight[MOOD_COUNT];
  // Per eye: 1 = as open as this mood gets, 0 = shut. Includes blinking.
  float open[2];
  // Where the eyes look: -1 .. 1, left to right and up to down.
  float gazeX, gazeY;
  // Milliseconds since begin(), for any movement the style adds itself.
  uint32_t timeMs;
};

// A style draws the whole face, background included, so it can do as it likes.
class Style {
 public:
  virtual ~Style() {}
  virtual void draw(Canvas &canvas, const FaceState &face) const = 0;
  // Return false if draw() uses only the face and not face.timeMs. Frames
  // that would come out the same are then not drawn again, which saves time.
  virtual bool usesTime() const { return true; }
};

}  // namespace cool
