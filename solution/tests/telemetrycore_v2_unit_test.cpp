#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>

#include "../telemetrycore.h"

namespace {

template <typename T>
void write_le(std::array<uint8_t, sizeof(telemetrycore::Packet)>& buf,
              size_t offset, T value) {
  for (size_t i = 0; i < sizeof(T); ++i) {
    buf[offset + i] =
        static_cast<uint8_t>((static_cast<uint64_t>(value) >> (8 * i)) & 0xFFu);
  }
}

template <typename T>
void write_be(std::array<uint8_t, sizeof(telemetrycore::Packet)>& buf,
              size_t offset, T value) {
  for (size_t i = 0; i < sizeof(T); ++i) {
    size_t dst = offset + (sizeof(T) - 1 - i);
    buf[dst] =
        static_cast<uint8_t>((static_cast<uint64_t>(value) >> (8 * i)) & 0xFFu);
  }
}

std::array<uint8_t, sizeof(telemetrycore::Packet)>
make_valid_packet_bytes_le() {
  std::array<uint8_t, sizeof(telemetrycore::Packet)> buf{};
  write_le<uint32_t>(buf, 0, telemetrycore::kMagic);
  buf[4] = telemetrycore::kVersion;
  write_le<uint64_t>(buf, 5, 1711000000123ULL);
  write_le<uint16_t>(buf, 13, 42);

  const float value = 12.5f;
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

std::array<uint8_t, sizeof(telemetrycore::Packet)>
make_valid_packet_bytes_be() {
  std::array<uint8_t, sizeof(telemetrycore::Packet)> buf{};
  write_be<uint32_t>(buf, 0, telemetrycore::kMagic);
  buf[4] = telemetrycore::kVersion;
  write_be<uint64_t>(buf, 5, 1711000000123ULL);
  write_be<uint16_t>(buf, 13, 42);

  const float value = 12.5f;
  uint32_t raw_value = 0;
  std::memcpy(&raw_value, &value, sizeof(value));
  write_be<uint32_t>(buf, 15, raw_value);

  uint8_t checksum = 0;
  for (size_t i = 0; i < sizeof(telemetrycore::Packet) - 1; ++i) {
    checksum ^= buf[i];
  }
  buf[sizeof(telemetrycore::Packet) - 1] = checksum;
  return buf;
}

}  // namespace

TEST(TelemetryCoreV2ParserTest, AcceptsValidLittleEndianPacket) {
  auto raw = make_valid_packet_bytes_le();
  telemetrycore::Packet pkt{};
  std::memcpy(&pkt, raw.data(), sizeof(pkt));

  telemetrycore::ReadStats stats{};
  telemetrycore::TelemetryParser parser(/*is_little_endian=*/true);
  const bool ok = parser.parsePacket(&pkt, stats);

  EXPECT_TRUE(ok);
  EXPECT_EQ(stats.processed, 1u);
  EXPECT_EQ(stats.skipped_bad_magic, 0u);
  EXPECT_EQ(stats.skipped_bad_version, 0u);
  EXPECT_EQ(stats.skipped_bad_checksum, 0u);
  EXPECT_EQ(stats.skipped_bad_sensor, 0u);
  EXPECT_EQ(stats.skipped_bad_value, 0u);
  EXPECT_EQ(pkt.magic, telemetrycore::kMagic);
  EXPECT_EQ(pkt.version, telemetrycore::kVersion);
  EXPECT_EQ(pkt.sensor_id, 42);
  EXPECT_FLOAT_EQ(pkt.value, 12.5f);
}

TEST(TelemetryCoreV2ParserTest, RejectsBadChecksum) {
  auto raw = make_valid_packet_bytes_le();
  raw[sizeof(telemetrycore::Packet) - 1] ^= 0x1u;
  telemetrycore::Packet pkt{};
  std::memcpy(&pkt, raw.data(), sizeof(pkt));

  telemetrycore::ReadStats stats{};
  telemetrycore::TelemetryParser parser(/*is_little_endian=*/true);
  const bool ok = parser.parsePacket(&pkt, stats);

  EXPECT_FALSE(ok);
  EXPECT_EQ(stats.processed, 0u);
  EXPECT_EQ(stats.skipped_bad_checksum, 1u);
}

TEST(TelemetryCoreV2ParserTest, AcceptsValidPacketOnBigEndianHostEmulation) {
  auto raw = make_valid_packet_bytes_be();
  telemetrycore::Packet pkt{};
  std::memcpy(&pkt, raw.data(), sizeof(pkt));

  telemetrycore::ReadStats stats{};
  telemetrycore::TelemetryParser parser(/*is_little_endian=*/false);
  const bool ok = parser.parsePacket(&pkt, stats);

  EXPECT_TRUE(ok);
  EXPECT_EQ(stats.processed, 1u);
  EXPECT_EQ(pkt.magic, telemetrycore::kMagic);
  EXPECT_EQ(pkt.version, telemetrycore::kVersion);
  EXPECT_EQ(pkt.sensor_id, 42);
  EXPECT_FLOAT_EQ(pkt.value, 12.5f);
}
