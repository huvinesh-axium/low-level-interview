#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct sqlite3;

namespace telemetry {

#pragma pack(push, 1)
struct Packet {
  uint32_t magic;
  uint8_t version;
  uint64_t timestamp;
  uint16_t sensor_id;
  float value;
  uint8_t checksum;
};
#pragma pack(pop)

static_assert(sizeof(Packet) == 20, "Packet must be 20 bytes");

constexpr uint32_t kMagic = 0xDEADBEEF;
constexpr uint8_t kVersion = 0x01;
constexpr uint16_t kMinSensorId = 1;
constexpr uint16_t kMaxSensorId = 1000;
constexpr float kMinValue = -100.0f;
constexpr float kMaxValue = 100.0f;

enum class ParseError {
  NoError,
  BadMagic,
  BadVersion,
  BadChecksum,
  BadSensorId,
  BadValue,
};

bool isLittleEndianRuntime();

namespace validator {
ParseError validatePacket(const uint8_t* buf, bool is_little_endian, Packet& pkt);
}

namespace reader {
std::vector<Packet> readPackets(const std::string& path, bool is_little_endian);
}

namespace writer {
void storePackets(sqlite3* db, const std::vector<Packet>& packets);
}

}  // namespace telemetry