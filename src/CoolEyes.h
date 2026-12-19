// coolEyes - expressive animated eyes for ESP32 displays.
// https://github.com/arunpalanoor/coolEyes   (MIT licence)
//
// This class is the behaviour: mood, blinking, gaze and smooth movement. What
// the eyes look like is decided by a style (see cool/Style.h). It draws into
// an RGB565 framebuffer; the sketch sends that to its own display.
#pragma once
#include "cool/Canvas.h"
#include "cool/Style.h"
#include "styles/BotEyes.h"
#include "styles/CatEyes.h"
#include "styles/MangaEyes.h"

class CoolEyes {
 public:
  CoolEyes(int width, int height) : w_(width), h_(height) {}

  // `frameBuffer` holds width * height pixels and must stay valid.
  // Returns false if there is not enough memory.
  bool begin(uint16_t *frameBuffer);

  // The style must outlive this object. The default is catEyes.
  void setStyle(const cool::Style &style) { style_ = &style; haveDrawn_ = false; }

  void setMood(Mood mood);
  Mood mood() const { return mood_; }

  // Where to look, -1 .. 1: x is left to right, y is up to down.
  void lookAt(float x, float y);
  // Look somewhere for a moment, then go back to the lookAt() position.
  void glance(float x, float y, uint32_t holdMs = 700);
  // Glance around at random times. Off by default.
  void setAutoGlance(bool on);

  // How wide the eyes are held open: 0 = shut, 1 = normal for the mood.
  void setOpenness(float open);
  void blink();
  void wink(EyeSide side);
  // Blink at random times. Off by default.
  void setAutoBlink(bool on);

  // Makes the random timing different on each run, e.g. setSeed(esp_random()).
  void setSeed(uint32_t seed) { random_ = seed ? seed : 1; }

  // Advance to the given time and draw one frame. Pass millis(). Movement is
  // based on time, so it runs at the same speed at any frame rate.
  void update(uint32_t nowMs);
  // The part of the frame that changed since the last call (w = 0 if none).
  // Sending only this to the display is much quicker than the whole frame.
  cool::Rect changedArea() { return canvas_.takeChanged(); }
  // Call after drawing into the frame yourself: the next frame redraws all of it.
  void redrawAll() { canvas_.invalidate(); haveDrawn_ = false; }

 private:
  // A value that glides to its target without overshooting.
  struct Glide {
    float value = 0, speed = 0, target = 0;
    void step(float dt, float quickness);
  };
  struct Blink {
    bool active = false;
    uint32_t start = 0;
    float slowness = 1;
  };

  void startBlink(EyeSide side);
  float lidOpening(Blink &b);
  float random(float from, float to);
  void scheduleBlink();
  void scheduleGlance(uint32_t delayMs);

  int w_, h_;
  cool::FaceState drawn_;  // the face of the last frame drawn
  bool haveDrawn_ = false;
  cool::Canvas canvas_;
  const cool::Style *style_ = &catEyes;

  Mood mood_ = NEUTRAL;
  Glide weight_[MOOD_COUNT];
  Glide gazeX_, gazeY_, open_;
  float homeX_ = 0, homeY_ = 0;
  Blink blink_[2];

  bool autoBlink_ = false, autoGlance_ = false, glancing_ = false;
  uint32_t nextBlink_ = 0, nextGlance_ = 0, glanceEnd_ = 0;

  bool started_ = false;
  uint32_t lastMs_ = 0;
  uint32_t now_ = 0;  // own clock, ms since begin()
  uint32_t random_ = 0x6D6F6F64;
};
