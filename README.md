# moodyEyes

Expressive animated eyes for ESP32 displays: moods, blinking, glances and smooth
transitions, drawn with anti-aliased edges.

![The four moods, drawn by the PC preview](extras/preview/preview.gif)

![The same moods in mangaEyes](extras/preview/preview_manga.gif)

The library does not talk to a display. It draws into an RGB565 framebuffer that
your sketch owns and sends to its own screen, so it works with any display
library. The core is plain C++ and also runs on a PC.

Status: version 0.1, two built-in styles (`shadowEyes`, `mangaEyes`) and four moods (`NEUTRAL`,
`ANGRY`, `HAPPY`, `SLEEPY`). Tried on an ESP32-C6-LCD-1.9 board; other boards and
displays are untested.

## Install

Not in the Arduino Library Manager yet. Download this repository as a zip, then in
the Arduino IDE choose Sketch > Include Library > Add .ZIP Library.

You need RAM for one full frame, 2 bytes per pixel: 108,800 bytes at 320x170.
The library allocates roughly another 8 kB at that size.

## Use

```cpp
#include <MoodyEyes.h>

uint16_t frameBuffer[320 * 170];
MoodyEyes eyes(320, 170);

void setup() {
  // ... start your display ...
  eyes.begin(frameBuffer);      // false if there is not enough memory
  eyes.setStyle(shadowEyes);
  eyes.setAutoBlink(true);
  eyes.setAutoGlance(true);
  eyes.setMood(ANGRY);
}

void loop() {
  eyes.update(millis());        // draws one frame
  // ... send frameBuffer to your display, for example with Arduino_GFX:
  // gfx->draw16bitRGBBitmap(0, 0, frameBuffer, 320, 170);
}
```

| Call | What it does |
|---|---|
| `setMood(mood)` | Changes the mood, blending over about 0.4 s |
| `lookAt(x, y)` | Looks there and stays; -1 to 1, left to right and up to down |
| `glance(x, y, ms)` | Looks there for a moment, then returns |
| `blink()`, `wink(LEFT_EYE)` | Once, now |
| `setOpenness(0..1)` | Holds the lids partly or fully shut |
| `setAutoBlink(on)`, `setAutoGlance(on)` | Does it at random times; both start off |
| `setSeed(n)` | Different random timing each run, e.g. `esp_random()` |

A blink takes 0.19 s; sleepy blinks are slower on purpose. Movement follows the
time you pass to `update()`, so its speed does not depend on the frame rate.

## Examples

- `ESP32_C6_LCD_1_9`: the ESP32-C6-LCD-1.9 board (320x170 ST7789, touch). Tap to
  change the mood. Needs "GFX Library for Arduino"; board settings are at the top
  of the sketch. It prints the frame rate and drawing time over serial.
- `CustomStyle`: the same board with a small style of its own.

## Preview on a PC

```
python extras/preview/preview.py
```

This compiles the same `src/` code, runs it and writes
`extras/preview/preview.gif`. It needs Python with Pillow 10.1 or newer, and
either `g++`/`clang++` on the PATH or Docker running. With Docker, the first run
downloads a small Linux image and installs g++ in it.

`--style manga` previews mangaEyes (written to `preview_manga.gif`), `--style dots`
the CustomStyle example (`preview_dots.gif`), `--size 240x240` tries another
screen, and `--sheet 0:60:2` also saves frames side by side for a closer look.

## Styles

Behaviour and looks are separate. `MoodyEyes` decides what the face is doing; a
style decides what that looks like. Each frame the style gets a `FaceState`:

| Field | Meaning |
|---|---|
| `mood` | The current mood, for swapping in a different drawing |
| `weight[mood]` | How much of each mood to show (sums to 1), for blending shapes |
| `open[eye]` | 1 = as open as this mood gets, 0 = shut; blinks included |
| `gazeX`, `gazeY` | Where the eyes look, -1 to 1 |
| `timeMs` | A clock, for movement of the style's own |

A style is one class with one function, and it draws everything, background
included:

```cpp
class MyStyle : public moody::Style {
 public:
  void draw(moody::Canvas &canvas, const moody::FaceState &face) const override {
    canvas.clear({255, 196, 92});
    moody::Path eye;
    eye.ellipse({160, 85}, 30, 40 * face.open[LEFT_EYE] + 2);
    canvas.fill(eye, moody::Color{50, 35, 45});
  }
};
```

Outlines are a `Path` (lines, curves, ellipses). `canvas.fill(shape, paint, &clip)`
draws only the part inside `clip`. That is how lids work: draw the eye through the
opening between them rather than painting lids over it, and any background will do.
`canvas.glow()` adds soft light, and a `Paint` subclass gives gradients.

[DotStyle.h](examples/CustomStyle/DotStyle.h) is a complete example that replaces
the whole eye when happy:

![The DotStyle example](extras/preview/preview_dots.gif)

The built-in styles are in [src/styles](src/styles), with one table row per mood.
`mangaEyes` takes any iris colour, for example
`const moody::MangaEyes greenEyes({60, 170, 110});`, and turns into `^ ^` arches
when happy by closing the round eyes first, so the swap never pops.

## Licence

MIT, see [LICENSE](LICENSE).
