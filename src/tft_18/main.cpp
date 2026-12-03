#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

/*
 * ==============================================================================
 * 1.8" TFT SPI 128x160 v1.1 Display Wiring with ESP32 (2A53N-ESP32 / DevKit V1)
 * ==============================================================================
 *
 *  Display Pin   | Label on PCB    | ESP32 Pin
 *  --------------+-----------------+------------------------------
 *  GND           | GND             | GND
 *  VCC           | VCC             | 3.3V or 5V (most boards have 3.3V regulator)
 *  SCL / SCK     | SCL / CLK       | GPIO 18 (Hardware VSPI SCK)
 *  SDA / MOSI    | SDA / DIN       | GPIO 23 (Hardware VSPI MOSI)
 *  RES / RST     | RES / RESET     | GPIO 4
 *  DC / RS / A0  | DC / RS / A0    | GPIO 2  (or GPIO 21)
 *  CS            | CS              | GPIO 5  (Hardware VSPI SS)
 *  BLK / LED     | BLK / LED / LEDA| 3.3V (or GPIO 15 for PWM brightness)
 * ==============================================================================
 */

#define TFT_CS 5
#define TFT_DC 2
#define TFT_RST 4

// Hardware SPI constructor: SCK is GPIO 18, MOSI is GPIO 23
Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);

// ── Test Screen Functions ─────────────────────────────────────────────────────

void drawColorBars()
{
  tft.fillScreen(ST77XX_BLACK);
  const uint16_t colors[] = {
      ST77XX_WHITE, ST77XX_YELLOW, ST77XX_CYAN, ST77XX_GREEN,
      ST77XX_MAGENTA, ST77XX_RED, ST77XX_BLUE, ST77XX_BLACK};

  int barW = tft.width() / 8;
  for (int i = 0; i < 8; i++)
  {
    tft.fillRect(i * barW, 0, barW, tft.height(), colors[i]);
  }
}

void drawCheckerboard(uint16_t c1, uint16_t c2, int cellSize = 16)
{
  tft.fillScreen(ST77XX_BLACK);
  for (int y = 0; y < tft.height(); y += cellSize)
  {
    for (int x = 0; x < tft.width(); x += cellSize)
    {
      bool even = ((x / cellSize) + (y / cellSize)) % 2 == 0;
      tft.fillRect(x, y, cellSize, cellSize, even ? c1 : c2);
    }
  }
}

void drawTextDemo()
{
  tft.fillScreen(ST77XX_BLACK);

  // Title Bar
  tft.fillRect(0, 0, tft.width(), 18, ST77XX_BLUE);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLUE);
  tft.setTextSize(1);
  tft.setCursor(4, 5);
  tft.print("1.8\" TFT 128x160 v1.1");

  // Body text
  tft.setTextColor(ST77XX_YELLOW, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(4, 25);
  tft.println("ESP32 Test Suite");

  tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
  tft.setCursor(4, 38);
  tft.printf("Res: %dx%d px\n", tft.width(), tft.height());

  tft.setTextColor(ST77XX_CYAN, ST77XX_BLACK);
  tft.setCursor(4, 50);
  tft.println("Driver: ST7735S");

  tft.setTextColor(ST77XX_ORANGE, ST77XX_BLACK);
  tft.setCursor(4, 62);
  tft.println("Bus: Hardware SPI");

  // Font Size Test
  tft.setTextColor(ST77XX_MAGENTA, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(4, 80);
  tft.println("Size 2 Text");

  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(3);
  tft.setCursor(4, 105);
  tft.println("ESP32");
}

void drawShapesDemo()
{
  tft.fillScreen(ST77XX_BLACK);

  // Circles
  tft.fillCircle(30, 30, 24, ST77XX_RED);
  tft.drawCircle(30, 30, 24, ST77XX_WHITE);

  // Rectangles
  tft.drawRect(65, 8, 55, 45, ST77XX_CYAN);
  tft.fillRect(72, 15, 41, 31, ST77XX_YELLOW);

  // Triangle
  tft.fillTriangle(10, 115, 60, 70, 110, 115, ST77XX_MAGENTA);
  tft.drawTriangle(10, 115, 60, 70, 110, 115, ST77XX_WHITE);

  // Rounded Rectangle
  tft.fillRoundRect(8, 125, tft.width() - 16, 26, 6, ST77XX_BLUE);
  tft.drawRoundRect(8, 125, tft.width() - 16, 26, 6, ST77XX_WHITE);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLUE);
  tft.setTextSize(1);
  tft.setCursor(20, 134);
  tft.print("Rounded Box OK");
}

void drawBouncingBallDemo()
{
  tft.fillScreen(ST77XX_BLACK);

  // Header
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(4, 4);
  tft.print("FPS / Animation Test");

  int x = tft.width() / 2;
  int y = tft.height() / 2;
  int vx = 3, vy = 2;
  const int r = 7;
  const int W = tft.width();
  const int H = tft.height();

  for (int frame = 0; frame < 150; frame++)
  {
    // Erase previous ball
    tft.fillCircle(x, y, r, ST77XX_BLACK);

    x += vx;
    y += vy;

    if (x - r <= 0 || x + r >= W)
    {
      vx = -vx;
      x += vx * 2;
    }
    if (y - r <= 15 || y + r >= H) // avoid header
    {
      vy = -vy;
      y += vy * 2;
    }

    // Draw new ball
    tft.fillCircle(x, y, r, ST77XX_GREEN);
    tft.drawCircle(x, y, r, ST77XX_WHITE);
    delay(15);
  }
}

// ── Test List ─────────────────────────────────────────────────────────────────

struct TestItem
{
  const char *name;
  void (*fn)();
  uint32_t delayMs;
};

const TestItem tests[] = {
    {"Text Demo", drawTextDemo, 3000},
    {"Color Bars", drawColorBars, 2500},
    {"Checkerboard", []
     { drawCheckerboard(ST77XX_WHITE, ST77XX_BLACK, 16); }, 2000},
    {"Geometric Shapes", drawShapesDemo, 3000},
    {"Animation / FPS", drawBouncingBallDemo, 500},
};
const int NUM_TESTS = sizeof(tests) / sizeof(tests[0]);

// ── Setup & Loop ──────────────────────────────────────────────────────────────

void setup()
{
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=================================");
  Serial.println(" 1.8\" TFT SPI (ST7735) Test");
  Serial.println("=================================");

  // Initialize ST7735S display:
  // Most 1.8" SPI v1.1 boards use INITR_BLACKTAB or INITR_REDTAB.
  // If you see screen borders shifted or colored noise on the edges, try:
  //   - INITR_REDTAB
  //   - INITR_GREENTAB
  //   - INITR_18BLACKTAB
  tft.initR(INITR_BLACKTAB);

  // Set orientation: 0 = Portrait, 1 = Landscape, 2 = Inverted Portrait, 3 = Inverted Landscape
  tft.setRotation(1); // Default to Landscape (160x128)
  tft.fillScreen(ST77XX_BLACK);

  // Splash Screen
  tft.setTextColor(ST77XX_GREEN, ST77XX_BLACK);
  tft.setTextSize(2);
  tft.setCursor(20, 45);
  tft.println("TFT READY!");

  tft.setTextSize(1);
  tft.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  tft.setCursor(20, 75);
  tft.println("Starting Diagnostic...");

  delay(2000);
}

void loop()
{
  for (int i = 0; i < NUM_TESTS; i++)
  {
    Serial.printf("[TFT] Running: %s (%d/%d)\n", tests[i].name, i + 1, NUM_TESTS);
    tests[i].fn();
    if (tests[i].delayMs > 0)
    {
      delay(tests[i].delayMs);
    }
  }
}
