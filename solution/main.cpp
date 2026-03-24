#include <sqlite3.h>

#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <string>

#include "telemetry.h"
#include "telemetrycore.h"

using Clock = std::chrono::steady_clock;
using Ms = std::chrono::duration<double, std::milli>;

namespace {
struct CliArgs {
  std::string input_path;
  std::string db_path;
};

bool parseArgs(int argc, char* argv[], CliArgs& out) {
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--input") {
      if (i + 1 >= argc) {
        std::cerr << "missing value for --input\n";
        return false;
      }
      out.input_path = argv[++i];
      continue;
    }
    if (arg == "--db") {
      if (i + 1 >= argc) {
        std::cerr << "missing value for --db\n";
        return false;
      }
      out.db_path = argv[++i];
      continue;
    }
    std::cerr << "unknown argument: " << arg << "\n";
    return false;
  }

  if (out.input_path.empty() || out.db_path.empty()) {
    std::cerr << "both --input and --db are required\n";
    return false;
  }

  return true;
}

std::string fmt(size_t n) {
  std::string s = std::to_string(n);
  for (int i = static_cast<int>(s.size()) - 3; i > 0; i -= 3)
    s.insert(static_cast<size_t>(i), ",");
  return s;
};

std::vector<double> v1PacketPerSecValues;
std::vector<double> v2PacketPerSecValues;

inline int runTelemetry(const CliArgs& args) {
  const auto t_total_start = Clock::now();
  telemetry::ReadStats stats{0};
  const auto t_read_start = Clock::now();
  bool is_little_endian = telemetry::isLittleEndianRuntime();
  auto packets =
      telemetry::reader::readPackets(args.input_path, is_little_endian, stats);
  const double read_ms = Ms(Clock::now() - t_read_start).count();

  sqlite3* db = nullptr;
  if (sqlite3_open(args.db_path.c_str(), &db) != SQLITE_OK) {
    std::cerr << "cannot open db: " << sqlite3_errmsg(db) << "\n";
    return 1;
  }

  telemetry::writer::createTable(db);
  const auto t_store_start = Clock::now();
  telemetry::writer::storePackets(db, packets);
  const double store_ms = Ms(Clock::now() - t_store_start).count();
  sqlite3_close(db);

  const double total_ms = Ms(Clock::now() - t_total_start).count();
  auto totalProcessed = stats.processed + stats.skipped_bad_magic +
                        stats.skipped_bad_version + stats.skipped_bad_checksum +
                        stats.skipped_bad_sensor + stats.skipped_bad_value;
  const double packets_per_sec = totalProcessed / (total_ms / 1000.0);

  v1PacketPerSecValues.push_back(packets_per_sec);

  std::cout << "# Running on a " << (is_little_endian ? "little" : "big")
            << "-endian machine\n";
  std::cout << "# Output:\n";
  std::cout << "# Processed: " << fmt(stats.processed) << " packets\n";
  std::cout << "# Skipped (bad magic): " << fmt(stats.skipped_bad_magic)
            << "\n";
  std::cout << "# Skipped (bad version): " << fmt(stats.skipped_bad_version)
            << "\n";
  std::cout << "# Skipped (bad checksum): " << fmt(stats.skipped_bad_checksum)
            << "\n";
  std::cout << "# Skipped (invalid sensor): " << fmt(stats.skipped_bad_sensor)
            << "\n";
  std::cout << "# Skipped (invalid value): " << fmt(stats.skipped_bad_value)
            << "\n";
  std::cout << std::fixed << std::setprecision(1);
  std::cout << "# Read+parse time: " << read_ms << "ms\n";
  std::cout << "# SQLite write time: " << store_ms << "ms\n";
  std::cout << "# Total time: " << total_ms << "ms\n";
  std::cout << "# Rate: " << fmt(static_cast<size_t>(packets_per_sec))
            << " packets/sec\n";

  return 0;
}

inline int runTelemetryV2(const CliArgs& args) {
  const auto t_total_start = Clock::now();
  telemetrycore::ReadStats stats{0};
  const auto isLittleEndian = telemetrycore::isLittleEndianRuntime();
  auto writer = telemetrycore::TelemetryWriter(args.db_path);
  if (!writer.start()) {
    std::cerr << "failed to start telemetry writer\n";
    return 1;
  }
  auto parser = telemetrycore::TelemetryParser(isLittleEndian);
  telemetrycore::TelemetryProcessor processor(args.input_path);
  size_t totalProcessed = processor.process(parser, writer, stats);

  const double total_ms = Ms(Clock::now() - t_total_start).count();
  const double packets_per_sec = totalProcessed / (total_ms / 1000.0);

  v2PacketPerSecValues.push_back(packets_per_sec);

  std::cout << "# Running on a " << (isLittleEndian ? "little" : "big")
            << "-endian machine\n";
  std::cout << "# Output:\n";
  std::cout << "# Processed: " << fmt(stats.processed) << " packets\n";
  std::cout << "# Skipped (bad magic): " << fmt(stats.skippedBadMagic) << "\n";
  std::cout << "# Skipped (bad version): " << fmt(stats.skippedBadVersion)
            << "\n";
  std::cout << "# Skipped (bad checksum): " << fmt(stats.skippedBadChecksum)
            << "\n";
  std::cout << "# Skipped (invalid sensor): " << fmt(stats.skippedBadSensor)
            << "\n";
  std::cout << "# Skipped (invalid value): " << fmt(stats.skippedBadValue)
            << "\n";
  std::cout << std::fixed << std::setprecision(1);

  std::cout << "# Total time: " << total_ms << "ms\n";
  std::cout << "# Rate: " << fmt(static_cast<size_t>(packets_per_sec))
            << " packets/sec\n";
  return 0;
}

double calculateVariance(double mean, const std::vector<double>& data) {
  if (data.empty()) return 0.0;

  double sum = 0.0;
  for (const auto& x : data) {
    double diff = x - mean;
    sum += diff * diff;
  }

  return sum / data.size();
}

void printSummary(std::vector<double>& packetPerSecValues, const char* label) {
  std::cout << "\n=== Summary ===\n";
  auto mean = std::accumulate(packetPerSecValues.begin(),
                              packetPerSecValues.end(), 0.0) /
              packetPerSecValues.size();
  std::cout << "Average " << label << " Packets/sec: " << mean << "\n";
  auto variance = calculateVariance(mean, packetPerSecValues);
  std::cout << "Variance " << label << " Packets/sec: " << variance << "\n";
    std::cout << "=============";
}
}  // namespace

int main(int argc, char* argv[]) {
  CliArgs args;
  if (!parseArgs(argc, argv, args)) {
    std::cerr << "Usage: " << argv[0]
              << " --input <input.bin> --db <db.sqlite>\n";
    return 1;
  }

  int result = 0;

  for (size_t i = 0; i < 10; i++) {
    result = runTelemetry(args);
    if (result != 0) {
      std::cerr << "runTelemetry failed...\n";
      return result;
    }
    std::cout << "\n=== Running Telemetry V2 ===\n\n";
    result = runTelemetryV2(args);
    if (result != 0) {
      std::cerr << "runTelemetryV2 failed...\n";
      return result;
    }
  }

  printSummary(v1PacketPerSecValues, "V1");
  printSummary(v2PacketPerSecValues, "V2");

  return result;
}
