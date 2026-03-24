#include "telemetrycore.h"

#include <sqlite3.h>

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

bool TelemetryParser::parsePacket(Packet* mutableData, ReadStats& stats) {
  if (!is_little_endian_) {
    mutableData->magic = swapEndianValue(mutableData->magic);
    mutableData->timestamp = swapEndianValue(mutableData->timestamp);
    mutableData->sensor_id = swapEndianValue(mutableData->sensor_id);
    mutableData->value = swapEndianValue(mutableData->value);
  }

  if (mutableData->magic != kMagic) {
    ++stats.skipped_bad_magic;
    return false;
  }

  if (mutableData->version != kVersion) {
    ++stats.skipped_bad_version;
    return false;
  }

  if (mutableData->sensor_id < kMinSensorId ||
      mutableData->sensor_id > kMaxSensorId) {
    ++stats.skipped_bad_sensor;
    return false;
  }

  if (mutableData->value < kMinValue || mutableData->value > kMaxValue) {
    ++stats.skipped_bad_value;
    return false;
  }

  uint8_t xor_sum = 0;
  uint8_t* bytes = reinterpret_cast<uint8_t*>(mutableData);
  for (size_t i = 0; i < sizeof(Packet) - 1; ++i) {
    xor_sum ^= bytes[i];
  }
  if (xor_sum != mutableData->checksum) {
    ++stats.skipped_bad_checksum;
    return false;
  }

  ++stats.processed;
  return true;
}

}  // namespace telemetrycore