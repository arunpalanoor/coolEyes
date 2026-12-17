/*
 * moodyEyes with a style of your own: see DotStyle.h.
 *
 * Wired for the ESP32-C6-LCD-1.9. The ESP32_C6_LCD_1_9 example explains the
 * board settings; for another display, change the pins and the gfx line.
 */
#include <Arduino_GFX_Library.h>

#include "DotStyle.h"

#define LCD_BL 15  // backlight, on when LOW

const int W = 320, H = 170;

Arduino_DataBus *bus = new Arduino_HWSPI(6 /* DC */, 7 /* CS */, 5 /* SCLK */, 4 /* MOSI */);
Arduino_GFX *gfx = new Arduino_ST7789(bus, 14 /* RST */, 1 /* landscape */, true /* IPS */,
                                      170, 320, 35, 0, 35, 0);

uint16_t frameBuffer[W * H];
DotStyle dotStyle;
MoodyEyes eyes(W, H);

void setup() {
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, LOW);
  gfx->begin(80000000);
  eyes.begin(frameBuffer);
  eyes.setStyle(dotStyle);
  eyes.setAutoBlink(true);
  eyes.setAutoGlance(true);
}

void loop() {
  eyes.setMood((Mood)(millis() / 6000 % MOOD_COUNT));  // a new mood every 6 seconds
  eyes.update(millis());
  gfx->draw16bitRGBBitmap(0, 0, frameBuffer, W, H);
  delay(15);
}
