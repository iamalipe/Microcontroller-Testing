#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <vector>
#include <algorithm>

static constexpr const char *kLogDir = "/logs";
static constexpr size_t kRecordsPerChunk = 100;
static constexpr uint32_t kPruneThresholdPct = 90;

struct StorageStats
{
  bool ready = false;
  size_t totalBytes = 0;
  size_t usedBytes = 0;
  uint32_t totalRecords = 0;
  uint32_t chunkCount = 0;
  uint32_t pruneCount = 0;
};

static StorageStats storeStats;
static std::vector<uint32_t> chunkIds;
static uint32_t curChunkLines = 0;

static String chunkPath(uint32_t id)
{
  char buf[32];
  snprintf(buf, sizeof(buf), "%s/%06lu.csv", kLogDir, static_cast<unsigned long>(id));
  return String(buf);
}

static uint32_t countFileLines(const String &path)
{
  File f = LittleFS.open(path, FILE_READ);
  if (!f)
  {
    return 0;
  }
  uint32_t lines = 0;
  while (f.available())
  {
    if (f.read() == '\n')
    {
      lines++;
    }
  }
  f.close();
  return lines;
}

static void refreshStorageBytes()
{
  if (!storeStats.ready)
  {
    return;
  }
  storeStats.totalBytes = LittleFS.totalBytes();
  storeStats.usedBytes = LittleFS.usedBytes();
  storeStats.chunkCount = chunkIds.size();
}

static void storageScanChunks()
{
  chunkIds.clear();
  storeStats.totalRecords = 0;
  curChunkLines = 0;

  File dir = LittleFS.open(kLogDir);
  if (!dir || !dir.isDirectory())
  {
    if (dir)
      dir.close();
    refreshStorageBytes();
    return;
  }

  File f = dir.openNextFile();
  while (f)
  {
    if (!f.isDirectory())
    {
      String name = f.name();
      int slash = name.lastIndexOf('/');
      if (slash >= 0)
      {
        name = name.substring(slash + 1);
      }
      if (name.endsWith(".csv"))
      {
        uint32_t id = static_cast<uint32_t>(name.toInt());
        if (id > 0)
        {
          chunkIds.push_back(id);
        }
      }
    }
    f.close();
    f = dir.openNextFile();
  }
  dir.close();

  std::sort(chunkIds.begin(), chunkIds.end());

  for (size_t i = 0; i < chunkIds.size(); i++)
  {
    uint32_t lines = countFileLines(chunkPath(chunkIds[i]));
    storeStats.totalRecords += lines;
    if (i + 1 == chunkIds.size())
    {
      curChunkLines = lines;
    }
  }

  refreshStorageBytes();
}

inline bool storageInit()
{
  if (!LittleFS.begin(true))
  {
    storeStats.ready = false;
    return false;
  }

  if (!LittleFS.exists(kLogDir))
  {
    LittleFS.mkdir(kLogDir);
  }

  storeStats.ready = true;
  storageScanChunks();
  return true;
}

static bool isStorageAtOrAbovePruneThreshold()
{
  if (!storeStats.ready)
  {
    return false;
  }
  size_t total = LittleFS.totalBytes();
  size_t used = LittleFS.usedBytes();
  if (total == 0)
  {
    return false;
  }
  return (static_cast<uint64_t>(used) * 100ULL) >= (static_cast<uint64_t>(total) * kPruneThresholdPct);
}

/**
 * Deletes oldest chunk files whenever LittleFS usage reaches >= 90%.
 * Returns the number of chunks deleted.
 */
inline uint32_t storagePruneIfNeeded()
{
  if (!storeStats.ready)
  {
    return 0;
  }

  uint32_t deletedChunks = 0;
  while (isStorageAtOrAbovePruneThreshold() && !chunkIds.empty())
  {
    uint32_t oldestId = chunkIds.front();
    String path = chunkPath(oldestId);
    uint32_t removedLines = countFileLines(path);

    if (LittleFS.remove(path))
    {
      chunkIds.erase(chunkIds.begin());
      storeStats.totalRecords = (storeStats.totalRecords >= removedLines) ? (storeStats.totalRecords - removedLines) : 0;
      if (chunkIds.empty())
      {
        curChunkLines = 0;
      }
      storeStats.pruneCount++;
      deletedChunks++;
    }
    else
    {
      break;
    }
  }

  refreshStorageBytes();
  return deletedChunks;
}

inline bool storageAppendAvg(const String &dateTime, float avgTempC, float avgHumPct, uint32_t &outPrunedChunks)
{
  outPrunedChunks = 0;
  if (!storeStats.ready || isnan(avgTempC) || isnan(avgHumPct))
  {
    return false;
  }

  outPrunedChunks += storagePruneIfNeeded();

  if (chunkIds.empty() || curChunkLines >= kRecordsPerChunk)
  {
    uint32_t nextId = chunkIds.empty() ? 1 : (chunkIds.back() + 1);
    chunkIds.push_back(nextId);
    curChunkLines = 0;
  }

  String path = chunkPath(chunkIds.back());
  File f = LittleFS.open(path, FILE_APPEND);
  if (!f)
  {
    refreshStorageBytes();
    return false;
  }

  char row[64];
  snprintf(row, sizeof(row), "%s,%.2f,%.2f\n", dateTime.c_str(), avgTempC, avgHumPct);
  size_t written = f.print(row);
  f.close();

  if (written > 0)
  {
    curChunkLines++;
    storeStats.totalRecords++;
  }

  outPrunedChunks += storagePruneIfNeeded();
  return written > 0;
}

inline void storageStreamCsv(WebServer &server)
{
  server.sendHeader("Content-Disposition", "attachment; filename=persistent_avg_log.csv");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/csv", "");
  server.sendContent("datetime,avg_temp_c,avg_hum_pct\n");

  if (storeStats.ready)
  {
    char buf[513];
    for (uint32_t id : chunkIds)
    {
      File f = LittleFS.open(chunkPath(id), FILE_READ);
      if (!f)
      {
        continue;
      }
      while (f.available())
      {
        int n = f.readBytes(buf, sizeof(buf) - 1);
        if (n > 0)
        {
          buf[n] = '\0';
          server.sendContent(buf);
        }
      }
      f.close();
    }
  }

  server.sendContent("");
}

inline void storageClearAll()
{
  if (!storeStats.ready)
  {
    return;
  }
  for (uint32_t id : chunkIds)
  {
    LittleFS.remove(chunkPath(id));
  }
  chunkIds.clear();
  curChunkLines = 0;
  storeStats.totalRecords = 0;
  storeStats.pruneCount = 0;
  refreshStorageBytes();
}
