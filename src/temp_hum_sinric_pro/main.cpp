// Dual Temperature & Humidity Logger with Sinric Pro Cloud Push, OTA & Web Dashboard
// 1. ASAIR AHT21B @ 0x38
// 2. NOVOSENSE NSHT30 @ 0x44

// Initial USB flash (required once to write the min_spiffs.csv partition table):
// pio run -e esp32c3-sm-temp_hum_sinric_pro -t clean -t upload -t monitor

// For future OTA updates:
// Bump #define FIRMWARE_VERSION (e.g. "1.0.1") in src/temp_hum_sinric_pro/main.cpp.
// Build the .bin without uploading:
// pio run -e esp32c3-sm-temp_hum_sinric_pro
// Upload .pio/build/esp32c3-sm-temp_hum_sinric_pro/firmware.bin in Sinric Pro Portal → OTA Updates → Add OTA Update with the matching version (1.0.1).


// Must be defined BEFORE #include <SinricPro.h> for SinricPro OTA reporting
#define FIRMWARE_VERSION "1.0.0"

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Update.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <Preferences.h>
#include <SinricPro.h>
#include <SinricProTemperaturesensor.h>
#include <math.h>
#include <time.h>

#include "sensors.h"
#include "storage.h"
#include "web_ui.h"

// ── Default Fallback Credentials (editable anytime via the Web UI) ──
static constexpr const char *DEFAULT_WIFI_SSID = "My_Home";
static constexpr const char *DEFAULT_WIFI_PASS = "w4@Rwifi??";
static constexpr const char *DEFAULT_HOSTNAME = "TempSensor";
static constexpr const char *SETUP_AP_SSID = "TempSensor-Setup";

struct AppConfig
{
  String wifiSsid;
  String wifiPass;
  String hostname;
  String appKey;
  String appSecret;
  String deviceId;
  uint32_t sampleSec;
  uint32_t sinricSec;
  uint8_t sinricSource; // 0 = Average, 1 = AHT21B, 2 = NSHT30
  int32_t tzOffsetMin;
};

struct ReadingRecord
{
  uint32_t id;
  uint32_t uptimeMs;
  char dateTime[24];
  float ahtT;
  float ahtH;
  bool ahtOk;
  float nshtT;
  float nshtH;
  bool nshtOk;
  float avgT;
  float avgH;
  bool pushed;
};

static constexpr size_t kMaxReadings = 60;
static constexpr size_t kMaxLogs = 50;

Preferences prefs;
WebServer server(80);
AppConfig cfg;

bool ahtReady = false;
bool nshtReady = false;
bool apMode = false;
bool sinricConfigured = false;
bool sinricConnected = false;

uint32_t sampleCounter = 0;
uint32_t lastSampleMs = 0;
uint32_t lastSinricPushMs = 0;
bool hasPushedOnce = false;
uint32_t sinricPushOk = 0;
uint32_t sinricPushFail = 0;
String lastPushStatus = "Not pushed yet";
uint32_t pendingRebootAt = 0;

ReadingRecord readingRing[kMaxReadings];
size_t readingHead = 0;
size_t readingCount = 0;

String logRing[kMaxLogs];
size_t logHead = 0;
size_t logCount = 0;

// Latest snapshot for fast status queries
float curAhtT = NAN, curAhtH = NAN;
bool curAhtOk = false;
float curNshtT = NAN, curNshtH = NAN;
bool curNshtOk = false;
float curAvgT = NAN, curAvgH = NAN;

// ── Helpers ─────────────────────────────────────────────────

static void addLog(const String &msg)
{
  char prefix[24];
  snprintf(prefix, sizeof(prefix), "[%7lu ms] ", static_cast<unsigned long>(millis()));
  String entry = String(prefix) + msg;

  Serial.println(entry);
  logRing[logHead] = entry;
  logHead = (logHead + 1) % kMaxLogs;
  if (logCount < kMaxLogs)
  {
    logCount++;
  }
}

static String jsonEscape(const String &s)
{
  String out;
  out.reserve(s.length() + 8);
  for (size_t i = 0; i < s.length(); i++)
  {
    char c = s.charAt(i);
    if (c == '\\')
      out += "\\\\";
    else if (c == '"')
      out += "\\\"";
    else if (c == '\n')
      out += "\\n";
    else if (c == '\r')
      out += "\\r";
    else if (c == '\t')
      out += "\\t";
    else if (static_cast<uint8_t>(c) >= 0x20)
      out += c;
  }
  return out;
}

static String jsonFloat(float v)
{
  if (isnan(v))
  {
    return "null";
  }
  return String(v, 2);
}

static String getFormattedDateTime(bool &outSynced)
{
  time_t nowSec = time(nullptr);
  if (nowSec >= 1700000000)
  {
    struct tm tmInfo;
    if (localtime_r(&nowSec, &tmInfo) != nullptr)
    {
      outSynced = true;
      char buf[24];
      strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tmInfo);
      return String(buf);
    }
  }
  outSynced = false;
  char buf[24];
  snprintf(buf, sizeof(buf), "unsynced+%lus", static_cast<unsigned long>(millis() / 1000UL));
  return String(buf);
}

// ── NVS Config Persistence ──────────────────────────────────

static void loadConfig()
{
  prefs.begin("th_sinric", true);
  cfg.wifiSsid = prefs.getString("wifiSsid", DEFAULT_WIFI_SSID);
  cfg.wifiPass = prefs.getString("wifiPass", DEFAULT_WIFI_PASS);
  cfg.hostname = prefs.getString("hostname", DEFAULT_HOSTNAME);
  cfg.appKey = prefs.getString("appKey", "");
  cfg.appSecret = prefs.getString("appSecret", "");
  cfg.deviceId = prefs.getString("deviceId", "");
  cfg.sampleSec = constrain(prefs.getUInt("sampleSec", 5), 2U, 3600U);
  cfg.sinricSec = constrain(prefs.getUInt("sinricSec", 60), 10U, 86400U);
  cfg.sinricSource = prefs.getUChar("sinricSrc", 0);
  if (cfg.sinricSource > 2)
  {
    cfg.sinricSource = 0;
  }
  cfg.tzOffsetMin = constrain(prefs.getInt("tzOffsetMin", 330), -720, 840);
  prefs.end();
}

static void saveConfig()
{
  prefs.begin("th_sinric", false);
  prefs.putString("wifiSsid", cfg.wifiSsid);
  prefs.putString("wifiPass", cfg.wifiPass);
  prefs.putString("hostname", cfg.hostname);
  prefs.putString("appKey", cfg.appKey);
  prefs.putString("appSecret", cfg.appSecret);
  prefs.putString("deviceId", cfg.deviceId);
  prefs.putUInt("sampleSec", cfg.sampleSec);
  prefs.putUInt("sinricSec", cfg.sinricSec);
  prefs.putUChar("sinricSrc", cfg.sinricSource);
  prefs.putInt("tzOffsetMin", cfg.tzOffsetMin);
  prefs.end();
}

// ── Sensor Sampling & Sinric Pro Push ───────────────────────

static bool selectSinricValues(const ReadingRecord &r, float &outT, float &outH, const char *&outLabel)
{
  if (cfg.sinricSource == 1)
  {
    outLabel = "AHT21B";
    outT = r.ahtT;
    outH = r.ahtH;
    return r.ahtOk;
  }
  if (cfg.sinricSource == 2)
  {
    outLabel = "NSHT30";
    outT = r.nshtT;
    outH = r.nshtH;
    return r.nshtOk;
  }

  // Source 0: Average when both are valid, otherwise fall back to whichever sensor is valid
  if (r.ahtOk && r.nshtOk)
  {
    outLabel = "Average";
    outT = r.avgT;
    outH = r.avgH;
    return true;
  }
  if (r.ahtOk)
  {
    outLabel = "AHT21B (fallback)";
    outT = r.ahtT;
    outH = r.ahtH;
    return true;
  }
  if (r.nshtOk)
  {
    outLabel = "NSHT30 (fallback)";
    outT = r.nshtT;
    outH = r.nshtH;
    return true;
  }
  outLabel = "None";
  return false;
}

static bool pushReadingToSinric(ReadingRecord &r, String &outMessage)
{
  if (!sinricConfigured)
  {
    outMessage = "Sinric Pro credentials are not configured yet.";
    return false;
  }
  if (WiFi.status() != WL_CONNECTED)
  {
    outMessage = "Wi-Fi is not connected.";
    return false;
  }
  if (!SinricPro.isConnected())
  {
    outMessage = "Sinric Pro cloud is disconnected.";
    return false;
  }

  float t = NAN;
  float h = NAN;
  const char *srcLabel = "None";
  if (!selectSinricValues(r, t, h, srcLabel) || isnan(t))
  {
    outMessage = "Selected sensor reading is invalid (NaN).";
    return false;
  }

  SinricProTemperaturesensor &sensor = SinricPro[cfg.deviceId];
  bool ok = sensor.sendTemperatureEvent(t, isnan(h) ? -1.0f : h);
  lastSinricPushMs = millis();
  hasPushedOnce = true;

  if (ok)
  {
    sinricPushOk++;
    r.pushed = true;
    char msg[128];
    snprintf(msg, sizeof(msg), "Sinric Pro push OK (%s): %.2f C, %.2f %%RH", srcLabel, t, h);
    lastPushStatus = String(msg);
    outMessage = lastPushStatus;
    addLog(lastPushStatus);
    return true;
  }

  sinricPushFail++;
  char msg[128];
  snprintf(msg, sizeof(msg), "Sinric Pro push FAILED (%s): %.2f C, %.2f %%RH", srcLabel, t, h);
  lastPushStatus = String(msg);
  outMessage = lastPushStatus;
  addLog(lastPushStatus);
  return false;
}

static ReadingRecord &sampleSensors(bool persistToFlash = true)
{
  if (!ahtReady)
  {
    Wire.beginTransmission(AHT21B_ADDR);
    if (Wire.endTransmission() == 0)
    {
      uint8_t st = 0, err = 0;
      ahtReady = aht21bInit(st, err);
      if (ahtReady)
      {
        addLog("AHT21B (0x38) recovered online.");
      }
    }
  }

  float ahtT = NAN, ahtH = NAN;
  bool ahtOk = ahtReady && aht21bRead(ahtT, ahtH);

  float nshtT = NAN, nshtH = NAN;
  bool nshtOk = nshtReady && nsht30Read(nshtT, nshtH);

  float avgT = (ahtOk && nshtOk) ? ((ahtT + nshtT) * 0.5f) : NAN;
  float avgH = (ahtOk && nshtOk) ? ((ahtH + nshtH) * 0.5f) : NAN;

  bool ntpSynced = false;
  String dt = getFormattedDateTime(ntpSynced);

  sampleCounter++;
  ReadingRecord rec{};
  rec.id = sampleCounter;
  rec.uptimeMs = millis();
  snprintf(rec.dateTime, sizeof(rec.dateTime), "%s", dt.c_str());
  rec.ahtT = ahtT;
  rec.ahtH = ahtH;
  rec.ahtOk = ahtOk;
  rec.nshtT = nshtT;
  rec.nshtH = nshtH;
  rec.nshtOk = nshtOk;
  rec.avgT = avgT;
  rec.avgH = avgH;
  rec.pushed = false;

  size_t idx = readingHead;
  readingRing[idx] = rec;
  readingHead = (readingHead + 1) % kMaxReadings;
  if (readingCount < kMaxReadings)
  {
    readingCount++;
  }

  curAhtT = ahtT;
  curAhtH = ahtH;
  curAhtOk = ahtOk;
  curNshtT = nshtT;
  curNshtH = nshtH;
  curNshtOk = nshtOk;
  curAvgT = avgT;
  curAvgH = avgH;

  if (persistToFlash)
  {
    float pT = (ahtOk && nshtOk) ? avgT : (ahtOk ? ahtT : (nshtOk ? nshtT : NAN));
    float pH = (ahtOk && nshtOk) ? avgH : (ahtOk ? ahtH : (nshtOk ? nshtH : NAN));
    if (!isnan(pT) && !isnan(pH))
    {
      uint32_t pruned = 0;
      storageAppendAvg(dt, pT, pH, pruned);
      if (pruned > 0)
      {
        addLog("Storage >=90% full: deleted " + String(pruned) + " oldest log chunk(s).");
      }
    }
  }

  char line[180];
  snprintf(line, sizeof(line),
           "[%s] Sample #%lu | AHT21B: %.2f C (%.2f%%) | NSHT30: %.2f C (%.2f%%) | Avg: %.2f C (%.2f%%)",
           dt.c_str(),
           static_cast<unsigned long>(rec.id),
           ahtOk ? ahtT : NAN, ahtOk ? ahtH : NAN,
           nshtOk ? nshtT : NAN, nshtOk ? nshtH : NAN,
           avgT, avgH);
  Serial.println(line);

  return readingRing[idx];
}

// ── Sinric Pro OTA Update ───────────────────────────────────

static bool isNewerVersion(const char *currentVerStr, int newMajor, int newMinor, int newPatch)
{
  int curMajor = 0, curMinor = 0, curPatch = 0;
  sscanf(currentVerStr, "%d.%d.%d", &curMajor, &curMinor, &curPatch);

  if (newMajor != curMajor)
    return newMajor > curMajor;
  if (newMinor != curMinor)
    return newMinor > curMinor;
  return newPatch > curPatch;
}

static String performSinricOta(const String &url)
{
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient https;
  https.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  addLog("OTA: Connecting to firmware URL...");
  if (!https.begin(client, url))
  {
    return "Unable to connect to OTA URL";
  }

  int httpCode = https.GET();
  if (httpCode != HTTP_CODE_OK)
  {
    String err = "OTA HTTP GET failed: " + https.errorToString(httpCode) + " (" + String(httpCode) + ")";
    https.end();
    return err;
  }

  int contentLength = https.getSize();
  addLog("OTA: Firmware size = " + String(contentLength) + " bytes");
  if (contentLength <= 0)
  {
    https.end();
    return "Invalid or empty OTA content length";
  }

  if (!Update.begin(static_cast<size_t>(contentLength)))
  {
    https.end();
    return "Not enough flash space for OTA (Error #" + String(Update.getError()) + ")";
  }

  WiFiClient *stream = https.getStreamPtr();
  size_t written = Update.writeStream(*stream);
  https.end();

  if (written != static_cast<size_t>(contentLength))
  {
    Update.abort();
    return "OTA incomplete: wrote " + String(written) + "/" + String(contentLength) + " bytes";
  }

  if (!Update.end())
  {
    return "OTA finish error #" + String(Update.getError());
  }

  if (!Update.isFinished())
  {
    return "OTA did not finish cleanly";
  }

  addLog("OTA: Written " + String(written) + " bytes successfully.");
  return "";
}

static bool handleOTAUpdate(const String &url, int major, int minor, int patch, bool forceUpdate)
{
  String targetVer = String(major) + "." + String(minor) + "." + String(patch);
  bool updateAvailable = isNewerVersion(FIRMWARE_VERSION, major, minor, patch);

  addLog("OTA request -> current=" + String(FIRMWARE_VERSION) + " target=" + targetVer +
         " force=" + String(forceUpdate ? "true" : "false"));

  if (!forceUpdate && !updateAvailable)
  {
    String msg = "Current version (" + String(FIRMWARE_VERSION) + ") is already up to date.";
    addLog("OTA skipped: " + msg);
    SinricPro.setResponseMessage(std::move(msg));
    return false;
  }

  String err = performSinricOta(url);
  if (!err.isEmpty())
  {
    addLog("OTA failed: " + err);
    SinricPro.setResponseMessage(std::move(err));
    return false;
  }

  addLog("OTA complete! Rebooting into v" + targetVer + "...");
  pendingRebootAt = millis() + 1500; // Allow SinricPro.handle() to send response before reboot
  return true;
}

// ── Wi-Fi & Sinric Pro Setup ────────────────────────────────

static void setupWiFi()
{
  WiFi.persistent(false);
  WiFi.softAPdisconnect(true);
  WiFi.disconnect(true);
  delay(100);

  WiFi.mode(WIFI_STA);
  WiFi.setTxPower(WIFI_POWER_8_5dBm); // Prevents ESP32-C3 SuperMini RF/LDO brownout
  WiFi.setSleep(false);
  WiFi.setHostname(cfg.hostname.c_str());

  if (cfg.wifiSsid.length() > 0)
  {
    addLog("Connecting to Wi-Fi: " + cfg.wifiSsid);
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000)
    {
      delay(250);
    }
  }

  if (WiFi.status() == WL_CONNECTED)
  {
    apMode = false;
    addLog("Wi-Fi connected. IP: " + WiFi.localIP().toString() + " (RSSI: " + String(WiFi.RSSI()) + " dBm)");
    if (MDNS.begin(cfg.hostname.c_str()))
    {
      addLog("mDNS ready: http://" + cfg.hostname + ".local");
    }
    configTime(static_cast<long>(cfg.tzOffsetMin) * 60L, 0, "pool.ntp.org", "time.nist.gov");
    addLog("NTP configured (UTC offset: " + String(cfg.tzOffsetMin) + " min).");
  }
  else
  {
    wl_status_t st = WiFi.status();
    addLog("Wi-Fi STA failed (status=" + String(static_cast<int>(st)) + "). Scanning 2.4GHz networks...");

    WiFi.disconnect(true);
    delay(100);
    int n = WiFi.scanNetworks();
    if (n <= 0)
    {
      addLog("Wi-Fi scan found 0 networks (check antenna/5V power).");
    }
    else
    {
      String list = "Visible SSIDs:";
      for (int i = 0; i < n && i < 8; i++)
      {
        list += " [" + WiFi.SSID(i) + " " + String(WiFi.RSSI(i)) + "dBm]";
      }
      addLog(list);
    }
    WiFi.scanDelete();

    apMode = true;
    WiFi.mode(WIFI_AP);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    bool apOk = WiFi.softAP(SETUP_AP_SSID, nullptr, 1, 0, 4);
    delay(100);
    addLog(String(apOk ? "Started Setup AP '" : "FAILED to start AP '") +
           String(SETUP_AP_SSID) + "' at http://" + WiFi.softAPIP().toString());
  }
}

static void setupSinricPro()
{
  sinricConfigured = (cfg.appKey.length() > 0 && cfg.appSecret.length() > 0 && cfg.deviceId.length() > 0);
  if (!sinricConfigured)
  {
    addLog("Sinric Pro not configured. Open web UI to enter App Key, App Secret, and Device ID.");
    return;
  }
  if (WiFi.status() != WL_CONNECTED)
  {
    addLog("Sinric Pro skipped until Wi-Fi STA is connected.");
    return;
  }

  SinricProTemperaturesensor &mySensor = SinricPro[cfg.deviceId];
  (void)mySensor;

  SinricPro.onConnected([]()
                        {
    sinricConnected = true;
    addLog("Connected to Sinric Pro Cloud."); });

  SinricPro.onDisconnected([]()
                           {
    sinricConnected = false;
    addLog("Disconnected from Sinric Pro Cloud."); });

  SinricPro.onOTAUpdate(handleOTAUpdate);

  SinricPro.begin(cfg.appKey.c_str(), cfg.appSecret.c_str());
  addLog("Sinric Pro initialized (FW v" + String(FIRMWARE_VERSION) + ") for Device ID: " + cfg.deviceId);
}

// ── HTTP Handlers ───────────────────────────────────────────

static void handleRoot()
{
  server.send(200, "text/html", INDEX_HTML);
}

static void handleStatus()
{
  bool wifiConnected = (WiFi.status() == WL_CONNECTED);
  String ip = wifiConnected ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  int rssi = wifiConnected ? WiFi.RSSI() : 0;
  bool ntpSynced = false;
  String dt = getFormattedDateTime(ntpSynced);
  refreshStorageBytes();
  float usedPct = (storeStats.totalBytes > 0)
                      ? (static_cast<float>(storeStats.usedBytes) * 100.0f / static_cast<float>(storeStats.totalBytes))
                      : 0.0f;

  String json = "{";
  json += "\"fwVersion\":\"" + String(FIRMWARE_VERSION) + "\",";
  json += "\"dateTime\":\"" + jsonEscape(dt) + "\",";
  json += "\"ntpSynced\":" + String(ntpSynced ? "true" : "false") + ",";
  json += "\"uptimeMs\":" + String(millis()) + ",";
  json += "\"freeHeap\":" + String(ESP.getFreeHeap()) + ",";
  json += "\"wifiMode\":\"" + String(apMode ? "AP" : "STA") + "\",";
  json += "\"wifiConnected\":" + String(wifiConnected ? "true" : "false") + ",";
  json += "\"ip\":\"" + jsonEscape(ip) + "\",";
  json += "\"hostname\":\"" + jsonEscape(cfg.hostname) + "\",";
  json += "\"rssi\":" + String(rssi) + ",";
  json += "\"ahtReady\":" + String(ahtReady ? "true" : "false") + ",";
  json += "\"nshtReady\":" + String(nshtReady ? "true" : "false") + ",";
  json += "\"ahtTempC\":" + jsonFloat(curAhtOk ? curAhtT : NAN) + ",";
  json += "\"ahtHumPct\":" + jsonFloat(curAhtOk ? curAhtH : NAN) + ",";
  json += "\"nshtTempC\":" + jsonFloat(curNshtOk ? curNshtT : NAN) + ",";
  json += "\"nshtHumPct\":" + jsonFloat(curNshtOk ? curNshtH : NAN) + ",";
  json += "\"avgTempC\":" + jsonFloat(curAvgT) + ",";
  json += "\"avgHumPct\":" + jsonFloat(curAvgH) + ",";
  json += "\"sinricConfigured\":" + String(sinricConfigured ? "true" : "false") + ",";
  json += "\"sinricConnected\":" + String(sinricConnected ? "true" : "false") + ",";
  json += "\"sinricPushOk\":" + String(sinricPushOk) + ",";
  json += "\"sinricPushFail\":" + String(sinricPushFail) + ",";
  json += "\"lastPushStatus\":\"" + jsonEscape(lastPushStatus) + "\",";
  json += "\"storage\":{";
  json += "\"ready\":" + String(storeStats.ready ? "true" : "false") + ",";
  json += "\"totalBytes\":" + String(storeStats.totalBytes) + ",";
  json += "\"usedBytes\":" + String(storeStats.usedBytes) + ",";
  json += "\"usedPct\":" + String(usedPct, 1) + ",";
  json += "\"totalRecords\":" + String(storeStats.totalRecords) + ",";
  json += "\"chunkCount\":" + String(storeStats.chunkCount) + ",";
  json += "\"pruneCount\":" + String(storeStats.pruneCount) + ",";
  json += "\"pruneThresholdPct\":" + String(kPruneThresholdPct);
  json += "},";
  json += "\"cfg\":{";
  json += "\"wifiSsid\":\"" + jsonEscape(cfg.wifiSsid) + "\",";
  json += "\"hasWifiPass\":" + String(cfg.wifiPass.length() > 0 ? "true" : "false") + ",";
  json += "\"hostname\":\"" + jsonEscape(cfg.hostname) + "\",";
  json += "\"appKey\":\"" + jsonEscape(cfg.appKey) + "\",";
  json += "\"hasAppSecret\":" + String(cfg.appSecret.length() > 0 ? "true" : "false") + ",";
  json += "\"deviceId\":\"" + jsonEscape(cfg.deviceId) + "\",";
  json += "\"sampleSec\":" + String(cfg.sampleSec) + ",";
  json += "\"sinricSec\":" + String(cfg.sinricSec) + ",";
  json += "\"sinricSource\":" + String(cfg.sinricSource) + ",";
  json += "\"tzOffsetMin\":" + String(cfg.tzOffsetMin);
  json += "}}";

  server.send(200, "application/json", json);
}

static void handleReadings()
{
  String json = "[";
  for (size_t i = 0; i < readingCount; i++)
  {
    // Newest first
    size_t idx = (readingHead + kMaxReadings - 1 - i) % kMaxReadings;
    const ReadingRecord &r = readingRing[idx];
    if (i > 0)
    {
      json += ',';
    }
    json += "{\"id\":" + String(r.id);
    json += ",\"uptimeMs\":" + String(r.uptimeMs);
    json += ",\"dateTime\":\"" + jsonEscape(String(r.dateTime)) + "\"";
    json += ",\"ahtT\":" + jsonFloat(r.ahtOk ? r.ahtT : NAN);
    json += ",\"ahtH\":" + jsonFloat(r.ahtOk ? r.ahtH : NAN);
    json += ",\"nshtT\":" + jsonFloat(r.nshtOk ? r.nshtT : NAN);
    json += ",\"nshtH\":" + jsonFloat(r.nshtOk ? r.nshtH : NAN);
    json += ",\"avgT\":" + jsonFloat(r.avgT);
    json += ",\"avgH\":" + jsonFloat(r.avgH);
    json += ",\"pushed\":" + String(r.pushed ? "true" : "false") + "}";
  }
  json += "]";
  server.send(200, "application/json", json);
}

static void handleExportCsv()
{
  String csv = "sample,datetime,uptime_ms,aht21b_temp_c,nsht30_temp_c,avg_temp_c,aht21b_hum_pct,nsht30_hum_pct,avg_hum_pct,sinric_pushed\n";
  for (size_t i = 0; i < readingCount; i++)
  {
    // Chronological order (oldest to newest)
    size_t startIdx = (readingCount < kMaxReadings) ? 0 : readingHead;
    size_t idx = (startIdx + i) % kMaxReadings;
    const ReadingRecord &r = readingRing[idx];

    csv += String(r.id) + "," + String(r.dateTime) + "," + String(r.uptimeMs) + ",";
    csv += (r.ahtOk ? String(r.ahtT, 2) : "NaN") + ",";
    csv += (r.nshtOk ? String(r.nshtT, 2) : "NaN") + ",";
    csv += (isnan(r.avgT) ? "NaN" : String(r.avgT, 2)) + ",";
    csv += (r.ahtOk ? String(r.ahtH, 2) : "NaN") + ",";
    csv += (r.nshtOk ? String(r.nshtH, 2) : "NaN") + ",";
    csv += (isnan(r.avgH) ? "NaN" : String(r.avgH, 2)) + ",";
    csv += String(r.pushed ? 1 : 0) + "\n";
  }
  server.sendHeader("Content-Disposition", "attachment; filename=temp_humidity_live.csv");
  server.send(200, "text/csv", csv);
}

static void handleHistoryCsv()
{
  storageStreamCsv(server);
}

static void handleClearHistory()
{
  storageClearAll();
  addLog("Persistent sensor history cleared via web UI.");
  server.send(200, "application/json", "{\"ok\":true,\"message\":\"Persistent storage cleared.\"}");
}

static void handleLogs()
{
  String json = "[";
  for (size_t i = 0; i < logCount; i++)
  {
    size_t idx = (logHead + kMaxLogs - 1 - i) % kMaxLogs;
    if (i > 0)
    {
      json += ',';
    }
    json += "\"" + jsonEscape(logRing[idx]) + "\"";
  }
  json += "]";
  server.send(200, "application/json", json);
}

static void handleClearLogs()
{
  logCount = 0;
  logHead = 0;
  addLog("Logs cleared via web UI.");
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleReadNow()
{
  ReadingRecord &rec = sampleSensors(false);
  String msg = "Sample #" + String(rec.id) + " recorded.";
  server.send(200, "application/json", "{\"ok\":true,\"message\":\"" + jsonEscape(msg) + "\"}");
}

static void handlePushNow()
{
  ReadingRecord &rec = sampleSensors(false);
  String msg;
  bool ok = pushReadingToSinric(rec, msg);
  server.send(ok ? 200 : 400, "application/json",
              "{\"ok\":" + String(ok ? "true" : "false") + ",\"message\":\"" + jsonEscape(msg) + "\"}");
}

static void handleSaveConfig()
{
  if (!server.hasArg("wifiSsid") || server.arg("wifiSsid").length() == 0)
  {
    server.send(400, "application/json", "{\"ok\":false,\"message\":\"Wi-Fi SSID is required.\"}");
    return;
  }

  String newSsid = server.arg("wifiSsid");
  String newPass = server.arg("wifiPass");
  String newHost = server.hasArg("hostname") && server.arg("hostname").length() > 0 ? server.arg("hostname") : DEFAULT_HOSTNAME;
  String newKey = server.arg("appKey");
  String newSecret = server.arg("appSecret");
  String newDevId = server.arg("deviceId");

  newSsid.trim();
  newHost.trim();
  newKey.trim();
  newDevId.trim();

  uint32_t newSampleSec = constrain(static_cast<uint32_t>(server.arg("sampleSec").toInt()), 2U, 3600U);
  uint32_t newSinricSec = constrain(static_cast<uint32_t>(server.arg("sinricSec").toInt()), 10U, 86400U);
  uint8_t newSrc = static_cast<uint8_t>(constrain(server.arg("sinricSource").toInt(), 0L, 2L));
  int32_t newTzMin = server.hasArg("tzOffsetMin")
                         ? static_cast<int32_t>(constrain(server.arg("tzOffsetMin").toInt(), -720L, 840L))
                         : cfg.tzOffsetMin;

  bool needsReboot = (newSsid != cfg.wifiSsid) ||
                     (newPass.length() > 0 && newPass != cfg.wifiPass) ||
                     (newHost != cfg.hostname) ||
                     (newKey != cfg.appKey) ||
                     (newSecret.length() > 0 && newSecret != cfg.appSecret) ||
                     (newDevId != cfg.deviceId);

  bool tzChanged = (newTzMin != cfg.tzOffsetMin);

  cfg.wifiSsid = newSsid;
  if (newPass.length() > 0)
  {
    cfg.wifiPass = newPass;
  }
  cfg.hostname = newHost;
  cfg.appKey = newKey;
  if (newSecret.length() > 0)
  {
    cfg.appSecret = newSecret;
  }
  cfg.deviceId = newDevId;
  cfg.sampleSec = newSampleSec;
  cfg.sinricSec = newSinricSec;
  cfg.sinricSource = newSrc;
  cfg.tzOffsetMin = newTzMin;

  saveConfig();
  if (tzChanged && WiFi.status() == WL_CONNECTED)
  {
    configTime(static_cast<long>(cfg.tzOffsetMin) * 60L, 0, "pool.ntp.org", "time.nist.gov");
  }
  addLog("Configuration saved via web UI.");

  if (needsReboot)
  {
    pendingRebootAt = millis() + 800;
    server.send(200, "application/json",
                "{\"ok\":true,\"rebooting\":true,\"message\":\"Configuration saved. Rebooting to apply network/Sinric settings...\"}");
  }
  else
  {
    server.send(200, "application/json",
                "{\"ok\":true,\"rebooting\":false,\"message\":\"Intervals and data source updated live.\"}");
  }
}

static void handleReboot()
{
  addLog("Reboot requested via web UI.");
  pendingRebootAt = millis() + 600;
  server.send(200, "application/json", "{\"ok\":true,\"message\":\"Rebooting...\"}");
}

static void handleReset()
{
  addLog("Factory reset requested via web UI.");
  prefs.begin("th_sinric", false);
  prefs.clear();
  prefs.end();
  pendingRebootAt = millis() + 600;
  server.send(200, "application/json", "{\"ok\":true,\"message\":\"Config cleared. Rebooting...\"}");
}

// ── Setup & Loop ────────────────────────────────────────────

void setup()
{
  Serial.begin(115200);
  delay(2000);

  addLog("=== ESP32-C3 Temp & Humidity Logger (Sinric Pro + Web UI) ===");

  loadConfig();

  if (storageInit())
  {
    addLog("LittleFS ready: " + String(storeStats.usedBytes) + " / " + String(storeStats.totalBytes) +
           " B used (" + String(storeStats.totalRecords) + " stored avg records).");
  }
  else
  {
    addLog("[ERR] LittleFS mount failed!");
  }

  Wire.begin(SDA_PIN, SCL_PIN);
  String scanLine = "I2C scan:";
  for (uint8_t addr = 1; addr < 127; addr++)
  {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0)
    {
      char hexAddr[8];
      snprintf(hexAddr, sizeof(hexAddr), " 0x%02X", addr);
      scanLine += hexAddr;
    }
    delay(1);
  }
  addLog(scanLine);

  uint8_t ahtStatus = 0, ahtErr = 0;
  ahtReady = aht21bInit(ahtStatus, ahtErr);
  char ahtBuf[64];
  snprintf(ahtBuf, sizeof(ahtBuf), "[%s] ASAIR AHT21B (0x%02X) err=%u status=0x%02X",
           ahtReady ? "OK" : "ERR", AHT21B_ADDR, ahtErr, ahtStatus);
  addLog(ahtBuf);

  nshtReady = nsht30Init();
  addLog(nshtReady ? "[OK] NOVOSENSE NSHT30 (0x44)" : "[ERR] NOVOSENSE NSHT30 (0x44)");

  setupWiFi();
  setupSinricPro();

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/readings", HTTP_GET, handleReadings);
  server.on("/api/export.csv", HTTP_GET, handleExportCsv);
  server.on("/api/history.csv", HTTP_GET, handleHistoryCsv);
  server.on("/api/history/clear", HTTP_POST, handleClearHistory);
  server.on("/api/logs", HTTP_GET, handleLogs);
  server.on("/api/logs/clear", HTTP_POST, handleClearLogs);
  server.on("/api/read", HTTP_POST, handleReadNow);
  server.on("/api/push", HTTP_POST, handlePushNow);
  server.on("/api/config", HTTP_POST, handleSaveConfig);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/reset", HTTP_POST, handleReset);
  server.begin();
  addLog("HTTP Web UI started on port 80.");

  // Take first reading immediately (non-persistent until first log interval)
  sampleSensors(false);
  lastSampleMs = millis();
}

void loop()
{
  server.handleClient();

  if (sinricConfigured && WiFi.status() == WL_CONNECTED)
  {
    SinricPro.handle();
  }

  if (pendingRebootAt != 0 && static_cast<int32_t>(millis() - pendingRebootAt) >= 0)
  {
    ESP.restart();
  }

  uint32_t now = millis();
  if (now - lastSampleMs >= cfg.sampleSec * 1000UL)
  {
    lastSampleMs = now;
    ReadingRecord &rec = sampleSensors(true);

    if (sinricConfigured && WiFi.status() == WL_CONNECTED && SinricPro.isConnected())
    {
      if (!hasPushedOnce || (now - lastSinricPushMs >= cfg.sinricSec * 1000UL))
      {
        String msg;
        pushReadingToSinric(rec, msg);
      }
    }
  }
}
