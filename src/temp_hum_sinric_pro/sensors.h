#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <math.h>

#define SDA_PIN 8
#define SCL_PIN 9

#define AHT21B_ADDR 0x38
#define NSHT30_ADDR 0x44

// AHT21B commands & status bits
static constexpr uint8_t AHT21B_CMD_INIT = 0xBE;
static constexpr uint8_t AHT21B_CMD_CALIBRATE_ALT = 0xE1;
static constexpr uint8_t AHT21B_CMD_TRIGGER = 0xAC;
static constexpr uint8_t AHT21B_STATUS_BUSY = 0x80;
static constexpr uint8_t AHT21B_STATUS_CALIBRATED = 0x08;

// NSHT30 / SHT30 16-bit I2C commands
static constexpr uint16_t NSHT30_CMD_SOFT_RESET = 0x30A2;
static constexpr uint16_t NSHT30_CMD_MEAS_HIGH_NOCS = 0x2400;

/**
 * Shared CRC-8 checksum used by both AHT21B and NSHT30 (poly 0x31, init 0xFF).
 */
inline uint8_t sensorCrc8(const uint8_t *data, size_t len)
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

inline bool aht21bReadStatus(uint8_t &status)
{
  if (Wire.requestFrom(static_cast<uint8_t>(AHT21B_ADDR), static_cast<uint8_t>(1)) == 1)
  {
    status = Wire.read();
    return true;
  }
  return false;
}

inline bool aht21bSend3(uint8_t b0, uint8_t b1, uint8_t b2)
{
  Wire.beginTransmission(AHT21B_ADDR);
  Wire.write(b0);
  Wire.write(b1);
  Wire.write(b2);
  return Wire.endTransmission() == 0;
}

inline bool aht21bWaitIdle(uint8_t &status, uint32_t timeoutMs = 100)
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

inline bool aht21bInit(uint8_t &outStatus, uint8_t &outI2cErr)
{
  outStatus = 0;
  outI2cErr = 0;

  for (uint8_t attempt = 0; attempt < 3; attempt++)
  {
    delay(100);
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
    aht21bSend3(AHT21B_CMD_INIT, 0x08, 0x00);
    delay(10);
    aht21bWaitIdle(outStatus, 100);

    if ((outStatus & AHT21B_STATUS_CALIBRATED) == 0)
    {
      aht21bSend3(AHT21B_CMD_CALIBRATE_ALT, 0x08, 0x00);
      delay(10);
      aht21bWaitIdle(outStatus, 100);
    }
  }

  return (outStatus & AHT21B_STATUS_CALIBRATED) != 0;
}

inline bool aht21bRead(float &tempC, float &humPct)
{
  if (!aht21bSend3(AHT21B_CMD_TRIGGER, 0x33, 0x00))
  {
    return false;
  }

  delay(80);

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

  if (sensorCrc8(buf, 6) != buf[6])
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

inline bool nsht30SendCmd(uint16_t cmd)
{
  Wire.beginTransmission(NSHT30_ADDR);
  Wire.write(static_cast<uint8_t>(cmd >> 8));
  Wire.write(static_cast<uint8_t>(cmd & 0xFF));
  return Wire.endTransmission() == 0;
}

inline bool nsht30Init()
{
  if (!nsht30SendCmd(NSHT30_CMD_SOFT_RESET))
  {
    return false;
  }
  delay(2);
  return true;
}

inline bool nsht30Read(float &tempC, float &humPct)
{
  if (!nsht30SendCmd(NSHT30_CMD_MEAS_HIGH_NOCS))
  {
    return false;
  }

  delay(20);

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

  if (sensorCrc8(&buf[0], 2) != buf[2] || sensorCrc8(&buf[3], 2) != buf[5])
  {
    return false;
  }

  uint16_t rawTemp = (static_cast<uint16_t>(buf[0]) << 8) | buf[1];
  uint16_t rawHum = (static_cast<uint16_t>(buf[3]) << 8) | buf[4];

  tempC = -45.0f + 175.0f * (static_cast<float>(rawTemp) / 65535.0f);
  humPct = constrain(100.0f * (static_cast<float>(rawHum) / 65535.0f), 0.0f, 100.0f);
  return true;
}
