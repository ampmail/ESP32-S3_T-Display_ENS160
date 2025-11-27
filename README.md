# ESP32-S3 Air Quality Monitor

Indoor air quality monitor based on LilyGo T-Display S3 and ENS160 sensor.

![Version](https://img.shields.io/badge/version-1.0.0-blue)
![Platform](https://img.shields.io/badge/platform-ESP32--S3-green)
![License](https://img.shields.io/badge/license-MIT-lightgrey)

## Features

- **AQI (Air Quality Index)** - 5-level scale with color coding
- **TVOC (Total Volatile Organic Compounds)** - measured in ppb
- **eCO2 (Equivalent CO2)** - measured in ppm
- Visual gauges and progress bars
- Context-aware recommendations
- 3-minute sensor warmup with progress indicator
- 48-hour calibration tracking (persisted to flash)
- EMA (Exponential Moving Average) filtering for smooth readings
- Flicker-free display using double buffering (TFT_eSprite)

## Hardware

### Components

| Component | Model |
|-----------|-------|
| Microcontroller | LilyGo T-Display S3 (ESP32-S3) |
| Display | ST7789 320x170 TFT (parallel 8-bit) |
| Sensor | ENS160 Air Quality Sensor |

### Wiring

Connect ENS160 sensor to T-Display S3 via I2C:

| ENS160 | T-Display S3 |
|--------|--------------|
| VCC | 3.3V |
| GND | GND |
| SDA | GPIO 17 |
| SCL | GPIO 18 |

## Software Requirements

- [PlatformIO](https://platformio.org/) (VS Code extension recommended)
- Python 3.x with `intelhex` module (`pip install intelhex`)

## Installation

1. Clone this repository:
   ```bash
   git clone https://github.com/yourusername/esp32-s3-airquality.git
   cd esp32-s3-airquality
   ```

2. Open in VS Code with PlatformIO extension

3. Build and upload:
   ```bash
   pio run -t upload
   ```

## Configuration

Key settings in `src/main.cpp`:

```cpp
#define WARMUP_TIME_MS      180000      // 3 minutes warmup
#define CALIBRATION_TIME_MS 172800000   // 48 hours calibration
#define EMA_ALPHA           0.08f       // Filter smoothing (lower = smoother)
```

## Air Quality Levels

### AQI Scale (1-5)

| Level | Status | Color | Description |
|-------|--------|-------|-------------|
| 1 | Great | Green | Excellent air quality |
| 2 | Good | Green | Good air quality |
| 3 | Fair | Yellow | Moderate, sensitive groups may be affected |
| 4 | Poor | Orange | Unhealthy, ventilation recommended |
| 5 | Bad! | Red | Very unhealthy, immediate action needed |

### eCO2 Thresholds

| Range (ppm) | Status | Action |
|-------------|--------|--------|
| < 800 | Fresh air | None needed |
| 800-1000 | Getting stale | Consider ventilation |
| 1000-1500 | Needs ventilation | Open windows |
| > 1500 | High CO2 | Immediate ventilation required |

### TVOC Thresholds

| Range (ppb) | Status |
|-------------|--------|
| < 220 | Good |
| 220-660 | Moderate |
| 660-2200 | Poor |
| > 2200 | Unhealthy |

## Calibration

The ENS160 sensor requires a 48-hour burn-in period for optimal accuracy. The device tracks total runtime and displays calibration progress. Calibration state is persisted to flash memory, so you can power off the device without losing progress.

## Project Structure

```
esp32-s3-airquality/
├── src/
│   └── main.cpp          # Main application code
├── platformio.ini        # PlatformIO configuration
└── README.md
```

## Dependencies

- [SparkFun ENS160 Library](https://github.com/sparkfun/SparkFun_Indoor_Air_Quality_Sensor-ENS160_Arduino_Library)
- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI)
- [TFT_eWidget](https://github.com/Bodmer/TFT_eWidget)

## License

MIT License

## Version History

### v1.0.0
- Initial release
- AQI, TVOC, eCO2 monitoring
- Color-coded UI with gauges
- Warmup and calibration tracking
- EMA filtering
- Double buffering for flicker-free display
