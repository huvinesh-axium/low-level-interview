#pragma once

#include <cstdint>
#include <fstream>
#include <queue>
#include <string>
#include <thread>
#include <vector>

struct sqlite3;

namespace telemetry {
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

enum class ParseError {
  NoError,
  BadMagic,
  BadVersion,
  BadChecksum,
  BadSensorId,
  BadValue,
};

struct ReadStats {
  size_t processed = 0;
  size_t skipped_bad_magic = 0;
  size_t skipped_bad_version = 0;
  size_t skipped_bad_checksum = 0;
  size_t skipped_bad_sensor = 0;
  size_t skipped_bad_value = 0;
};

bool isLittleEndianRuntime();

namespace parser {
ParseError parsePacket(const uint8_t* buf, bool is_little_endian, Packet& pkt);
}

namespace reader {
std::vector<Packet> readPackets(const std::string& path, bool is_little_endian,
                                ReadStats& stats);
}

class writer {
 public:
  writer() = default;
  ~writer();
  bool initialize(const char* db_path);
  bool storePackets(const std::vector<Packet>& packets);

 private:
  sqlite3* db_{nullptr};
};

}  // namespace telemetry