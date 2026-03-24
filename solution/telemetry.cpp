#include "telemetry.h"

#include <sqlite3.h>

#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <type_traits>

namespace telemetry {
constexpr size_t kPacketChunkSize = 1024;  // 1 MB

bool isLittleEndianRuntime() {
  int num = 1;
  return (*reinterpret_cast<char*>(&num) == 1);
}

template <typename T>
static T swapEndianValue(T value) {
  static_assert(std::is_trivially_copyable<T>::value,
                "swapEndianValue requires trivially copyable type");

  uint8_t* src = reinterpret_cast<uint8_t*>(&value);
  T out{};
  uint8_t* dst = reinterpret_cast<uint8_t*>(&out);

  for (size_t i = 0; i < sizeof(T); ++i) dst[i] = src[sizeof(T) - 1 - i];

  return out;
}

static void copyDataEndianness(const Packet* packet, Packet& pkt,
                               bool is_little_endian) {
  pkt = *packet;
  if (!is_little_endian) {
    pkt.magic = swapEndianValue(pkt.magic);
    pkt.timestamp = swapEndianValue(pkt.timestamp);
    pkt.sensor_id = swapEndianValue(pkt.sensor_id);
    pkt.value = swapEndianValue(pkt.value);
  }
}

namespace parser {

ParseError parsePacket(const uint8_t* buf, bool is_little_endian, Packet& pkt) {
  copyDataEndianness(reinterpret_cast<const Packet*>(buf), pkt,
                     is_little_endian);

  if (pkt.magic != kMagic) {
    return ParseError::BadMagic;
  }

  if (pkt.version != kVersion) {
    return ParseError::BadVersion;
  }

  if (pkt.sensor_id < kMinSensorId || pkt.sensor_id > kMaxSensorId) {
    return ParseError::BadSensorId;
  }

  if (pkt.value < kMinValue || pkt.value > kMaxValue) {
    return ParseError::BadValue;
  }

  uint8_t xor_sum = 0;
  for (int i = 0; i < sizeof(Packet) - 1; ++i) {
    xor_sum ^= buf[i];
  }
  if (xor_sum != pkt.checksum) {
    return ParseError::BadChecksum;
  }

  return ParseError::NoError;
}

}  // namespace parser

namespace reader {

std::vector<Packet> readPackets(const std::string& path, bool is_little_endian,
                                ReadStats& stats) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    throw std::runtime_error("cannot open file: " + path);
  }

  file.seekg(0, std::ios::end);
  std::streamsize fileSize = file.tellg();
  file.seekg(0, std::ios::beg);

  std::vector<Packet> packets;
  auto packetCount = static_cast<size_t>(fileSize) / sizeof(Packet);
  packets.reserve(packetCount);
  uint8_t buf[sizeof(Packet) * kPacketChunkSize];
  Packet pkt{0};

  auto parseBuffer = [&](size_t bytesRead) {
    size_t packetCount = bytesRead / sizeof(Packet);
    for (size_t i = 0; i < packetCount; i++) {
      auto err =
          parser::parsePacket(buf + i * sizeof(Packet), is_little_endian, pkt);
      if (err != ParseError::NoError) {
        switch (err) {
          case ParseError::BadMagic:
            ++stats.skipped_bad_magic;
            break;
          case ParseError::BadVersion:
            ++stats.skipped_bad_version;
            break;
          case ParseError::BadChecksum:
            ++stats.skipped_bad_checksum;
            break;
          case ParseError::BadSensorId:
            ++stats.skipped_bad_sensor;
            break;
          case ParseError::BadValue:
            ++stats.skipped_bad_value;
            break;
          default:
            break;
        }
        continue;
      }
      packets.push_back(pkt);
      ++stats.processed;
    }
  };

  while (file.read(reinterpret_cast<char*>(buf), sizeof(buf))) {
    parseBuffer(static_cast<size_t>(file.gcount()));
  }

  // Partial final read (file size not a multiple of the buffer size).
  if (const size_t remaining = static_cast<size_t>(file.gcount()))
    parseBuffer(remaining);

  return packets;
}

}  // namespace reader

namespace {

bool dbExec(sqlite3* db, const char* sql) {
  char* errmsg = nullptr;
  if (sqlite3_exec(db, sql, nullptr, nullptr, &errmsg) != SQLITE_OK) {
    std::string err = errmsg;
    sqlite3_free(errmsg);
    return false;
  }
  return true;
}

bool createTable(sqlite3* db) {
  if (!dbExec(db, "PRAGMA journal_mode = WAL;")) return false;
  if (!dbExec(db, "PRAGMA synchronous = OFF;")) return false;
  if (!dbExec(db, "PRAGMA cache_size = -65536;"))
    return false;  // 64 MB page cache

  if (!dbExec(db, R"(
          CREATE TABLE IF NOT EXISTS telemetry (
              id          INTEGER PRIMARY KEY,
              timestamp   INTEGER NOT NULL,
              sensor_id   INTEGER NOT NULL,
              value       REAL    NOT NULL,
              received_at DATETIME DEFAULT CURRENT_TIMESTAMP
          );
      )")) {
    return false;
  }
  return true;
}

}  // namespace

writer::~writer() {
  if (db_) {
    sqlite3_close(db_);
  }
}

bool writer::initialize(const char* db_path) {
  if (sqlite3_open(db_path, &db_) != SQLITE_OK) {
    return false;
  }
  return createTable(db_);
}

bool writer::storePackets(const std::vector<Packet>& packets) {
  sqlite3_stmt* stmt = nullptr;
  sqlite3_prepare_v2(
      db_,
      "INSERT INTO telemetry (timestamp, sensor_id, value) VALUES (?, ?, ?);",
      -1, &stmt, nullptr);

  if (!dbExec(db_, "BEGIN TRANSACTION;")) {
    sqlite3_finalize(stmt);
    return false;
  }
  
  for (const auto& pkt : packets) {
    sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(pkt.timestamp));
    sqlite3_bind_int(stmt, 2, pkt.sensor_id);
    sqlite3_bind_double(stmt, 3, static_cast<double>(pkt.value));
    sqlite3_step(stmt);
    sqlite3_reset(stmt);
  }

  if (!dbExec(db_, "COMMIT;")) {
    sqlite3_finalize(stmt);
    return false;
  }

  sqlite3_finalize(stmt);
  return true;
}

}  // namespace telemetry