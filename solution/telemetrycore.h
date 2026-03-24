#pragma once

#include <cstdint>
#include <vector>

struct sqlite3;

namespace telemetrycore {
constexpr uint32_t kMagic = 0xDEADBEEF;
constexpr uint8_t kVersion = 0x01;
constexpr uint16_t kMinSensorId = 1;
constexpr uint16_t kMaxSensorId = 1000;
constexpr float kMinValue = -100.0f;
constexpr float kMaxValue = 100.0f;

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
  size_t skipped_bad_magic = 0;
  size_t skipped_bad_version = 0;
  size_t skipped_bad_checksum = 0;
  size_t skipped_bad_sensor = 0;
  size_t skipped_bad_value = 0;
};

bool isLittleEndianRuntime();

class TelemetryParser {
 public:
  TelemetryParser(bool is_little_endian)
      : is_little_endian_(is_little_endian) {}
  bool parsePacket(Packet* mutableData, ReadStats& stats);

 private:
  const bool is_little_endian_;
};

}  // namespace telemetrycore