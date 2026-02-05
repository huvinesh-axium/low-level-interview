# Binary Telemetry Ingestion Interview

Low-level systems interview focused on binary protocol parsing, endianness handling, and database integration.

## Structure

```
├── generator/          # Rust tool to generate test binary data
├── solution/           # Candidate writes their solution here
├── docs/              # Problem specification
│   └── PROBLEM.md
└── test.bin           # Generated test data (after running generator)
```

## For Candidates

1. Fork this repo
2. Build the generator: `cd generator && cargo build --release`
3. Generate test data: `./target/release/telemetry-generator --packets 100000 --output ../test.bin`
4. Write your solution in `solution/`
5. See `docs/PROBLEM.md` for full specification

## Language Options

You may implement your solution in **Rust** or **C++**. Both are well-suited for this low-level systems task.

### Rust

```bash
cd solution
cargo init --name telemetry_ingester
cargo add rusqlite byteorder  # Recommended dependencies
cargo build --release
./target/release/telemetry_ingester --input ../test.bin --db telemetry.db
```

### C++

```bash
cd solution
```

**Linux/macOS (g++ or clang++):**
```bash
g++ -std=c++17 -O2 -o telemetry_ingester main.cpp -lsqlite3
./telemetry_ingester --input ../test.bin --db telemetry.db
```

**Windows (MSVC):**
```powershell
cl /std:c++17 /O2 main.cpp /link sqlite3.lib
.\telemetry_ingester.exe --input ..\test.bin --db telemetry.db
```

**SQLite installation:**
| OS | Command |
|----|---------|
| Ubuntu/Debian | `sudo apt install libsqlite3-dev` |
| macOS | `brew install sqlite` |
| Windows | Download from [sqlite.org](https://www.sqlite.org/download.html) or use vcpkg: `vcpkg install sqlite3` |

**Recommended libraries:**
- For structured binary parsing, use `<cstring>` with `memcpy` or a library like [cereal](https://uscilab.github.io/cereal/)

## Setup

### 1. Build the generator
```bash
cd generator
cargo build --release
```

### 2. Generate test data
```bash
./target/release/telemetry-generator --packets 100000 --output ../test.bin
```

### 3. Provide to candidate
- `candidate-starter/` directory
- `docs/PROBLEM.md`
- `test.bin`

## Generator Options

```bash
telemetry-generator [OPTIONS]

Options:
  --packets <N>              Number of packets [default: 100000]
  --output <FILE>            Output file [default: test.bin]
  --corrupt-percent <N>      % corrupted checksums [default: 1]
  --invalid-sensor-percent   % invalid sensor IDs [default: 0]
  --invalid-value-percent    % out-of-range values [default: 0]
```

## Interview Timeline (60 min)

| Time | Activity |
|------|----------|
| 0-5 min | Explain protocol, provide test file |
| 5-15 min | Project setup |
| 15-35 min | Implement parser |
| 35-45 min | Database integration |
| 45-55 min | Demo + debugging |
| 55-60 min | Discussion |

## What to Observe

- Endianness handling
- Checksum calculation approach
- Error handling strategy
- Batch insert optimization
- LLM usage patterns
