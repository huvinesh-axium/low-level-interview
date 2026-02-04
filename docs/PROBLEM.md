# Binary Telemetry Data Ingestion

## Scenario
Parse a binary telemetry stream (like IoT sensor data or network packets) and store it in SQLite with proper validation.

---

## Binary Protocol Specification

### Packet Format
Each record is a fixed-size binary packet (20 bytes):

```
┌─────────────┬──────────┬───────────┬─────────┬──────────┬──────────┐
│   Magic     │ Version  │ Timestamp │ Sensor  │  Value   │ Checksum │
│  (4 bytes)  │ (1 byte) │ (8 bytes) │ (2 bytes)│ (4 bytes)│ (1 byte) │
└─────────────┴──────────┴───────────┴─────────┴──────────┴──────────┘
    0xDEADBEEF    0x01      Unix epoch   uint16    float32    XOR of all
```

### Field Details
| Field | Size | Type | Endianness | Valid Range |
|-------|------|------|------------|-------------|
| Magic | 4 bytes | uint32 | Little | Must be `0xDEADBEEF` |
| Version | 1 byte | uint8 | N/A | Must be `0x01` |
| Timestamp | 8 bytes | uint64 | Little | Unix epoch (milliseconds) |
| Sensor ID | 2 bytes | uint16 | Little | 1-1000 |
| Value | 4 bytes | float32 (IEEE 754) | Little | -100.0 to 100.0 |
| Checksum | 1 byte | uint8 | N/A | XOR of previous 19 bytes |

---

## Requirements

### 1. Binary Parsing
- Read from a binary file containing multiple packets
- Parse each 20-byte packet
- Validate magic number, version, and checksum
- Handle endianness correctly (little-endian)
- Skip/log invalid packets

### 2. Database Storage
```sql
CREATE TABLE telemetry (
    id INTEGER PRIMARY KEY,
    timestamp INTEGER NOT NULL,
    sensor_id INTEGER NOT NULL,
    value REAL NOT NULL,
    received_at DATETIME DEFAULT CURRENT_TIMESTAMP
);
```

### 3. Error Handling
- Invalid magic number → skip packet, log error
- Checksum mismatch → skip packet, log error
- Sensor ID out of range → skip packet, log error
- Value out of range → skip packet, log error
- Truncated file (incomplete packet) → handle gracefully

### 4. Performance Target
- Process **at least 50,000 packets/second**
- Use batch inserts (not individual transactions)
- Stream processing (don't load entire file into memory)

---

## Expected Output

```bash
./telemetry_ingester --input test.bin --db telemetry.db

# Output:
# Processed: 99,123 packets
# Skipped (bad magic): 0
# Skipped (bad version): 0
# Skipped (bad checksum): 877
# Skipped (invalid sensor): 0
# Skipped (invalid value): 0
# Total time: 1.2s
# Rate: 82,602 packets/sec
```

---

## Verification

```bash
sqlite3 telemetry.db "SELECT COUNT(*), AVG(value), MIN(sensor_id), MAX(sensor_id) FROM telemetry;"
```

---

## Bonus (If Time Permits)

- [ ] Unit tests for checksum validation
- [ ] Benchmark: single vs batch inserts
- [ ] Add `--big-endian` flag support
- [ ] Multi-threaded parsing
- [ ] Memory-mapped file I/O
- [ ] Database indexes on `sensor_id` and `timestamp`
