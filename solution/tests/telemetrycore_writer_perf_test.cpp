#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>

#include <sqlite3.h>

#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>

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
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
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

int main() {
  constexpr size_t kPacketCount = 5000;
  std::array<telemetrycore::Packet, kPacketCount> packets{};
  for (size_t i = 0; i < kPacketCount; ++i) {
    packets[i] = make_packet(1711000000000ULL + i,
                             static_cast<uint16_t>((i % 1000) + 1), 25.0f);
  }

  ankerl::nanobench::Bench bench;
  bench.minEpochIterations(3).run("telemetry_core_v2::TelemetryWriter x 5k", [&] {
    const auto db_path = make_db_path("telemetrycore_writer_perf");
    std::filesystem::remove(db_path);

    telemetrycore::TelemetryWriter writer(db_path.string());
    if (!writer.start()) {
      throw std::runtime_error("TelemetryWriter start() failed");
    }
    if (!wait_for_state(writer, telemetrycore::TelemetryWriter::State::Running,
                        std::chrono::milliseconds(2000))) {
      throw std::runtime_error("TelemetryWriter did not reach Running state");
    }

    for (const auto& pkt : packets) {
      while (!writer.writePacket(pkt)) {
        std::this_thread::sleep_for(std::chrono::microseconds(50));
      }
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    if (!writer.stop()) {
      throw std::runtime_error("TelemetryWriter stop() failed");
    }

    const size_t rows = count_rows(db_path);
    if (rows != kPacketCount) {
      throw std::runtime_error("Unexpected row count in writer perf test");
    }
    std::filesystem::remove(db_path);
    ankerl::nanobench::doNotOptimizeAway(rows);
  });

  std::cout << "Ran TelemetryWriter performance benchmark.\n";
  return 0;
}
