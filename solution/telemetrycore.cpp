#include "telemetrycore.h"

#include <sqlite3.h>

#include <stdexcept>
#include <thread>
#include <type_traits>

namespace telemetrycore {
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

  for (size_t i = 0; i < sizeof(T); ++i) {
    dst[i] = src[sizeof(T) - 1 - i];
  }

  return out;
}

inline void dbExec(sqlite3* db, const char* sql) {
  char* errmsg = nullptr;
  if (sqlite3_exec(db, sql, nullptr, nullptr, &errmsg) != SQLITE_OK) {
    std::string err = errmsg;
    sqlite3_free(errmsg);
    throw std::runtime_error("SQLite error: " + err);
  }
}

inline void createTable(sqlite3* db) {
  dbExec(db, "PRAGMA journal_mode = WAL;");
  dbExec(db, "PRAGMA synchronous = OFF;");
  dbExec(db, "PRAGMA cache_size = -65536;");  // 64 MB page cache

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

// ---------------------------------------------------------------------------
// TelemetryParser
// ---------------------------------------------------------------------------

bool TelemetryParser::parsePacket(Packet* mutableData, ReadStats& stats) {
  if (!isLittleEndian_) {
    mutableData->magic = swapEndianValue(mutableData->magic);
    mutableData->timestamp = swapEndianValue(mutableData->timestamp);
    mutableData->sensor_id = swapEndianValue(mutableData->sensor_id);
    mutableData->value = swapEndianValue(mutableData->value);
  }

  if (mutableData->magic != kMagic) {
    ++stats.skippedBadMagic;
    return false;
  }

  if (mutableData->version != kVersion) {
    ++stats.skippedBadVersion;
    return false;
  }

  if (mutableData->sensor_id < kMinSensorId ||
      mutableData->sensor_id > kMaxSensorId) {
    ++stats.skippedBadSensor;
    return false;
  }

  if (mutableData->value < kMinValue || mutableData->value > kMaxValue) {
    ++stats.skippedBadValue;
    return false;
  }

  uint8_t xor_sum = 0;
  uint8_t* bytes = reinterpret_cast<uint8_t*>(mutableData);
  for (size_t i = 0; i < sizeof(Packet) - 1; ++i) {
    xor_sum ^= bytes[i];
  }
  if (xor_sum != mutableData->checksum) {
    ++stats.skippedBadChecksum;
    return false;
  }

  ++stats.processed;
  return true;
}

// ---------------------------------------------------------------------------
// TelemetryWriter
// ---------------------------------------------------------------------------

bool TelemetryWriter::start() {
  if (state_ != State::NotStarted) {
    return false;
  }

  state_ = State::Initializing;
  dbThread_ = std::thread(&TelemetryWriter::dbThreadFunc, this);
  return true;
}

TelemetryWriter::State TelemetryWriter::getState() const {
  return state_.load(std::memory_order_acquire);
}

bool TelemetryWriter::writePacket(const Packet& packet) {
  return packetQueue_.push(packet);
}

bool TelemetryWriter::stop() {
  if (state_ != State::Running) {
    return false;
  }

  state_ = State::Stopped;
  if (dbThread_.joinable()) {
    dbThread_.join();
  }
  if (db_) {
    sqlite3_close(db_);
    db_ = nullptr;
  }
  return true;
}

TelemetryWriter::~TelemetryWriter() { stop(); }

void TelemetryWriter::dbThreadFunc() {
  if (sqlite3_open(dbPath_.c_str(), &db_) != SQLITE_OK) {
    db_ = nullptr;
    state_ = State::Stopped;
    return;
  }

  try {
    createTable(db_);
  } catch (...) {
    sqlite3_close(db_);
    db_ = nullptr;
    state_ = State::Stopped;
    return;
  }

  sqlite3_stmt* stmt = nullptr;
  sqlite3_prepare_v2(
      db_,
      "INSERT INTO telemetry (timestamp, sensor_id, value) VALUES (?, ?, ?);",
      -1, &stmt, nullptr);

  state_ = State::Running;
  while (state_ == State::Running) {
    if (packetQueue_.empty()) {
      continue;
    }
    Packet pkt;
    dbExec(db_, "BEGIN TRANSACTION;");
    while (packetQueue_.pop(pkt) && state_ == State::Running) {
      sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(pkt.timestamp));
      sqlite3_bind_int(stmt, 2, pkt.sensor_id);
      sqlite3_bind_double(stmt, 3, static_cast<double>(pkt.value));
      sqlite3_step(stmt);
      sqlite3_reset(stmt);
    }
    dbExec(db_, "COMMIT;");
  }

  sqlite3_finalize(stmt);
}

// ---------------------------------------------------------------------------
// TelemetryProcessor
// ---------------------------------------------------------------------------

TelemetryProcessor::TelemetryProcessor(const std::string& inputFilePath)
    : inputFile_(inputFilePath, std::ios::binary) {}

size_t TelemetryProcessor::process(TelemetryParser& parser,
                                 TelemetryWriter& writer, ReadStats& stats) {
  if (!inputFile_.is_open()) {
    return 0;
  }
  size_t totalProcessed = 0;

  // Wait until the writer thread has opened the DB and is ready.
  while (writer.getState() != TelemetryWriter::State::Running) {
    std::this_thread::yield();
  }

  auto flushBuffer = [&](size_t bytesRead) {
    const size_t packetCount = bytesRead / sizeof(Packet);
    Packet* pkt = reinterpret_cast<Packet*>(buffer_.data());
    for (size_t i = 0; i < packetCount; ++i) {
      if (parser.parsePacket(pkt, stats)) {
        while (!writer.writePacket(*pkt)) {
          continue;
        }
      }
      ++pkt;
      ++totalProcessed;
    }
  };

  while (inputFile_.read(reinterpret_cast<char*>(buffer_.data()),
                         buffer_.size())) {
    flushBuffer(static_cast<size_t>(inputFile_.gcount()));
  }

  // Partial final read (file size not a multiple of the buffer size).
  if (const size_t remaining = static_cast<size_t>(inputFile_.gcount()))
    flushBuffer(remaining);

  writer.stop();
  return totalProcessed;
}

}  // namespace telemetrycore