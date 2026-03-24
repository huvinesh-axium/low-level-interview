#include <gtest/gtest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <string>
#include <thread>

#include <sqlite3.h>

#include "../telemetrycore.h"

namespace {

std::filesystem::path make_db_path(const char* prefix) {
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  return std::filesystem::temp_directory_path() /
         (std::string(prefix) + "_" + std::to_string(now) + ".db");
}

bool wait_for_state(telemetrycore::TelemetryWriter& writer,
                    telemetrycore::TelemetryWriter::State expected,
                    std::chrono::milliseconds timeout) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    if (writer.getState() == expected) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return writer.getState() == expected;
}

size_t count_rows(const std::filesystem::path& db_path) {
  sqlite3* db = nullptr;
  if (sqlite3_open(db_path.string().c_str(), &db) != SQLITE_OK) {
    if (db != nullptr) {
      sqlite3_close(db);
    }
    return 0;
  }

  sqlite3_stmt* stmt = nullptr;
  sqlite3_prepare_v2(db, "SELECT COUNT(*) FROM telemetry;", -1, &stmt, nullptr);
  size_t rows = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    rows = static_cast<size_t>(sqlite3_column_int64(stmt, 0));
  }
  sqlite3_finalize(stmt);
  sqlite3_close(db);
  return rows;
}

telemetrycore::Packet make_packet(uint64_t ts, uint16_t sensor_id, float value) {
  telemetrycore::Packet pkt{};
  pkt.magic = telemetrycore::kMagic;
  pkt.version = telemetrycore::kVersion;
  pkt.timestamp = ts;
  pkt.sensor_id = sensor_id;
  pkt.value = value;

  uint8_t checksum = 0;
  auto* bytes = reinterpret_cast<const uint8_t*>(&pkt);
  for (size_t i = 0; i < sizeof(telemetrycore::Packet) - 1; ++i) {
    checksum ^= bytes[i];
  }
  pkt.checksum = checksum;
  return pkt;
}

}  // namespace

TEST(TelemetryCoreWriterTest, StartAndStopTransitionToExpectedStates) {
  const auto db_path = make_db_path("telemetrycore_writer_state");
  std::filesystem::remove(db_path);

  telemetrycore::TelemetryWriter writer(db_path.string());
  EXPECT_TRUE(writer.start());
  EXPECT_TRUE(wait_for_state(writer, telemetrycore::TelemetryWriter::State::Running,
                             std::chrono::milliseconds(2000)));
  EXPECT_EQ(writer.getState(), telemetrycore::TelemetryWriter::State::Running);
  EXPECT_TRUE(writer.stop());
  EXPECT_EQ(writer.getState(), telemetrycore::TelemetryWriter::State::Stopped);

  std::filesystem::remove(db_path);
}

TEST(TelemetryCoreWriterTest, WritesPacketsToSQLite) {
  const auto db_path = make_db_path("telemetrycore_writer_insert");
  std::filesystem::remove(db_path);

  telemetrycore::TelemetryWriter writer(db_path.string());
  ASSERT_TRUE(writer.start());
  ASSERT_TRUE(wait_for_state(writer, telemetrycore::TelemetryWriter::State::Running,
                             std::chrono::milliseconds(2000)));

  constexpr size_t kPacketCount = 100;
  for (size_t i = 0; i < kPacketCount; ++i) {
    const auto pkt = make_packet(1711000000000ULL + i,
                                 static_cast<uint16_t>((i % 1000) + 1), 25.0f);
    ASSERT_TRUE(writer.writePacket(pkt));
  }

  std::this_thread::sleep_for(std::chrono::milliseconds(250));
  ASSERT_TRUE(writer.stop());

  const size_t rows = count_rows(db_path);
  EXPECT_EQ(rows, kPacketCount);

  std::filesystem::remove(db_path);
}
