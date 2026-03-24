#include <sqlite3.h>

#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>

#include "telemetry.h"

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

inline int runTelemetry(const CliArgs& args) {
  const auto t_total_start = Clock::now();
  telemetry::ReadStats stats{0};

  const auto t_read_start = Clock::now();
  bool is_little_endian = telemetry::isLittleEndianRuntime();
  auto packets =
      telemetry::reader::readPackets(args.input_path, is_little_endian, stats);
  const double read_ms = Ms(Clock::now() - t_read_start).count();

  const auto t_store_start = Clock::now();
  sqlite3* db = nullptr;
  if (sqlite3_open(args.db_path.c_str(), &db) != SQLITE_OK) {
    std::cerr << "cannot open db: " << sqlite3_errmsg(db) << "\n";
    return 1;
  }

  telemetry::writer::createTable(db);
  telemetry::writer::storePackets(db, packets);
  const double store_ms = Ms(Clock::now() - t_store_start).count();
  sqlite3_close(db);

  const double total_ms = Ms(Clock::now() - t_total_start).count();
  auto totalProcessed = stats.processed + stats.skipped_bad_magic +
                        stats.skipped_bad_version + stats.skipped_bad_checksum +
                        stats.skipped_bad_sensor + stats.skipped_bad_value;
  const double packets_per_sec = totalProcessed / (total_ms / 1000.0);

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

}  // namespace

int main(int argc, char* argv[]) {
  CliArgs args;
  if (!parseArgs(argc, argv, args)) {
    std::cerr << "Usage: " << argv[0]
              << " --input <input.bin> --db <db.sqlite>\n";
    return 1;
  }

  return runTelemetry(args);
}
