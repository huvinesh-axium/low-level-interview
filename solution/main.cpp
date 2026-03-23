#include <iostream>
#include <string>

#include <sqlite3.h>

#include "telemetry.h"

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

}  // namespace

int main(int argc, char* argv[]) {
  CliArgs args;
  if (!parseArgs(argc, argv, args)) {
    std::cerr << "Usage: " << argv[0] << " --input <input.bin> --db <db.sqlite>\n";
    return 1;
  }

  bool is_little_endian = telemetry::isLittleEndianRuntime();
  std::cout << "Running on a " << (is_little_endian ? "little" : "big")
            << "-endian machine\n";

  auto packets = telemetry::reader::readPackets(args.input_path, is_little_endian);
  std::cout << "valid packets: " << packets.size() << "\n";

  sqlite3* db = nullptr;
  if (sqlite3_open(args.db_path.c_str(), &db) != SQLITE_OK) {
    std::cerr << "cannot open db: " << sqlite3_errmsg(db) << "\n";
    return 1;
  }

  telemetry::writer::storePackets(db, packets);
  sqlite3_close(db);

  std::cout << "stored to: " << args.db_path << "\n";
  return 0;
}
