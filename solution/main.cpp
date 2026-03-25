#include <sqlite3.h>

#include <chrono>
#include <iomanip>
#include <iostream>
#include <numeric>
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
  const auto isLittleEndian = telemetry::isLittleEndianRuntime();
  auto writer = telemetry::TelemetryWriter(args.db_path);
  if (!writer.start()) {
    std::cerr << "failed to start telemetry writer\n";
    return 1;
  }
  auto parser = telemetry::TelemetryParser(isLittleEndian);
  telemetry::TelemetryProcessor processor(args.input_path);
  size_t totalProcessed = processor.process(parser, writer, stats);

  const double total_ms = Ms(Clock::now() - t_total_start).count();
  const double packets_per_sec = totalProcessed / (total_ms / 1000.0);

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
