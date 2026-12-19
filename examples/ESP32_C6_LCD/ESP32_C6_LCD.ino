/*
 * coolEyes on Waveshare's ESP32-C6 LCD boards
 *
 * The eyes blink and glance around by themselves. The mood changes every
 * 8 seconds; on boards with touch, tap the screen to change it right away.
 *
 * Arduino IDE setup
 *   Boards Manager : "esp32 by Espressif Systems" 3.x
 *   Board          : ESP32C6 Dev Module
 *   USB CDC On Boot: Enabled
 *   Flash Size     : 4MB
 *   Libraries      : coolEyes, "GFX Library for Arduino"
 */
#include <Arduino_GFX_Library.h>
#include <CoolEyes.h>
#include <Wire.h>
#include <esp_random.h>

// ---------------------------------------------------------------- your board
// 19  = ESP32-C6-LCD-1.9   (320 x 170, touch)
// 147 = ESP32-C6-LCD-1.47  (320 x 172, no touch). Not the Touch-LCD-1.47,
//       which has other pins and another display chip.
#define BOARD 19
// --------------------------------------------------------------------------

#if BOARD == 19
const int W = 320, H = 170;
#define LCD_MOSI 4
#define LCD_SCLK 5
#define LCD_DC 6
#define LCD_CS 7
#define LCD_RST 14
#define LCD_BL 15
#define BACKLIGHT_ON LOW
#define LCD_OFFSET 35      // the panel's first visible column
#define HAS_TOUCH 1
#define I2C_SDA 18
#define I2C_SCL 8
#define TOUCH_ADDR 0x15

#elif BOARD == 147
const int W = 320, H = 172;
#define LCD_MOSI 6
#define LCD_SCLK 7
#define LCD_DC 15
#define LCD_CS 14
#define LCD_RST 21
#define LCD_BL 22
#define BACKLIGHT_ON HIGH  // not confirmed: if the screen stays dark, try LOW
#define LCD_OFFSET 34
#define HAS_TOUCH 0

#else
#error "Set BOARD to 19 or 147"
#endif

#define SPI_HZ 80000000    // drop to 40000000 if you see glitches
const uint32_t FRAME_MS = 33;        // about 30 fps
const uint32_t MOOD_MS = 8000;

// Arduino_ESP32SPI talks to the SPI hardware directly, so it sends frames much
// faster than the generic Arduino_HWSPI.
Arduino_DataBus *bus = new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI);
Arduino_TFT *gfx = new Arduino_ST7789(bus, LCD_RST, 1 /* landscape */, true /* IPS */, H, W,
                                      LCD_OFFSET, 0, LCD_OFFSET, 0);

uint16_t frameBuffer[W * H];         // the eyes are drawn in here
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

bool touched() {
#if HAS_TOUCH
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write((uint8_t)0x02);         // register 2: number of fingers
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)1) != 1) return false;
  return Wire.read() != 0;
#else
  return false;
#endif
}

void setup() {
  Serial.begin(115200);
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, BACKLIGHT_ON);
#if HAS_TOUCH
  Wire.begin(I2C_SDA, I2C_SCL, 400000);
#endif

  if (!gfx->begin(SPI_HZ) || !eyes.begin(frameBuffer)) {
    while (true) {
      Serial.println("display or memory setup failed");
      delay(1000);
    }
  }
  eyes.setSeed(esp_random());
  eyes.setStyle(catEyes);  // or mangaEyes, botEyes, botVisor
  eyes.setAutoBlink(true);
  eyes.setAutoGlance(true);
}

void loop() {
  static uint32_t nextFrame = millis(), moodSince = millis();
  static uint32_t statsSince = millis(), drawUs = 0, sendUs = 0, frames = 0;
  static bool wasTouched = false;

  const bool touch = touched();
  const bool tapped = touch && !wasTouched;
  wasTouched = touch;
  if (tapped || millis() - moodSince >= MOOD_MS) {
    eyes.setMood((Mood)((eyes.mood() + 1) % MOOD_COUNT));
    moodSince = millis();
  }

  const uint32_t t0 = micros();
  eyes.update(millis());                                  // draw the next frame
  const uint32_t t1 = micros();
  show();                                                 // send it to the display
  drawUs += t1 - t0;
  sendUs += micros() - t1;

  if (++frames == 150) {
    Serial.printf("%.1f fps, drawing takes %.1f ms, sending %.1f ms\n",
                  frames * 1000.0f / (millis() - statsSince), drawUs / 1000.0f / frames,
                  sendUs / 1000.0f / frames);
    statsSince = millis();
    drawUs = sendUs = frames = 0;
  }

  nextFrame += FRAME_MS;
  const int32_t spare = (int32_t)(nextFrame - millis());
  if (spare > 0) delay(spare);
  else nextFrame = millis();                              // running late: do not try to catch up
}
