#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <vector>

#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>

#include "../telemetrycore.h"

namespace {

template <typename T>
void write_le(std::array<uint8_t, sizeof(telemetrycore::Packet)>& buf,
              size_t offset, T value) {
  for (size_t i = 0; i < sizeof(T); ++i) {
    buf[offset + i] = static_cast<uint8_t>(
        (static_cast<uint64_t>(value) >> (8 * i)) & 0xFFu);
  }
}

std::array<uint8_t, sizeof(telemetrycore::Packet)> make_valid_packet_bytes(
    uint64_t timestamp, uint16_t sensor_id, float value) {
  std::array<uint8_t, sizeof(telemetrycore::Packet)> buf{};
  write_le<uint32_t>(buf, 0, telemetrycore::kMagic);
  buf[4] = telemetrycore::kVersion;
  write_le<uint64_t>(buf, 5, timestamp);
  write_le<uint16_t>(buf, 13, sensor_id);

  uint32_t raw_value = 0;
  std::memcpy(&raw_value, &value, sizeof(value));
  write_le<uint32_t>(buf, 15, raw_value);

  uint8_t checksum = 0;
  for (size_t i = 0; i < sizeof(telemetrycore::Packet) - 1; ++i) {
    checksum ^= buf[i];
  }
  buf[sizeof(telemetrycore::Packet) - 1] = checksum;
  return buf;
}

}  // namespace

int main() {
  constexpr size_t kPacketCount = 50000;
  std::vector<std::array<uint8_t, sizeof(telemetrycore::Packet)>> packets;
  packets.reserve(kPacketCount);

  for (size_t i = 0; i < kPacketCount; ++i) {
    packets.push_back(make_valid_packet_bytes(
        1711000000000ULL + i, static_cast<uint16_t>((i % 1000) + 1), 25.0f));
  }

  ankerl::nanobench::Bench bench;
  bench.minEpochIterations(20).run("telemetry_core_v2::parsePacket x 50k", [&] {
    telemetrycore::ReadStats stats{};
    telemetrycore::TelemetryParser parser(/*is_little_endian=*/true);

    for (const auto& raw : packets) {
      telemetrycore::Packet pkt{};
      std::memcpy(&pkt, raw.data(), sizeof(pkt));
      ankerl::nanobench::doNotOptimizeAway(parser.parsePacket(&pkt, stats));
    }
    ankerl::nanobench::doNotOptimizeAway(stats.processed);
  });

  std::cout << "Ran telemetry_core_v2 performance benchmark.\n";
  return 0;
}
