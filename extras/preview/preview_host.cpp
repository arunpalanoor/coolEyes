// preview_host.cpp - runs the library on a PC and dumps its frames.
// Started by preview.py; see there.
//
//   preview_host <frames.raw> <labels.txt> <shadow|manga|dots> <width> <height>
//
// frames.raw gets width * height RGB565 pixels per frame, labels.txt one mood
// name per frame.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../../examples/CustomStyle/DotStyle.h"

static const int kFps = 30;

struct Cue {
  int ms;
  void (*act)(MoodyEyes &);
};

// Blinks come from auto-blink, as on the board. The glances are scripted so
// that every mood shows some.
static const Cue kScript[] = {
    {1300, [](MoodyEyes &e) { e.glance(-0.9f, 0, 800); }},
    {2700, [](MoodyEyes &e) { e.glance(0.8f, -0.4f, 700); }},
    {4200, [](MoodyEyes &e) { e.setMood(ANGRY); }},
    {5400, [](MoodyEyes &e) { e.glance(0.9f, 0.1f, 900); }},
    {6900, [](MoodyEyes &e) { e.glance(-0.8f, 0, 700); }},
    {8200, [](MoodyEyes &e) { e.setMood(HAPPY); }},
    {9500, [](MoodyEyes &e) { e.glance(-0.7f, -0.2f, 700); }},
    {10700, [](MoodyEyes &e) { e.glance(0.7f, -0.2f, 700); }},
    {12000, [](MoodyEyes &e) { e.setMood(SLEEPY); }},
    {14300, [](MoodyEyes &e) { e.glance(0.6f, 0.2f, 1200); }},
    {17600, [](MoodyEyes &e) { e.setMood(NEUTRAL); }},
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
  MoodyEyes eyes(w, h);
  if (!eyes.begin(frameBuffer.data())) return fprintf(stderr, "begin() failed\n"), 1;
  if (!strcmp(argv[3], "dots")) eyes.setStyle(dots);
  else if (!strcmp(argv[3], "manga")) eyes.setStyle(mangaEyes);
  else eyes.setStyle(shadowEyes);
  eyes.setAutoBlink(true);

  static const char *const kNames[MOOD_COUNT] = {"neutral", "angry", "happy", "sleepy"};
  size_t cue = 0;
  for (int i = 0; i * 1000 / kFps < kLengthMs; i++) {
    const int ms = i * 1000 / kFps;
    while (cue < sizeof(kScript) / sizeof(kScript[0]) && kScript[cue].ms <= ms) kScript[cue++].act(eyes);
    eyes.update(ms);
    fwrite(frameBuffer.data(), 2, frameBuffer.size(), frames);
    fprintf(labels, "%s\n", kNames[eyes.mood()]);
  }
  return (fclose(frames) | fclose(labels)) ? 1 : 0;
}
