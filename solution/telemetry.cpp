#include "telemetry.h"

#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <type_traits>

#include <sqlite3.h>

namespace telemetry
{
  bool isLittleEndianRuntime()
  {
    int num = 1;
    return (*reinterpret_cast<char *>(&num) == 1);
  }

  template <typename T>
  static T swapEndianValue(T value)
  {
    static_assert(std::is_trivially_copyable<T>::value,
                  "swapEndianValue requires trivially copyable type");
    uint8_t src[sizeof(T)] = {0};
    uint8_t dst[sizeof(T)] = {0};
    std::memcpy(src, &value, sizeof(T));
    for (size_t i = 0; i < sizeof(T); ++i)
    {
      dst[i] = src[sizeof(T) - 1 - i];
    }
    T out{};
    std::memcpy(&out, dst, sizeof(T));
    return out;
  }

  static void copyDataEndianness(const Packet *packet, Packet &pkt,
                                 bool is_little_endian)
  {
    pkt = *packet;
    if (!is_little_endian)
    {
      pkt.magic = swapEndianValue(pkt.magic);
      pkt.timestamp = swapEndianValue(pkt.timestamp);
      pkt.sensor_id = swapEndianValue(pkt.sensor_id);
      pkt.value = swapEndianValue(pkt.value);
    }
  }

  namespace parser
  {

    ParseError validatePacket(const uint8_t *buf, bool is_little_endian,
                              Packet &pkt)
    {
      copyDataEndianness(reinterpret_cast<const Packet *>(buf), pkt,
                         is_little_endian);

      if (pkt.magic != kMagic)
      {
        return ParseError::BadMagic;
      }

      if (pkt.version != kVersion)
      {
        return ParseError::BadVersion;
      }

      if (pkt.sensor_id < kMinSensorId || pkt.sensor_id > kMaxSensorId)
      {
        return ParseError::BadSensorId;
      }

      if (pkt.value < kMinValue || pkt.value > kMaxValue)
      {
        return ParseError::BadValue;
      }

      uint8_t xor_sum = 0;
      for (int i = 0; i < sizeof(Packet) - 1; ++i)
      {
        xor_sum ^= buf[i];
      }
      if (xor_sum != pkt.checksum)
      {
        return ParseError::BadChecksum;
      }

      return ParseError::NoError;
    }

  } // namespace parser

  namespace reader
  {

    std::vector<Packet> readPackets(const std::string &path, bool is_little_endian,
                                    ReadStats &stats)
    {
      std::ifstream file(path, std::ios::binary);
      if (!file)
      {
        throw std::runtime_error("cannot open file: " + path);
      }

      std::vector<Packet> packets;
      uint8_t buf[sizeof(Packet)];
      size_t offset = 0;
      Packet pkt{0};

      while (file.read(reinterpret_cast<char *>(buf), sizeof(buf)))
      {
        auto err = parser::validatePacket(buf, is_little_endian, pkt);
        if (err != ParseError::NoError)
        {
          switch (err)
          {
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
          offset += sizeof(Packet);
          continue;
        }
        packets.push_back(pkt);
        ++stats.processed;
        offset += sizeof(Packet);
      }

      return packets;
    }

  } // namespace reader

  namespace
  {

    void dbExec(sqlite3 *db, const char *sql)
    {
      char *errmsg = nullptr;
      if (sqlite3_exec(db, sql, nullptr, nullptr, &errmsg) != SQLITE_OK)
      {
        std::string err = errmsg;
        sqlite3_free(errmsg);
        throw std::runtime_error("SQLite error: " + err);
      }
    }

  } // namespace

  namespace writer
  {

    void createTable(sqlite3 *db)
    {
      dbExec(db, "PRAGMA journal_mode = WAL;");
      dbExec(db, "PRAGMA synchronous = OFF;");
      dbExec(db, "PRAGMA cache_size = -65536;"); // 64 MB page cache

      dbExec(db, R"(
          CREATE TABLE IF NOT EXISTS telemetry (
              id          INTEGER PRIMARY KEY,
              timestamp   INTEGER NOT NULL,
              sensor_id   INTEGER NOT NULL,
              value       REAL    NOT NULL,
              received_at DATETIME DEFAULT CURRENT_TIMESTAMP
          );
      )");
    }

    void storePackets(sqlite3 *db, const std::vector<Packet> &packets)
    {
      sqlite3_stmt *stmt = nullptr;
      sqlite3_prepare_v2(
          db,
          "INSERT INTO telemetry (timestamp, sensor_id, value) VALUES (?, ?, ?);",
          -1, &stmt, nullptr);

      dbExec(db, "BEGIN TRANSACTION;");
      for (const auto &pkt : packets)
      {
        sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(pkt.timestamp));
        sqlite3_bind_int(stmt, 2, pkt.sensor_id);
        sqlite3_bind_double(stmt, 3, static_cast<double>(pkt.value));
        sqlite3_step(stmt);
        sqlite3_reset(stmt);
      }
      dbExec(db, "COMMIT;");

      sqlite3_finalize(stmt);
    }

  } // namespace writer
} // namespace telemetry