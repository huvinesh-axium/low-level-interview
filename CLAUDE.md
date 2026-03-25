# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Purpose

This is an **interviewer-side** repository for a low-level systems interview. The interviewer uses the generator to produce binary test data, then gives candidates the `test.bin` file and `docs/PROBLEM.md` to implement a solution.

## Generator (Rust)

Build and run the data generator:

```bash
cd generator
cargo build --release
./target/release/telemetry-generator --packets 100000 --output ../test.bin
```

Generator options:
- `--packets <N>` — number of packets (default: 100000)
- `--corrupt-percent <N>` — % with bad checksums (default: 1)
- `--invalid-sensor-percent <N>` — % with sensor ID outside 1–1000 (default: 0)
- `--invalid-value-percent <N>` — % with value outside -100.0–100.0 (default: 0)

## Binary Protocol (20 bytes per packet, all fields little-endian)

| Offset | Size | Field | Valid Value |
|--------|------|-------|-------------|
| 0 | 4 | Magic (uint32) | `0xDEADBEEF` |
| 4 | 1 | Version (uint8) | `0x01` |
| 5 | 8 | Timestamp (uint64) | Unix epoch ms |
| 13 | 2 | Sensor ID (uint16) | 1–1000 |
| 15 | 4 | Value (float32 IEEE 754) | -100.0 to 100.0 |
| 19 | 1 | Checksum (uint8) | XOR of bytes 0–18 |

## Candidate Solution

Candidates write their solution in `solution/`. The solution must:
- Accept `--input <file>` and `--db <file>` CLI args
- Parse and validate each 20-byte packet (skip invalid ones with logging)
- Insert valid packets into SQLite table `telemetry(id, timestamp, sensor_id, value, received_at)`
- Use batch inserts and stream processing to hit ≥50,000 packets/sec

**Rust setup:**
```bash
cd solution
cargo init --name telemetry-ingester
cargo add clap --features derive
cargo add rusqlite --features bundled
cargo run --release -- --input ../test.bin --db telemetry.db
```

**C++ setup (Linux/macOS):**
```bash
cd solution
g++ -std=c++17 -O2 -o telemetry_ingester main.cpp -lsqlite3
./telemetry_ingester --input ../test.bin --db telemetry.db
```

**Verify results:**
```bash
sqlite3 telemetry.db "SELECT COUNT(*), AVG(value), MIN(sensor_id), MAX(sensor_id) FROM telemetry;"
```

## What to Observe in Candidates

- Endianness handling (little-endian fields)
- Checksum calculation (XOR of bytes 0–18)
- Error handling per packet type (bad magic, bad version, bad checksum, out-of-range sensor/value)
- Batch insert strategy vs. per-row transactions
- LLM usage patterns
