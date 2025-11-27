#include <Wire.h>
#include <SparkFun_ENS160.h>
#include <TFT_eSPI.h>
#include <Preferences.h>

// T-Display S3 pins
#define PIN_POWER_ON 15
#define I2C_SDA      17
#define I2C_SCL      18

// Screen dimensions
#define SCREEN_W 320
#define SCREEN_H 170

// Timing
#define WARMUP_TIME_MS     180000   // 3 minutes warmup
#define CALIBRATION_TIME_MS 172800000  // 48 hours for full calibration

// EMA filter coefficient (0.0-1.0, lower = more smoothing)
#define EMA_ALPHA 0.08f  // Strong smoothing

// Colors
#define COLOR_BG       0x0000  // Black
#define COLOR_TITLE    0x07FF  // Cyan
#define COLOR_LABEL    0x8410  // Gray
#define COLOR_VALUE    0xFFFF  // White
#define COLOR_GOOD     0x07E0  // Green
#define COLOR_MODERATE 0xFFE0  // Yellow
#define COLOR_BAD      0xFD20  // Orange
#define COLOR_DANGER   0xF800  // Red
#define COLOR_DARK     0x2104  // Dark gray for bar background
#define COLOR_CALIB    0xF81F  // Magenta for calibration indicator

SparkFun_ENS160 ens160;
TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);  // Sprite for double buffering
Preferences prefs;

// Timing variables
unsigned long startTime = 0;
unsigned long totalRuntime = 0;
bool warmupComplete = false;
bool calibrationComplete = false;

// Filtered values (EMA)
float filteredTvoc = 0;
float filteredEco2 = 400;
float filteredAqi = 1;
bool firstReading = true;

// Blink state for calibration
bool calibBlink = false;
unsigned long lastBlink = 0;

// Get color based on AQI level (1-5)
uint16_t getAqiColor(int aqi) {
  if (aqi <= 1) return COLOR_GOOD;
  if (aqi == 2) return COLOR_GOOD;
  if (aqi == 3) return COLOR_MODERATE;
  if (aqi == 4) return COLOR_BAD;
  return COLOR_DANGER;
}

// Get AQI description (short versions to fit screen)
const char* getAqiStatus(int aqi) {
  switch (aqi) {
    case 1: return "Great";
    case 2: return "Good";
    case 3: return "Fair";
    case 4: return "Poor";
    case 5: return "Bad!";
    default: return "---";
  }
}

const char* getRecommendation(int aqi, int eco2) {
  if (aqi >= 4 || eco2 > 1500) return "Open windows!";
  if (aqi == 3 || eco2 > 1000) return "Consider ventilation";
  if (eco2 > 800) return "Air is getting stale";
  return "Air quality is fine";
}

// Get CO2 color based on level
uint16_t getCo2Color(int eco2) {
  if (eco2 < 800) return COLOR_GOOD;
  if (eco2 < 1200) return COLOR_MODERATE;
  if (eco2 < 1500) return COLOR_BAD;
  return COLOR_DANGER;
}

// Get TVOC color
uint16_t getTvocColor(int tvoc) {
  if (tvoc < 220) return COLOR_GOOD;
  if (tvoc < 660) return COLOR_MODERATE;
  if (tvoc < 2200) return COLOR_BAD;
  return COLOR_DANGER;
}

// Draw a horizontal bar gauge on sprite
void drawBar(TFT_eSprite* s, int x, int y, int w, int h, float percent, uint16_t color) {
  s->fillRoundRect(x, y, w, h, 3, COLOR_DARK);
  int fillW = (int)(w * percent);
  if (fillW > 0) {
    s->fillRoundRect(x, y, fillW, h, 3, color);
  }
}

// Draw segmented AQI indicator (5 segments) on sprite
void drawAqiGauge(TFT_eSprite* s, int x, int y, int aqi) {
  int segW = 18;
  int segH = 12;
  int gap = 3;

  uint16_t colors[5] = {COLOR_GOOD, COLOR_GOOD, COLOR_MODERATE, COLOR_BAD, COLOR_DANGER};

  for (int i = 0; i < 5; i++) {
    uint16_t col = (i < aqi) ? colors[i] : COLOR_DARK;
    s->fillRoundRect(x + i * (segW + gap), y, segW, segH, 2, col);
  }
}

// Draw warmup progress screen to sprite (no flicker)
void drawWarmupScreen(TFT_eSprite* s, float progress) {
  s->fillSprite(COLOR_BG);

  s->setTextColor(COLOR_TITLE, COLOR_BG);
  s->setTextSize(2);
  s->setCursor(50, 30);
  s->print("Sensor Warming Up");

  int barX = 40;
  int barY = 80;
  int barW = 240;
  int barH = 20;
  s->fillRoundRect(barX, barY, barW, barH, 5, COLOR_DARK);

  int fillW = (int)(barW * progress);
  if (fillW > 0) {
    uint16_t col = (progress < 0.5f) ? COLOR_TITLE : COLOR_GOOD;
    s->fillRoundRect(barX, barY, fillW, barH, 5, col);
  }

  s->setTextColor(COLOR_VALUE, COLOR_BG);
  s->setTextSize(2);
  s->setCursor(140, 110);
  s->printf("%d%%", (int)(progress * 100));

  int remainingSec = (int)((WARMUP_TIME_MS * (1.0f - progress)) / 1000);
  s->setTextSize(1);
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setCursor(100, 135);
  s->printf("Time remaining: %d:%02d", remainingSec / 60, remainingSec % 60);

  s->setCursor(60, 150);
  s->print("Please wait for accurate readings...");
}

// Apply EMA filter
float applyEMA(float current, float previous, float alpha) {
  return alpha * current + (1.0f - alpha) * previous;
}

// Save runtime to flash
void saveRuntime() {
  unsigned long currentSession = millis() - startTime;
  prefs.putULong("runtime", totalRuntime + currentSession);
}

// Load runtime from flash
void loadRuntime() {
  totalRuntime = prefs.getULong("runtime", 0);
}

// Draw main screen to sprite (no flicker!)
void drawMainScreen(TFT_eSprite* s, int aqi, int tvoc, int eco2, unsigned long totalTime) {
  s->fillSprite(COLOR_BG);

  // === LEFT SIDE: AQI Display ===

  // AQI Label
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setTextSize(1);
  s->setCursor(10, 8);
  s->print("AIR QUALITY INDEX");

  // AQI Value - large
  s->setTextSize(6);
  s->setTextColor(getAqiColor(aqi), COLOR_BG);
  s->setCursor(30, 25);
  s->printf("%d", aqi);

  // AQI Status text
  s->setTextSize(2);
  s->setCursor(75, 40);
  s->print(getAqiStatus(aqi));

  // AQI Gauge (5 segments)
  drawAqiGauge(s, 10, 80, aqi);

  // Scale labels
  s->setTextSize(1);
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setCursor(10, 95);
  s->print("1");
  s->setCursor(95, 95);
  s->print("5");

  // Recommendation
  s->setTextColor(getAqiColor(aqi), COLOR_BG);
  s->setTextSize(1);
  s->setCursor(10, 115);
  s->print(getRecommendation(aqi, eco2));

  // Calibration indicator (if not complete)
  if (!calibrationComplete) {
    float calibProgress = min(1.0f, (float)totalTime / CALIBRATION_TIME_MS);
    int calibPercent = (int)(calibProgress * 100);

    // Blinking asterisk
    if (calibBlink) {
      s->setTextColor(COLOR_CALIB, COLOR_BG);
      s->setTextSize(1);
      s->setCursor(10, 138);
      s->print("*");
    }

    // Calibration text with percentage
    s->setTextColor(COLOR_CALIB, COLOR_BG);
    s->setTextSize(1);
    s->setCursor(18, 138);
    s->printf("CALIB: %d%%", calibPercent);

    // Mini progress bar
    int barW = 100;
    int barH = 6;
    int barX = 10;
    int barY = 152;
    s->fillRoundRect(barX, barY, barW, barH, 2, COLOR_DARK);
    int fillW = (int)(barW * calibProgress);
    if (fillW > 0) {
      s->fillRoundRect(barX, barY, fillW, barH, 2, COLOR_CALIB);
    }
  }

  // === Divider ===
  s->drawLine(155, 10, 155, 160, COLOR_LABEL);

  // === RIGHT SIDE: TVOC and eCO2 ===

  // --- TVOC ---
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setTextSize(1);
  s->setCursor(165, 8);
  s->print("TVOC (Volatile Compounds)");

  s->setTextColor(getTvocColor(tvoc), COLOR_BG);
  s->setTextSize(2);
  s->setCursor(165, 22);
  s->printf("%d", tvoc);
  s->setTextSize(1);
  s->setCursor(230, 28);
  s->print("ppb");

  // TVOC Bar
  float tvocPercent = min(1.0f, tvoc / 2200.0f);
  drawBar(s, 165, 45, 145, 10, tvocPercent, getTvocColor(tvoc));

  // TVOC scale
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setTextSize(1);
  s->setCursor(165, 58);
  s->print("0");
  s->setCursor(285, 58);
  s->print("2k+");

  // --- eCO2 ---
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setTextSize(1);
  s->setCursor(165, 75);
  s->print("eCO2 (Carbon Dioxide)");

  s->setTextColor(getCo2Color(eco2), COLOR_BG);
  s->setTextSize(2);
  s->setCursor(165, 89);
  s->printf("%d", eco2);
  s->setTextSize(1);
  s->setCursor(230, 95);
  s->print("ppm");

  // eCO2 Bar
  float co2Percent = min(1.0f, max(0.0f, (eco2 - 400) / 1600.0f));
  drawBar(s, 165, 112, 145, 10, co2Percent, getCo2Color(eco2));

  // eCO2 scale
  s->setTextColor(COLOR_LABEL, COLOR_BG);
  s->setTextSize(1);
  s->setCursor(165, 125);
  s->print("400");
  s->setCursor(280, 125);
  s->print("2k+");

  // --- Status indicator ---
  s->setCursor(165, 145);
  if (eco2 < 800) {
    s->setTextColor(COLOR_GOOD, COLOR_BG);
    s->print("Fresh air");
  } else if (eco2 < 1000) {
    s->setTextColor(COLOR_MODERATE, COLOR_BG);
    s->print("Getting stale");
  } else if (eco2 < 1500) {
    s->setTextColor(COLOR_BAD, COLOR_BG);
    s->print("Needs ventilation");
  } else {
    s->setTextColor(COLOR_DANGER, COLOR_BG);
    s->print("OPEN WINDOWS!");
  }
}

void setup() {
  pinMode(PIN_POWER_ON, OUTPUT);
  digitalWrite(PIN_POWER_ON, HIGH);

  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);

  prefs.begin("airquality", false);
  loadRuntime();

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(COLOR_BG);

  // Create sprite for double buffering (full screen)
  spr.createSprite(SCREEN_W, SCREEN_H);
  spr.setSwapBytes(true);

  // Splash screen
  tft.setTextColor(COLOR_TITLE, COLOR_BG);
  tft.setTextSize(2);
  tft.setCursor(50, 60);
  tft.print("Air Quality Monitor");
  tft.setTextSize(1);
  tft.setCursor(100, 90);
  tft.print("Initializing sensor...");

  if (!ens160.begin()) {
    tft.fillScreen(COLOR_BG);
    tft.setTextColor(COLOR_DANGER, COLOR_BG);
    tft.setTextSize(2);
    tft.setCursor(40, 70);
    tft.print("ENS160 NOT FOUND!");
    while (1) delay(1000);
  }

  ens160.setOperatingMode(SFE_ENS160_STANDARD);
  startTime = millis();

  calibrationComplete = (totalRuntime >= CALIBRATION_TIME_MS);

  tft.fillScreen(COLOR_BG);
  tft.setTextColor(COLOR_TITLE, COLOR_BG);
  tft.setTextSize(1);
  tft.setCursor(80, 60);
  tft.print("Sensor detected!");

  if (calibrationComplete) {
    tft.setTextColor(COLOR_GOOD, COLOR_BG);
    tft.setCursor(70, 80);
    tft.print("Calibration complete");
  } else {
    tft.setTextColor(COLOR_CALIB, COLOR_BG);
    tft.setCursor(50, 80);
    unsigned long remainingHours = (CALIBRATION_TIME_MS - totalRuntime) / 3600000;
    tft.printf("Calibration: ~%lu hours remaining", remainingHours);
  }

  delay(5000);
}

void loop() {
  unsigned long currentTime = millis();
  unsigned long sessionTime = currentTime - startTime;

  // === WARMUP PHASE ===
  if (!warmupComplete) {
    float progress = (float)sessionTime / WARMUP_TIME_MS;
    if (progress >= 1.0f) {
      warmupComplete = true;
    } else {
      drawWarmupScreen(&spr, progress);
      spr.pushSprite(0, 0);
      delay(100);
      return;
    }
  }

  // === UPDATE CALIBRATION STATUS ===
  unsigned long totalTime = totalRuntime + sessionTime;
  if (!calibrationComplete && totalTime >= CALIBRATION_TIME_MS) {
    calibrationComplete = true;
    saveRuntime();
  }

  // Update blink state
  if (currentTime - lastBlink > 500) {
    calibBlink = !calibBlink;
    lastBlink = currentTime;
  }

  // Save runtime periodically (every 5 minutes)
  static unsigned long lastSave = 0;
  if (currentTime - lastSave > 300000) {
    saveRuntime();
    lastSave = currentTime;
  }

  // === READ AND FILTER SENSOR DATA ===
  int rawAqi = ens160.getAQI();
  int rawTvoc = ens160.getTVOC();
  int rawEco2 = ens160.getECO2();

  if (firstReading) {
    filteredAqi = rawAqi;
    filteredTvoc = rawTvoc;
    filteredEco2 = rawEco2;
    firstReading = false;
  } else {
    filteredAqi = applyEMA(rawAqi, filteredAqi, EMA_ALPHA);
    filteredTvoc = applyEMA(rawTvoc, filteredTvoc, EMA_ALPHA);
    filteredEco2 = applyEMA(rawEco2, filteredEco2, EMA_ALPHA);
  }

  int aqi = constrain((int)(filteredAqi + 0.5f), 1, 5);
  int tvoc = (int)(filteredTvoc + 0.5f);
  int eco2 = (int)(filteredEco2 + 0.5f);

  // === DRAW TO SPRITE (no flicker) ===
  drawMainScreen(&spr, aqi, tvoc, eco2, totalTime);

  // === PUSH SPRITE TO DISPLAY (single transfer) ===
  spr.pushSprite(0, 0);

  delay(500);  // Update twice per second for smoother display
}
