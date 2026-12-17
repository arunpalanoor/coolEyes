#include "MoodyEyes.h"

#include <math.h>

namespace {

// How each mood behaves, whatever the style.
struct Temper {
  float blinkSlowness;             // 1 = a normal, quick blink
  float blinkGapMin, blinkGapMax;  // seconds
  float glanceGapMin, glanceGapMax;
  float gazeQuickness;
  float droop;                     // how far the lids sink and recover by themselves
};

const Temper kTemper[MOOD_COUNT] = {
    /* NEUTRAL */ {1.0f, 2.0f, 5.5f, 0.8f, 2.6f, 48, 0},
    /* ANGRY   */ {0.9f, 3.0f, 7.0f, 1.0f, 3.0f, 60, 0},
    /* HAPPY   */ {1.0f, 1.8f, 4.5f, 0.8f, 2.2f, 48, 0},
    /* SLEEPY  */ {2.6f, 1.8f, 4.0f, 2.0f, 4.5f, 16, 0.45f},
};

// A normal blink takes 190 ms. The hold is longer than one frame at 30 fps, so
// the closed eye is always seen.
const float kCloseMs = 60, kHoldMs = 35, kReopenMs = 95;

const float kMoodQuickness = 13;  // a mood change takes about 0.4 s
const float kLidQuickness = 16;

float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

bool reached(uint32_t now, uint32_t when) { return (int32_t)(now - when) >= 0; }

}  // namespace

// Exact step of a critically damped spring: stable for any dt, and the result
// does not depend on the frame rate.
void MoodyEyes::Glide::step(float dt, float q) {
  const float off = value - target, push = (speed + q * off) * dt, decay = expf(-q * dt);
  value = target + (off + push) * decay;
  speed = (speed - q * push) * decay;
}

bool MoodyEyes::begin(uint16_t *frameBuffer) {
  for (int m = 0; m < MOOD_COUNT; m++) {
    weight_[m] = Glide();
    weight_[m].value = weight_[m].target = m == mood_ ? 1 : 0;
  }
  open_.value = open_.target = 1;
  started_ = false;
  now_ = 0;
  return canvas_.begin(frameBuffer, w_, h_);
}

void MoodyEyes::setMood(Mood mood) {
  if (mood >= MOOD_COUNT || mood == mood_) return;
  mood_ = mood;
  for (int m = 0; m < MOOD_COUNT; m++) weight_[m].target = m == mood ? 1 : 0;
}

void MoodyEyes::lookAt(float x, float y) {
  homeX_ = clampf(x, -1, 1);
  homeY_ = clampf(y, -1, 1);
  if (!glancing_) {
    gazeX_.target = homeX_;
    gazeY_.target = homeY_;
  }
}

void MoodyEyes::glance(float x, float y, uint32_t holdMs) {
  gazeX_.target = clampf(x, -1, 1);
  gazeY_.target = clampf(y, -1, 1);
  glancing_ = true;
  glanceEnd_ = now_ + holdMs;
}

void MoodyEyes::setAutoGlance(bool on) {
  if (on && !autoGlance_) scheduleGlance(0);
  autoGlance_ = on;
}

void MoodyEyes::setOpenness(float open) { open_.target = clampf(open, 0, 1); }

void MoodyEyes::startBlink(EyeSide side) {
  if (blink_[side].active) return;
  blink_[side].active = true;
  blink_[side].start = now_;
  blink_[side].slowness = kTemper[mood_].blinkSlowness;
}

void MoodyEyes::blink() {
  startBlink(LEFT_EYE);
  startBlink(RIGHT_EYE);
}

void MoodyEyes::wink(EyeSide side) {
  if (side > RIGHT_EYE) return;
  startBlink(side);
  blink_[side].slowness *= 1.8f;  // a wink at blink speed is easy to miss
}

void MoodyEyes::setAutoBlink(bool on) {
  if (on && !autoBlink_) scheduleBlink();
  autoBlink_ = on;
}

float MoodyEyes::random(float from, float to) {
  random_ ^= random_ << 13;
  random_ ^= random_ >> 17;
  random_ ^= random_ << 5;
  return from + (to - from) * (float)(random_ >> 8) / 16777216.0f;
}

void MoodyEyes::scheduleBlink() {
  const Temper &t = kTemper[mood_];
  nextBlink_ = now_ + (uint32_t)(1000 * random(t.blinkGapMin, t.blinkGapMax));
}

void MoodyEyes::scheduleGlance(uint32_t delayMs) {
  const Temper &t = kTemper[mood_];
  nextGlance_ = now_ + delayMs + (uint32_t)(1000 * random(t.glanceGapMin, t.glanceGapMax));
}

// 1 = not blinking, 0 = shut.
float MoodyEyes::lidOpening(Blink &b) {
  if (!b.active) return 1;
  float t = (now_ - b.start) / b.slowness;
  if (t < kCloseMs) {
    t /= kCloseMs;
    return 1 - t * t;  // speeds up as it shuts
  }
  t -= kCloseMs;
  if (t < kHoldMs) return 0;
  t -= kHoldMs;
  if (t < kReopenMs) {
    t /= kReopenMs;
    return t * t * (3 - 2 * t);
  }
  b.active = false;
  return 1;
}

void MoodyEyes::update(uint32_t nowMs) {
  if (!started_) {
    started_ = true;
    lastMs_ = nowMs;
  }
  uint32_t step = nowMs - lastMs_;
  lastMs_ = nowMs;
  if (step > 100) step = 100;  // after a long pause, carry on rather than jump
  now_ += step;
  const float dt = step / 1000.0f;

  if (autoBlink_ && reached(now_, nextBlink_)) {
    blink();
    scheduleBlink();
  }
  if (glancing_ && reached(now_, glanceEnd_)) {
    glancing_ = false;
    gazeX_.target = homeX_;
    gazeY_.target = homeY_;
  }
  if (autoGlance_ && !glancing_ && reached(now_, nextGlance_)) {
    const uint32_t hold = (uint32_t)random(500, 1500);
    // far enough from home to read as a glance, mostly sideways
    const float side = random(0, 1) < 0.5f ? -1.0f : 1.0f;
    glance(homeX_ + side * random(0.45f, 1), homeY_ + random(-0.5f, 0.5f), hold);
    scheduleGlance(hold);
  }

  moody::FaceState face;
  face.mood = mood_;
  face.timeMs = now_;
  float quickness = 0, droop = 0;
  for (int m = 0; m < MOOD_COUNT; m++) {
    weight_[m].step(dt, kMoodQuickness);
    face.weight[m] = weight_[m].value;
    quickness += face.weight[m] * kTemper[m].gazeQuickness;
    droop += face.weight[m] * kTemper[m].droop;
  }
  gazeX_.step(dt, quickness);
  gazeY_.step(dt, quickness);
  open_.step(dt, kLidQuickness);
  face.gazeX = gazeX_.value;
  face.gazeY = gazeY_.value;

  // Nodding off: sink slowly, then catch itself. One round takes 3.6 s.
  float nod = 1;
  if (droop > 0.001f) {
    const float t = (now_ % 3600) / 3600.0f;
    const float sink = t < 0.8f ? t / 0.8f : 1 - (t - 0.8f) / 0.2f;
    nod = 1 - droop * sink * sink * (3 - 2 * sink);
  }
  for (int i = 0; i < 2; i++)
    face.open[i] = clampf(open_.value * nod * lidOpening(blink_[i]), 0, 1);

  style_->draw(canvas_, face);
}
