#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>
#include <sqlite3.h>

#include "../telemetry.h"

#ifndef RESULTS_DIR
#define RESULTS_DIR "results"
#endif

namespace
{
    std::filesystem::path resolveInputFilepath()
    {
        const auto cwd = std::filesystem::current_path();
        const auto direct = cwd / "test.bin";
        if (std::filesystem::exists(direct))
        {
            return direct;
        }

        const auto parent = cwd.parent_path() / "test.bin";
        if (std::filesystem::exists(parent))
        {
            return parent;
        }

        throw std::runtime_error("test.bin not found in current or parent directory");
    }

    size_t read_file_packet_by_packet(const std::filesystem::path &path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("cannot open input file: " + path.string());
        }

        std::array<uint8_t, sizeof(telemetry::Packet)> packet{};
        size_t packet_count = 0;
        while (file.read(reinterpret_cast<char *>(packet.data()), packet.size()))
        {
            ++packet_count;
        }
        return packet_count;
    }

    size_t read_file_chunked(const std::filesystem::path &path)
    {
        std::ifstream file(path, std::ios::binary);
        if (!file)
        {
            throw std::runtime_error("cannot open input file: " + path.string());
        }

        constexpr size_t chunkSize = 100;
        std::array<uint8_t, sizeof(telemetry::Packet) * chunkSize> packets{};
        size_t total_bytes = 0;

        while (file)
        {
            file.read(reinterpret_cast<char *>(packets.data()), packets.size());
            const auto bytes = static_cast<size_t>(file.gcount());
            if (bytes == 0)
            {
                break;
            }
            total_bytes += bytes;
        }

        return total_bytes / sizeof(telemetry::Packet);
    }

    size_t read_file_full_size(const std::filesystem::path &path)
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file)
        {
            throw std::runtime_error("cannot open input file: " + path.string());
        }

        const auto size = static_cast<size_t>(file.tellg());
        file.seekg(0, std::ios::beg);

        std::vector<char> bytes(size);
        if (!bytes.empty())
        {
            file.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        }

        return bytes.size() / sizeof(telemetry::Packet);
    }

    void sqlite_exec(sqlite3 *db, const char *sql)
    {
        char *err = nullptr;
        if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK)
        {
            std::string message = err != nullptr ? err : "unknown SQLite error";
            sqlite3_free(err);
            throw std::runtime_error(message);
        }
    }

    sqlite3 *open_in_memory_db()
    {
        sqlite3 *db = nullptr;
        if (sqlite3_open(":memory:", &db) != SQLITE_OK)
        {
            const char *msg = db != nullptr ? sqlite3_errmsg(db) : "cannot open DB";
            std::string error = msg != nullptr ? msg : "cannot open DB";
            if (db != nullptr)
            {
                sqlite3_close(db);
            }
            throw std::runtime_error(error);
        }
        return db;
    }

    void create_table(sqlite3 *db)
    {
        sqlite_exec(db, R"(
            CREATE TABLE telemetry (
                id        INTEGER PRIMARY KEY,
                timestamp INTEGER NOT NULL,
                sensor_id INTEGER NOT NULL,
                value     REAL    NOT NULL
            );
        )");
    }

    size_t sqlite_insert_individual(const std::vector<telemetry::Packet> &packets)
    {
        sqlite3 *db = open_in_memory_db();
        create_table(db);

        sqlite3_stmt *stmt = nullptr;
        sqlite3_prepare_v2(
            db,
            "INSERT INTO telemetry (timestamp, sensor_id, value) VALUES (?, ?, ?);",
            -1, &stmt, nullptr);

        size_t inserted = 0;
        for (const auto &pkt : packets)
        {
            sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(pkt.timestamp));
            sqlite3_bind_int(stmt, 2, pkt.sensor_id);
            sqlite3_bind_double(stmt, 3, static_cast<double>(pkt.value));
            if (sqlite3_step(stmt) == SQLITE_DONE)
            {
                ++inserted;
            }
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);
        return inserted;
    }

    size_t sqlite_insert_batch(const std::vector<telemetry::Packet> &packets)
    {
        sqlite3 *db = open_in_memory_db();
        create_table(db);

        sqlite3_stmt *stmt = nullptr;
        sqlite3_prepare_v2(
            db,
            "INSERT INTO telemetry (timestamp, sensor_id, value) VALUES (?, ?, ?);",
            -1, &stmt, nullptr);

        sqlite_exec(db, "BEGIN TRANSACTION;");
        size_t inserted = 0;
        for (const auto &pkt : packets)
        {
            sqlite3_bind_int64(stmt, 1, static_cast<sqlite3_int64>(pkt.timestamp));
            sqlite3_bind_int(stmt, 2, pkt.sensor_id);
            sqlite3_bind_double(stmt, 3, static_cast<double>(pkt.value));
            if (sqlite3_step(stmt) == SQLITE_DONE)
            {
                ++inserted;
            }
            sqlite3_reset(stmt);
            sqlite3_clear_bindings(stmt);
        }
        sqlite_exec(db, "COMMIT;");

        sqlite3_finalize(stmt);
        sqlite3_close(db);
        return inserted;
    }

    void sqlite_create_table_if_not_exists()
    {
        sqlite3 *db = open_in_memory_db();
        sqlite_exec(db, R"(
            CREATE TABLE IF NOT EXISTS telemetry (
                id          INTEGER PRIMARY KEY,
                timestamp   INTEGER NOT NULL,
                sensor_id   INTEGER NOT NULL,
                value       REAL    NOT NULL,
                received_at DATETIME DEFAULT CURRENT_TIMESTAMP
            );
        )");
        sqlite3_close(db);
    }

    std::string makeResultsFilepath()
    {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
        std::ostringstream ss;
        ss << RESULTS_DIR << "/perf_"
           << std::put_time(&tm, "%Y-%m-%d_%H-%M-%S")
           << ".csv";
        return ss.str();
    }

    template <typename T>
    void write_le(std::array<uint8_t, sizeof(telemetry::Packet)> &buf, size_t offset, T value)
    {
        for (size_t i = 0; i < sizeof(T); ++i)
        {
            buf[offset + i] = static_cast<uint8_t>((static_cast<uint64_t>(value) >> (8 * i)) & 0xFFu);
        }
    }

    std::array<uint8_t, sizeof(telemetry::Packet)> make_valid_packet_bytes(uint64_t timestamp, uint16_t sensor_id, float value)
    {
        std::array<uint8_t, sizeof(telemetry::Packet)> buf{};

        write_le<uint32_t>(buf, 0, telemetry::kMagic);
        buf[4] = telemetry::kVersion;
        write_le<uint64_t>(buf, 5, timestamp);
        write_le<uint16_t>(buf, 13, sensor_id);

        uint32_t raw_value = 0;
        std::memcpy(&raw_value, &value, sizeof(value));
        write_le<uint32_t>(buf, 15, raw_value);

        uint8_t checksum = 0;
        for (size_t i = 0; i < sizeof(telemetry::Packet) - 1; ++i)
        {
            checksum ^= buf[i];
        }
        buf[sizeof(telemetry::Packet) - 1] = checksum;

        return buf;
    }

} // namespace

int main()
{
    constexpr size_t kPacketCount = 50000;
    const auto input_path = resolveInputFilepath();

    std::vector<std::array<uint8_t, sizeof(telemetry::Packet)>> packets;
    std::vector<telemetry::Packet> parsed_packets;
    packets.reserve(kPacketCount);
    parsed_packets.reserve(kPacketCount);

    for (size_t i = 0; i < kPacketCount; ++i)
    {
        packets.push_back(make_valid_packet_bytes(1711000000000ULL + i, static_cast<uint16_t>((i % 1000) + 1), 25.0f));
        telemetry::Packet pkt{};
        telemetry::parser::validatePacket(packets.back().data(), true, pkt);
        parsed_packets.push_back(pkt);
    }

    ankerl::nanobench::Bench validate_bench;
    validate_bench.minEpochIterations(20).run("validate_packet x 50k", [&]
                                              {
        size_t valid = 0;
        telemetry::Packet pkt{};
        for (const auto& raw : packets) {
            if (telemetry::parser::validatePacket(raw.data(), true, pkt) ==
                telemetry::ParseError::NoError) {
                ++valid;
            }
        }
        ankerl::nanobench::doNotOptimizeAway(valid); });

    ankerl::nanobench::Bench sqlite_bench;
    sqlite_bench.minEpochIterations(20).run("sqlite_create_table_if_not_exists", [&]
                                            { sqlite_create_table_if_not_exists(); });

    sqlite_bench.minEpochIterations(3).run("sqlite_insert_individual x 50k", [&]
                                           {
        auto inserted = sqlite_insert_individual(parsed_packets);
        ankerl::nanobench::doNotOptimizeAway(inserted); });

    sqlite_bench.minEpochIterations(3).run("sqlite_insert_batch x 50k", [&]
                                           {
        auto inserted = sqlite_insert_batch(parsed_packets);
        ankerl::nanobench::doNotOptimizeAway(inserted); });

    ankerl::nanobench::Bench io_bench;
    io_bench.minEpochIterations(10).run("read_test_bin_packet_by_packet", [&]
                                        {
        auto count = read_file_packet_by_packet(input_path);
        ankerl::nanobench::doNotOptimizeAway(count); });

    io_bench.minEpochIterations(10).run("read_test_bin_chunked_multi_packets", [&]
                                        {
        auto count = read_file_chunked(input_path);
        ankerl::nanobench::doNotOptimizeAway(count); });

    io_bench.minEpochIterations(10).run("read_test_bin_full_size", [&]
                                        {
        auto count = read_file_full_size(input_path);
        ankerl::nanobench::doNotOptimizeAway(count); });

    std::filesystem::create_directories(RESULTS_DIR);
    const std::string filepath = makeResultsFilepath();
    std::ofstream file(filepath);
    if (file)
    {
        ankerl::nanobench::render(ankerl::nanobench::templates::csv(), validate_bench, file);
        ankerl::nanobench::render(ankerl::nanobench::templates::csv(), sqlite_bench, file);
        ankerl::nanobench::render(ankerl::nanobench::templates::csv(), io_bench, file);
        std::cout << "Results written to: " << filepath << "\n";
    }
    else
    {
        std::cerr << "Failed to open results file: " << filepath << "\n";
    }

    return 0;
}
