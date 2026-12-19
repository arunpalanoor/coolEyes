# coolEyes

Expressive animated eyes for ESP32 displays: moods, blinking, glances and smooth
transitions, drawn with anti-aliased edges.

![The four moods in catEyes, drawn by the PC preview](extras/preview/preview.gif)

![The same moods in mangaEyes](extras/preview/preview_manga.gif)

![botEyes, outline look](extras/preview/preview_bot.gif)

![botEyes, visor look in cyan](extras/preview/preview_visor-cyan.gif)

The library does not talk to a display. It draws into an RGB565 framebuffer that
your sketch owns and sends to its own screen, so it works with any display
library. The core is plain C++ and also runs on a PC.

Status: version 0.1, three built-in styles (`catEyes`, `mangaEyes`, `botEyes`) and
four moods (`NEUTRAL`, `ANGRY`, `HAPPY`, `SLEEPY`).

Tested on Waveshare's ESP32-C6-LCD-1.9 with `catEyes`: 24 to 28 frames a second
(the example caps it at 30), taking 5 to 20 ms to draw and 3 to 10 ms to send a
frame. The other styles and the ESP32-C6-LCD-1.47 have not been tried on a board
yet.

## Install

In the Arduino IDE, open Tools > Manage Libraries, search for **coolEyes** and click
Install. When asked, also install GFX Library for Arduino, which the examples use to
drive the display.

Or download this repository as a zip and choose Sketch > Include Library > Add .ZIP
Library.

You need RAM for one full frame, 2 bytes per pixel: 108,800 bytes at 320x170.
The library allocates roughly another 12 kB at that size.

## Use

```cpp
#include <CoolEyes.h>

uint16_t frameBuffer[320 * 170];
CoolEyes eyes(320, 170);

void setup() {
  // ... start your display ...
  eyes.begin(frameBuffer);      // false if there is not enough memory
  eyes.setStyle(catEyes);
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

Sending a whole frame over SPI takes a while, so it is quicker to send only the
part that changed. `changedArea()` gives that rectangle after each `update()`; it
is empty when the eyes did not move, and then nothing needs sending. The board
example shows how. If you draw into the frame yourself, call `redrawAll()`.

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

- `ESP32_C6_LCD`: Waveshare's ESP32-C6-LCD-1.9 (320x170, touch) and ESP32-C6-LCD-1.47
  (320x172, no touch). Set `#define BOARD` to `19` or `147`; that one line picks the
  screen size, pins and offsets. Tap to change the mood (1.9 only). Needs "GFX Library
  for Arduino"; board settings are at the top of the sketch. It prints the frame rate,
  drawing time and sending time over serial. The 1.47 setup comes from Waveshare's
  documentation and has not been tried on that board.
- `CustomStyle`: the same boards (same `BOARD` line) with a small style of its own.

## Preview on a PC

```
python extras/preview/preview.py
```

This compiles the same `src/` code, runs it and writes
`extras/preview/preview.gif`. It needs Python with Pillow 10.1 or newer, and
either `g++`/`clang++` on the PATH or Docker running. With Docker, the first run
downloads a small Linux image and installs g++ in it.

`--style manga` previews mangaEyes (written to `preview_manga.gif`), `--style bot` and
`--style visor` the two botEyes looks (add a colour: `--style visor-cyan`), `--style dots`
the CustomStyle example (`preview_dots.gif`), `--size 240x240` tries another
screen, and `--sheet 0:60:2` also saves frames side by side for a closer look.

## Styles

Behaviour and looks are separate. `CoolEyes` decides what the face is doing; a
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
class MyStyle : public cool::Style {
 public:
  void draw(cool::Canvas &canvas, const cool::FaceState &face) const override {
    canvas.clear({255, 196, 92});
    cool::Path eye;
    eye.ellipse({160, 85}, 30, 40 * face.open[LEFT_EYE] + 2);
    canvas.fill(eye, cool::Color{50, 35, 45});
  }
};
```

Outlines are a `Path` (lines, curves, ellipses). `canvas.fill(shape, paint, &clip)`
draws only the part inside `clip`. That is how lids work: draw the eye through the
opening between them rather than painting lids over it, and any background will do.
`canvas.glow()` adds soft light, and a `Paint` subclass gives gradients.

If `draw()` does not use `face.timeMs`, add
`bool usesTime() const override { return false; }`: then frames that would look the
same as the last one are skipped, which saves a lot of time while the eyes are still.

[DotStyle.h](examples/CustomStyle/DotStyle.h) is a complete example that replaces
the whole eye when happy:

![The DotStyle example](extras/preview/preview_dots.gif)

The built-in styles are in [src/styles](src/styles), with one table row per mood.
`mangaEyes` takes any iris colour, for example
`const cool::MangaEyes greenEyes({60, 170, 110});`, and turns into `^ ^` arches
when happy by closing the round eyes first, so the swap never pops.

`botEyes` (outlined eyes with a moving pupil) and `botVisor` (scanline eyes behind a
glass visor) are white. For neon, make your own:
`const cool::BotEyes cyanBot(cool::kNeonCyan);` or
`const cool::BotEyes greenVisor(cool::kNeonGreen, cool::BotEyes::VISOR);`.
The colours are `kBotWhite`, `kNeonCyan`, `kNeonGreen`, `kNeonOrange`, or any `{r, g, b}`.

## Licence

MIT, see [LICENSE](LICENSE).
