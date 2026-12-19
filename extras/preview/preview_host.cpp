// preview_host.cpp - runs the library on a PC and dumps its frames.
// Started by preview.py; see there.
//
//   preview_host <frames.raw> <labels.txt> <cat|manga|bot|visor|dots>[-cyan|-green|-orange] <width> <height>
//
// frames.raw gets width * height RGB565 pixels per frame, labels.txt one mood
// name per frame.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../examples/CustomStyle/DotStyle.h"

static const int kFps = 30;

struct Cue {
  int ms;
  void (*act)(CoolEyes &);
};

// Blinks come from auto-blink, as on the board. The glances are scripted so
// that every mood shows some.
static const Cue kScript[] = {
    {1300, [](CoolEyes &e) { e.glance(-0.9f, 0, 800); }},
    {2700, [](CoolEyes &e) { e.glance(0.8f, -0.4f, 700); }},
    {4200, [](CoolEyes &e) { e.setMood(ANGRY); }},
    {5400, [](CoolEyes &e) { e.glance(0.9f, 0.1f, 900); }},
    {6900, [](CoolEyes &e) { e.glance(-0.8f, 0, 700); }},
    {8200, [](CoolEyes &e) { e.setMood(HAPPY); }},
    {9500, [](CoolEyes &e) { e.glance(-0.7f, -0.2f, 700); }},
    {10700, [](CoolEyes &e) { e.glance(0.7f, -0.2f, 700); }},
    {12000, [](CoolEyes &e) { e.setMood(SLEEPY); }},
    {14300, [](CoolEyes &e) { e.glance(0.6f, 0.2f, 1200); }},
    {17600, [](CoolEyes &e) { e.setMood(NEUTRAL); }},
};
static const int kLengthMs = 18600;

int main(int argc, char **argv) {
  if (argc != 6) return fprintf(stderr, "usage: preview_host frames labels style w h\n"), 2;
  const int w = atoi(argv[4]), h = atoi(argv[5]);
  if (w <= 0 || h <= 0) return fprintf(stderr, "bad size\n"), 2;
  FILE *frames = fopen(argv[1], "wb"), *labels = fopen(argv[2], "w");
  if (!frames || !labels) return fprintf(stderr, "cannot write output\n"), 1;

  std::vector<uint16_t> frameBuffer(w * h);
  DotStyle dots;
  CoolEyes eyes(w, h);
  if (!eyes.begin(frameBuffer.data())) return fprintf(stderr, "begin() failed\n"), 1;
  // bot and visor take a colour after a dash, e.g. visor-cyan
  const char *dash = strchr(argv[3], '-');
  const std::string name(argv[3], dash ? dash - argv[3] : strlen(argv[3]));
  cool::Color color = cool::kBotWhite;
  if (dash && !strcmp(dash, "-cyan")) color = cool::kNeonCyan;
  if (dash && !strcmp(dash, "-green")) color = cool::kNeonGreen;
  if (dash && !strcmp(dash, "-orange")) color = cool::kNeonOrange;
  const cool::BotEyes bot(color, name == "visor" ? cool::BotEyes::VISOR : cool::BotEyes::OUTLINE);
  if (name == "dots") eyes.setStyle(dots);
  else if (name == "manga") eyes.setStyle(mangaEyes);
  else if (name == "bot" || name == "visor") eyes.setStyle(bot);
  else eyes.setStyle(catEyes);
  eyes.setAutoBlink(true);

  static const char *const kNames[MOOD_COUNT] = {"neutral", "angry", "happy", "sleepy"};
  size_t cue = 0;
  long long drawNs = 0, frameCount = 0, sentPixels = 0, badFrames = 0, stillFrames = 0;
  // What a display would show if only changedArea() were sent each frame.
  std::vector<uint16_t> shown(w * h, 0);
  for (int i = 0; i * 1000 / kFps < kLengthMs; i++) {
    const int ms = i * 1000 / kFps;
    while (cue < sizeof(kScript) / sizeof(kScript[0]) && kScript[cue].ms <= ms) kScript[cue++].act(eyes);
    const auto t0 = std::chrono::steady_clock::now();
    eyes.update(ms);
    drawNs += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count();
    frameCount++;
    const cool::Rect r = eyes.changedArea();
    sentPixels += (long long)r.w * r.h;
    if (r.w == 0) stillFrames++;
    for (int y = r.y; y < r.y + r.h; y++)
      memcpy(&shown[y * w + r.x], &frameBuffer[y * w + r.x], r.w * sizeof(uint16_t));
    if (shown != frameBuffer) badFrames++;
    fwrite(frameBuffer.data(), 2, frameBuffer.size(), frames);
    fprintf(labels, "%s\n", kNames[eyes.mood()]);
  }
  // Only a rough guide: a PC is many times faster than an ESP32.
  fprintf(stderr, "drawing: %.3f ms a frame on this PC; %.0f%% of the screen sent on average\n",
          drawNs / 1e6 / (frameCount ? frameCount : 1), 100.0 * sentPixels / (frameCount ? frameCount : 1) / (w * h));
  fprintf(stderr, "%lld of %lld frames unchanged, not drawn or sent\n", stillFrames, frameCount);
  if (badFrames) {
    fprintf(stderr, "changedArea() missed a change in %lld frames\n", badFrames);
    return 1;
  }
  return (fclose(frames) | fclose(labels)) ? 1 : 0;
}
