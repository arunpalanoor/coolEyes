/*
 * moodyEyes on the ESP32-C6-LCD-1.9 (320x170 ST7789, CST816 touch)
 *
 * The eyes blink and glance around by themselves. The mood changes every
 * 8 seconds; tap the screen to change it right away.
 *
 * Arduino IDE setup
 *   Boards Manager : "esp32 by Espressif Systems" 3.x
 *   Board          : ESP32C6 Dev Module
 *   USB CDC On Boot: Enabled
 *   Flash Size     : 4MB
 *   Libraries      : moodyEyes, "GFX Library for Arduino"
 */
#include <Arduino_GFX_Library.h>
#include <MoodyEyes.h>
#include <Wire.h>
#include <esp_random.h>

// Display
#define LCD_MOSI 4
#define LCD_SCLK 5
#define LCD_DC 6
#define LCD_CS 7
#define LCD_RST 14
#define LCD_BL 15          // backlight, on when LOW
#define SPI_HZ 80000000    // drop to 40000000 if you see glitches
// Touch
#define I2C_SDA 18
#define I2C_SCL 8
#define TOUCH_ADDR 0x15

const int W = 320, H = 170;
const uint32_t FRAME_MS = 33;        // about 30 fps
const uint32_t MOOD_MS = 8000;

Arduino_DataBus *bus = new Arduino_HWSPI(LCD_DC, LCD_CS, LCD_SCLK, LCD_MOSI);
Arduino_GFX *gfx = new Arduino_ST7789(bus, LCD_RST, 1 /* landscape */, true /* IPS */,
                                      170, 320, 35, 0, 35, 0);

uint16_t frameBuffer[W * H];         // the eyes are drawn in here
MoodyEyes eyes(W, H);

bool touched() {
  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write((uint8_t)0x02);         // register 2: number of fingers
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)1) != 1) return false;
  return Wire.read() != 0;
}

void setup() {
  Serial.begin(115200);
  pinMode(LCD_BL, OUTPUT);
  digitalWrite(LCD_BL, LOW);
  Wire.begin(I2C_SDA, I2C_SCL, 400000);

  if (!gfx->begin(SPI_HZ) || !eyes.begin(frameBuffer)) {
    while (true) {
      Serial.println("display or memory setup failed");
      delay(1000);
    }
  }
  eyes.setSeed(esp_random());
  eyes.setStyle(shadowEyes);  // or mangaEyes
  eyes.setAutoBlink(true);
  eyes.setAutoGlance(true);
}

void loop() {
  static uint32_t nextFrame = millis(), moodSince = millis();
  static uint32_t statsSince = millis(), drawUs = 0, frames = 0;
  static bool wasTouched = false;

  const bool touch = touched();
  const bool tapped = touch && !wasTouched;
  wasTouched = touch;
  if (tapped || millis() - moodSince >= MOOD_MS) {
    eyes.setMood((Mood)((eyes.mood() + 1) % MOOD_COUNT));
    moodSince = millis();
  }

  const uint32_t t = micros();
  eyes.update(millis());                                  // draw the next frame
  drawUs += micros() - t;
  gfx->draw16bitRGBBitmap(0, 0, frameBuffer, W, H);       // send it to the display

  if (++frames == 150) {
    Serial.printf("%.1f fps, drawing takes %.1f ms\n", frames * 1000.0f / (millis() - statsSince),
                  drawUs / 1000.0f / frames);
    statsSince = millis();
    drawUs = frames = 0;
  }

  nextFrame += FRAME_MS;
  const int32_t spare = (int32_t)(nextFrame - millis());
  if (spare > 0) delay(spare);
  else nextFrame = millis();                              // running late: do not try to catch up
}
