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
#include <vector>

#define ANKERL_NANOBENCH_IMPLEMENT
#include <nanobench.h>

#include "../telemetry.h"

#ifndef RESULTS_DIR
#define RESULTS_DIR "results"
#endif

namespace
{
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

    std::vector<std::array<uint8_t, sizeof(telemetry::Packet)>> packets;
    packets.reserve(kPacketCount);

    for (size_t i = 0; i < kPacketCount; ++i)
    {
        packets.push_back(make_valid_packet_bytes(1711000000000ULL + i, static_cast<uint16_t>((i % 1000) + 1), 25.0f));
    }

    ankerl::nanobench::Bench bench;
    bench.minEpochIterations(20).run("validate_packet x 50k", [&]
                                     {
        size_t valid = 0;
        telemetry::Packet pkt{};
        for (const auto& raw : packets) {
            if (telemetry::validator::validatePacket(raw.data(), true, pkt) ==
                telemetry::ParseError::NoError) {
                ++valid;
            }
        }
        ankerl::nanobench::doNotOptimizeAway(valid); });

    std::filesystem::create_directories(RESULTS_DIR);
    const std::string filepath = makeResultsFilepath();
    std::ofstream file(filepath);
    if (file)
    {
        ankerl::nanobench::render(ankerl::nanobench::templates::csv(), bench, file);
        std::cout << "Results written to: " << filepath << "\n";
    }
    else
    {
        std::cerr << "Failed to open results file: " << filepath << "\n";
    }

    return 0;
}
