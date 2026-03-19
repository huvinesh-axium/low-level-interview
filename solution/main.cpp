#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>
#include <sqlite3.h>

// ┌─────────────┬──────────┬───────────┬──────────┬──────────┬──────────┐
// │   Magic     │ Version  │ Timestamp │  Sensor  │  Value   │ Checksum │
// │  (4 bytes)  │ (1 byte) │ (8 bytes) │ (2 bytes)│ (4 bytes)│ (1 byte) │
// └─────────────┴──────────┴───────────┴──────────┴──────────┴──────────┘
//   0xDEADBEEF    0x01      Unix epoch   uint16     float32    XOR of all
#pragma pack(push, 1) // prevent padding
struct Packet
{
    uint32_t magic;     // 0xDEADBEEF
    uint8_t version;    // 0x01
    uint64_t timestamp; // Unix epoch ms
    uint16_t sensor_id; // 1–1000
    float value;        // -100.0 to 100.0
    uint8_t checksum;   // XOR of bytes 0–18
};
#pragma pack(pop)

static_assert(sizeof(Packet) == 20, "Packet must be 20 bytes");

constexpr uint32_t MAGIC = 0xDEADBEEF;
constexpr uint8_t VERSION = 0x01;
constexpr uint16_t MINSENSORID = 1;
constexpr uint16_t MAXSENSORID = 1000;
constexpr float MINVALUE = -100.0f;
constexpr float MAXVALUE = 100.0f;

enum class ParseError
{
    NoError,
    BadMagic,
    BadVersion,
    BadChecksum,
    BadSensorId,
    BadValue,
};

bool isLittleEndian_runtime()
{
    int num = 1;
    // Cast the address of the integer to a char pointer
    // and dereference it to check the value of the first byte.
    // A char is always 1 byte.
    // The least significant byte (1) is stored first
    // The most significant byte (0) is stored first
    return (*reinterpret_cast<char *>(&num) == 1);
}

#ifdef DEBUG
static const char *parse_error_str(ParseError e)
{
    switch (e)
    {
    case ParseError::BadMagic:
        return "bad magic";
    case ParseError::BadVersion:
        return "bad version";
    case ParseError::BadChecksum:
        return "bad checksum";
    case ParseError::BadSensorId:
        return "sensor_id out of range";
    case ParseError::BadValue:
        return "value out of range";
    }
    return "unknown";
}
#endif

template <typename T>
T swap_endian_value(T value)
{
    static_assert(std::is_trivially_copyable<T>::value,
                  "swap_endian_value requires trivially copyable type");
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

inline void copy_data_endianness(const Packet *pkg_org, Packet &pkt, const bool is_little_endian)
{
    pkt = *pkg_org;
    if (!is_little_endian)
    {
        // Convert packet fields from little-endian payload to host-endian.
        pkt.magic = swap_endian_value(pkt.magic);
        pkt.timestamp = swap_endian_value(pkt.timestamp);
        pkt.sensor_id = swap_endian_value(pkt.sensor_id);
        pkt.value = swap_endian_value(pkt.value);
    }
}

// Validates 20 raw bytes. Returns nullopt on success, or a ParseError on failure.
inline ParseError validate_packet(const uint8_t *buf, const bool is_little_endian, Packet &pkt)
{
    copy_data_endianness(reinterpret_cast<const Packet *>(buf), pkt, is_little_endian);

    if (pkt.magic != MAGIC)
        return ParseError::BadMagic;

    if (pkt.version != VERSION)
        return ParseError::BadVersion;

    if (pkt.sensor_id < MINSENSORID || pkt.sensor_id > MAXSENSORID)
        return ParseError::BadSensorId;

    if (pkt.value < MINVALUE || pkt.value > MAXVALUE)
        return ParseError::BadValue;

    uint8_t xor_sum = 0;
    for (int i = 0; i < sizeof(Packet) - 1; ++i)
        xor_sum ^= buf[i];
    if (xor_sum != pkt.checksum)
        return ParseError::BadChecksum;

    return ParseError::NoError;
}

static std::vector<Packet> read_packets(const std::string &path, const bool is_little_endian)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        throw std::runtime_error("cannot open file: " + path);

    std::vector<Packet> packets;
    uint8_t buf[sizeof(Packet)];
    size_t offset = 0;
    Packet pkt{0};

    while (file.read(reinterpret_cast<char *>(buf), sizeof(buf)))
    {
        auto err = validate_packet(buf, is_little_endian, pkt);
        if (err != ParseError::NoError)
        {
#ifdef DEBUG
            std::cerr << "offset " << offset << ": skipping packet — "
                      << parse_error_str(err) << "\n";
#endif
            continue;
        }
        packets.push_back(pkt);
#ifdef DEBUG
        offset += sizeof(Packet);
#endif
    }

    return packets;
}

static void db_exec(sqlite3 *db, const char *sql)
{
    char *errmsg = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &errmsg) != SQLITE_OK)
    {
        std::string err = errmsg;
        sqlite3_free(errmsg);
        throw std::runtime_error("SQLite error: " + err);
    }
}

static void store_packets(sqlite3 *db, const std::vector<Packet> &packets)
{
    db_exec(db, R"(
        CREATE TABLE IF NOT EXISTS telemetry (
            id          INTEGER PRIMARY KEY,
            timestamp   INTEGER NOT NULL,
            sensor_id   INTEGER NOT NULL,
            value       REAL    NOT NULL,
            received_at DATETIME DEFAULT CURRENT_TIMESTAMP
        );
    )");

    sqlite3_stmt *stmt = nullptr;
    sqlite3_prepare_v2(db,
                       "INSERT INTO telemetry (timestamp, sensor_id, value) VALUES (?, ?, ?);",
                       -1, &stmt, nullptr);

    db_exec(db, "BEGIN;");
    for (const auto &pkt : packets)
    {
        sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(pkt.timestamp));
        sqlite3_bind_int(stmt, 2, pkt.sensor_id);
        sqlite3_bind_double(stmt, 3, static_cast<double>(pkt.value));
        sqlite3_step(stmt);
        sqlite3_reset(stmt);
    }
    db_exec(db, "COMMIT;");

    sqlite3_finalize(stmt);
}

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::cerr << "Usage: " << argv[0] << " <input.bin> <db.sqlite>\n";
        return 1;
    }
    bool is_little_endian = isLittleEndian_runtime();
    std::cout << "Running on a " << (is_little_endian ? "little" : "big") << "-endian machine\n";

    auto packets = read_packets(argv[1], is_little_endian);
    std::cout << "valid packets: " << packets.size() << "\n";

    sqlite3 *db = nullptr;
    if (sqlite3_open(argv[2], &db) != SQLITE_OK)
    {
        std::cerr << "cannot open db: " << sqlite3_errmsg(db) << "\n";
        return 1;
    }
    store_packets(db, packets);
    sqlite3_close(db);
    std::cout << "stored to: " << argv[2] << "\n";
    return 0;
}
