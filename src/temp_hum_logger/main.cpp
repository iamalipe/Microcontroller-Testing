// Dual Temperature & Humidity Data Logger
// 1. ASAIR AHT21B @ 0x38 (direct Wire I2C driver + CRC-8)
// 2. NOVOSENSE NSHT30 @ 0x44 (SHT30-compatible Wire I2C driver + CRC-8)

#include <Arduino.h>
#include <Wire.h>
#include <math.h>

#define SDA_PIN 8
#define SCL_PIN 9

#define AHT21B_ADDR 0x38
#define NSHT30_ADDR 0x44

#define LOG_INTERVAL_MS 2000
// Set to 1 for CSV output, or 0 for human-readable console output with °C units.
#define LOG_FORMAT_CSV 0

// AHT21B commands & status bits
static constexpr uint8_t AHT21B_CMD_INIT = 0xBE;
static constexpr uint8_t AHT21B_CMD_CALIBRATE_ALT = 0xE1;
static constexpr uint8_t AHT21B_CMD_TRIGGER = 0xAC;
static constexpr uint8_t AHT21B_STATUS_BUSY = 0x80;
static constexpr uint8_t AHT21B_STATUS_CALIBRATED = 0x08;

// NSHT30 / SHT30 16-bit I2C commands
static constexpr uint16_t NSHT30_CMD_SOFT_RESET = 0x30A2;
static constexpr uint16_t NSHT30_CMD_MEAS_HIGH_NOCS = 0x2400; // High repeatability, no clock stretching

bool ahtReady = false;
bool nshtReady = false;

uint32_t sampleCount = 0;
uint32_t lastLogMs = 0;

/**
 * Shared CRC-8 checksum used by both AHT21B and NSHT30 (poly 0x31, init 0xFF).
 */
static uint8_t crc8(const uint8_t *data, size_t len)
{
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < len; i++)
  {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; bit++)
    {
      crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x31) : static_cast<uint8_t>(crc << 1);
    }
  }
  return crc;
}

// ── AHT21B (0x38) ───────────────────────────────────────────

static bool aht21bReadStatus(uint8_t &status)
{
  if (Wire.requestFrom(static_cast<uint8_t>(AHT21B_ADDR), static_cast<uint8_t>(1)) == 1)
  {
    status = Wire.read();
    return true;
  }
  return false;
}

static bool aht21bSend3(uint8_t b0, uint8_t b1, uint8_t b2)
{
  Wire.beginTransmission(AHT21B_ADDR);
  Wire.write(b0);
  Wire.write(b1);
  Wire.write(b2);
  return Wire.endTransmission() == 0;
}

static bool aht21bWaitIdle(uint8_t &status, uint32_t timeoutMs = 100)
{
  uint32_t start = millis();
  while (millis() - start < timeoutMs)
  {
    if (!aht21bReadStatus(status))
    {
      return false;
    }
    if ((status & AHT21B_STATUS_BUSY) == 0)
    {
      return true;
    }
    delay(5);
  }
  return false;
}

static bool aht21bInit(uint8_t &outStatus, uint8_t &outI2cErr)
{
  outStatus = 0;
  outI2cErr = 0;

  for (uint8_t attempt = 0; attempt < 3; attempt++)
  {
    delay(100); // AHT21B requires >= 40-100 ms power-on stabilization

    Wire.beginTransmission(AHT21B_ADDR);
    outI2cErr = Wire.endTransmission();
    if (outI2cErr == 0)
    {
      break;
    }
  }
  if (outI2cErr != 0)
  {
    return false;
  }

  if (!aht21bWaitIdle(outStatus, 100))
  {
    return false;
  }

  if ((outStatus & AHT21B_STATUS_CALIBRATED) == 0)
  {
    // AHT21/AHT21B initialization command (0xBE 0x08 0x00)
    aht21bSend3(AHT21B_CMD_INIT, 0x08, 0x00);
    delay(10);
    aht21bWaitIdle(outStatus, 100);

    // Fallback for AHT10-compatible silicon if still uncalibrated
    if ((outStatus & AHT21B_STATUS_CALIBRATED) == 0)
    {
      aht21bSend3(AHT21B_CMD_CALIBRATE_ALT, 0x08, 0x00);
      delay(10);
      aht21bWaitIdle(outStatus, 100);
    }
  }

  return (outStatus & AHT21B_STATUS_CALIBRATED) != 0;
}

static bool aht21bRead(float &tempC, float &humPct)
{
  if (!aht21bSend3(AHT21B_CMD_TRIGGER, 0x33, 0x00))
  {
    return false;
  }

  delay(80); // Measurement takes ~75-80 ms

  uint8_t status = 0;
  if (!aht21bWaitIdle(status, 60))
  {
    return false;
  }

  constexpr uint8_t kPacketLen = 7;
  uint8_t buf[kPacketLen] = {0};
  if (Wire.requestFrom(static_cast<uint8_t>(AHT21B_ADDR), kPacketLen) != kPacketLen)
  {
    return false;
  }

  for (uint8_t i = 0; i < kPacketLen; i++)
  {
    buf[i] = Wire.read();
  }

  if (crc8(buf, 6) != buf[6])
  {
    return false;
  }

  uint32_t rawHum = (static_cast<uint32_t>(buf[1]) << 12) |
                    (static_cast<uint32_t>(buf[2]) << 4) |
                    (buf[3] >> 4);
  uint32_t rawTemp = ((static_cast<uint32_t>(buf[3]) & 0x0F) << 16) |
                     (static_cast<uint32_t>(buf[4]) << 8) |
                     buf[5];

  humPct = constrain((static_cast<float>(rawHum) * 100.0f) / 1048576.0f, 0.0f, 100.0f);
  tempC = ((static_cast<float>(rawTemp) * 200.0f) / 1048576.0f) - 50.0f;
  return true;
}

// ── NSHT30 (0x44) ───────────────────────────────────────────

static bool nsht30SendCmd(uint16_t cmd)
{
  Wire.beginTransmission(NSHT30_ADDR);
  Wire.write(static_cast<uint8_t>(cmd >> 8));
  Wire.write(static_cast<uint8_t>(cmd & 0xFF));
  return Wire.endTransmission() == 0;
}

static bool nsht30Init()
{
  if (!nsht30SendCmd(NSHT30_CMD_SOFT_RESET))
  {
    return false;
  }
  delay(2);
  return true;
}

static bool nsht30Read(float &tempC, float &humPct)
{
  if (!nsht30SendCmd(NSHT30_CMD_MEAS_HIGH_NOCS))
  {
    return false;
  }

  delay(20); // High-repeatability conversion takes up to ~15.5 ms

  constexpr uint8_t kPacketLen = 6;
  uint8_t buf[kPacketLen] = {0};
  if (Wire.requestFrom(static_cast<uint8_t>(NSHT30_ADDR), kPacketLen) != kPacketLen)
  {
    return false;
  }

  for (uint8_t i = 0; i < kPacketLen; i++)
  {
    buf[i] = Wire.read();
  }

  if (crc8(&buf[0], 2) != buf[2] || crc8(&buf[3], 2) != buf[5])
  {
    return false;
  }

  uint16_t rawTemp = (static_cast<uint16_t>(buf[0]) << 8) | buf[1];
  uint16_t rawHum = (static_cast<uint16_t>(buf[3]) << 8) | buf[4];

  tempC = -45.0f + 175.0f * (static_cast<float>(rawTemp) / 65535.0f);
  humPct = constrain(100.0f * (static_cast<float>(rawHum) / 65535.0f), 0.0f, 100.0f);
  return true;
}

// ── Logging ─────────────────────────────────────────────────

static void printFloatOrNaN(float val, uint8_t decimals)
{
  if (isnan(val))
  {
    Serial.print("NaN");
  }
  else
  {
    Serial.print(val, decimals);
  }
}

static void logSample(uint32_t sampleIdx, uint32_t uptimeMs,
                      float ahtT, float ahtH, bool ahtOk,
                      float nshtT, float nshtH, bool nshtOk)
{
  float avgT = (ahtOk && nshtOk) ? ((ahtT + nshtT) * 0.5f) : NAN;
  float avgH = (ahtOk && nshtOk) ? ((ahtH + nshtH) * 0.5f) : NAN;

#if LOG_FORMAT_CSV
  Serial.printf("%lu,%lu,", static_cast<unsigned long>(sampleIdx), static_cast<unsigned long>(uptimeMs));
  printFloatOrNaN(ahtOk ? ahtT : NAN, 2);
  Serial.print(',');
  printFloatOrNaN(nshtOk ? nshtT : NAN, 2);
  Serial.print(',');
  printFloatOrNaN(avgT, 2);
  Serial.print(',');
  printFloatOrNaN(ahtOk ? ahtH : NAN, 2);
  Serial.print(',');
  printFloatOrNaN(nshtOk ? nshtH : NAN, 2);
  Serial.print(',');
  printFloatOrNaN(avgH, 2);
  Serial.println();
#else
  Serial.printf("[#%04lu | %8lu ms] ", static_cast<unsigned long>(sampleIdx), static_cast<unsigned long>(uptimeMs));

  if (ahtOk)
  {
    Serial.printf("AHT21B: %6.2f C (%5.2f %%RH)", ahtT, ahtH);
  }
  else
  {
    Serial.print("AHT21B:    ERR             ");
  }

  Serial.print(" | ");

  if (nshtOk)
  {
    Serial.printf("NSHT30: %6.2f C (%5.2f %%RH)", nshtT, nshtH);
  }
  else
  {
    Serial.print("NSHT30:    ERR             ");
  }

  Serial.print(" | ");

  if (ahtOk && nshtOk)
  {
    Serial.printf("Avg: %6.2f C (%5.2f %%RH)", avgT, avgH);
  }
  else
  {
    Serial.print("Avg:    N/A");
  }

  Serial.println();
#endif
}

void setup()
{
  Serial.begin(115200);
  delay(2000); // Wait for ESP32-C3 USB CDC serial

  Serial.println("\n=== Dual Temperature & Humidity Logger ===");
  Serial.printf("I2C Pins -> SDA: GPIO%d, SCL: GPIO%d\n", SDA_PIN, SCL_PIN);

  Wire.begin(SDA_PIN, SCL_PIN);

  Serial.print("I2C scan:");
  int found = 0;
  for (uint8_t addr = 1; addr < 127; addr++)
  {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0)
    {
      Serial.printf(" 0x%02X", addr);
      found++;
    }
    delay(1);
  }
  if (found == 0)
  {
    Serial.print(" none");
  }
  Serial.println();

  uint8_t ahtStatus = 0;
  uint8_t ahtI2cErr = 0;
  ahtReady = aht21bInit(ahtStatus, ahtI2cErr);
  Serial.printf("[%s] ASAIR AHT21B (0x%02X) | i2c_err=%u status=0x%02X\n",
                ahtReady ? "OK" : "ERR", AHT21B_ADDR, ahtI2cErr, ahtStatus);

  nshtReady = nsht30Init();
  Serial.printf("[%s] NOVOSENSE NSHT30 (0x%02X)\n", nshtReady ? "OK" : "ERR", NSHT30_ADDR);

  if (!ahtReady && !nshtReady)
  {
    Serial.println("[FATAL] No sensors initialized. Check wiring and I2C addresses.");
    while (true)
    {
      delay(1000);
    }
  }

#if LOG_FORMAT_CSV
  Serial.println("sample,uptime_ms,aht21b_temp_c,nsht30_temp_c,avg_temp_c,aht21b_hum_pct,nsht30_hum_pct,avg_hum_pct");
#endif

  // Trigger first log immediately on entering loop()
  lastLogMs = millis() - LOG_INTERVAL_MS;
}

void loop()
{
  uint32_t now = millis();
  if (now - lastLogMs < LOG_INTERVAL_MS)
  {
    return;
  }
  lastLogMs = now;
  sampleCount++;

  if (!ahtReady)
  {
    Wire.beginTransmission(AHT21B_ADDR);
    if (Wire.endTransmission() == 0)
    {
      uint8_t st = 0;
      uint8_t err = 0;
      ahtReady = aht21bInit(st, err);
    }
  }

  float ahtT = NAN;
  float ahtH = NAN;
  bool ahtOk = ahtReady && aht21bRead(ahtT, ahtH);

  float nshtT = NAN;
  float nshtH = NAN;
  bool nshtOk = nshtReady && nsht30Read(nshtT, nshtH);

  logSample(sampleCount, now, ahtT, ahtH, ahtOk, nshtT, nshtH, nshtOk);
}
