#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "lockfreequeue.hpp"

struct sqlite3;

namespace telemetrycore {
constexpr uint32_t kMagic = 0xDEADBEEF;
constexpr uint8_t kVersion = 0x01;
constexpr uint16_t kMinSensorId = 1;
constexpr uint16_t kMaxSensorId = 1000;
constexpr float kMinValue = -100.0f;
constexpr float kMaxValue = 100.0f;

constexpr size_t kQueueSize = 2048;  // Must be a power of two for LockFreeQueue.
constexpr size_t kReadPacketsSize = 1024;  // Number of packets to read at once (20KB).

#pragma pack(push, 1)
struct Packet {
  uint32_t magic = 0;
  uint8_t version = 0;
  uint64_t timestamp = 0;
  uint16_t sensor_id = 0;
  float value = 0.0f;
  uint8_t checksum = 0;
};
#pragma pack(pop)

static_assert(sizeof(Packet) == 20, "Packet must be 20 bytes");

struct ReadStats {
  size_t processed = 0;
  size_t skippedBadMagic = 0;
  size_t skippedBadVersion = 0;
  size_t skippedBadChecksum = 0;
  size_t skippedBadSensor = 0;
  size_t skippedBadValue = 0;
};

bool isLittleEndianRuntime();

class TelemetryParser {
 public:
  TelemetryParser(bool isLittleEndian) : isLittleEndian_(isLittleEndian) {}
  bool parsePacket(Packet* mutableData, ReadStats& stats);

 private:
  const bool isLittleEndian_;
};

class TelemetryWriter {
 public:
  enum class State { NotStarted, Initializing, Running, Stopped };

  TelemetryWriter(const std::string& dbPath) : dbPath_(dbPath) {}
  ~TelemetryWriter();
  bool start();
  State getState() const;
  bool writePacket(const Packet& packet);
  bool stop();

 private:
  void dbThreadFunc();

  const std::string dbPath_;
  sqlite3* db_{nullptr};
  std::thread dbThread_;
  std::atomic<State> state_{State::NotStarted};
  LockFreeQueue<Packet, kQueueSize> packetQueue_;
};

class TelemetryProcessor {
 public:
  TelemetryProcessor(const std::string& inputFilePath);
  size_t process(TelemetryParser& parser, TelemetryWriter& writer, ReadStats& stats);

 private:
  std::ifstream inputFile_;
  std::array<uint8_t, sizeof(Packet) * kReadPacketsSize> buffer_{0};
};

}  // namespace telemetrycore