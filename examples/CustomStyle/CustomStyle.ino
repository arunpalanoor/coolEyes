/*
 * coolEyes with a style of your own: see DotStyle.h.
 *
 * For Waveshare's ESP32-C6 LCD boards; set BOARD below. The ESP32_C6_LCD
 * example explains the Arduino IDE settings. For another display, change the
 * pins and the gfx line.
 */
#include <Arduino_GFX_Library.h>

#include "DotStyle.h"

// 19 = ESP32-C6-LCD-1.9, 147 = ESP32-C6-LCD-1.47
#define BOARD 19

#if BOARD == 19
const int W = 320, H = 170;
Arduino_DataBus *bus = new Arduino_ESP32SPI(6 /* DC */, 7 /* CS */, 5 /* SCLK */, 4 /* MOSI */);
Arduino_TFT *gfx = new Arduino_ST7789(bus, 14 /* RST */, 1 /* landscape */, true /* IPS */, H, W, 35, 0, 35, 0);
#define LCD_BL 15
#define BACKLIGHT_ON LOW
#elif BOARD == 147
const int W = 320, H = 172;
Arduino_DataBus *bus = new Arduino_ESP32SPI(15 /* DC */, 14 /* CS */, 7 /* SCLK */, 6 /* MOSI */);
Arduino_TFT *gfx = new Arduino_ST7789(bus, 21 /* RST */, 1 /* landscape */, true /* IPS */, H, W, 34, 0, 34, 0);
#define LCD_BL 22
#define BACKLIGHT_ON HIGH  // not confirmed: if the screen stays dark, try LOW
#else
#error "Set BOARD to 19 or 147"
#endif

uint16_t frameBuffer[W * H];
DotStyle dotStyle;
CoolEyes eyes(W, H);

// Send the part of the frame that changed (nothing if the eyes are still).
void show() {
  const cool::Rect r = eyes.changedArea();
  if (r.w == 0) return;
  gfx->startWrite();
  gfx->writeAddrWindow(r.x, r.y, r.w, r.h);
  for (int y = r.y; y < r.y + r.h; y++) bus->writePixels(frameBuffer + y * W + r.x, r.w);
  gfx->endWrite();
}

void setup() {
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, BACKLIGHT_ON);
  gfx->begin(80000000);
  eyes.begin(frameBuffer);
  eyes.setStyle(dotStyle);
  eyes.setAutoBlink(true);
  eyes.setAutoGlance(true);
}

void loop() {
  eyes.setMood((Mood)(millis() / 6000 % MOOD_COUNT));  // a new mood every 6 seconds
  eyes.update(millis());
  show();
  delay(15);
}
