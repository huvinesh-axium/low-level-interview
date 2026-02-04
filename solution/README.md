# Telemetry Ingester Solution

Write your solution here.

## Setup

### Rust
```bash
cd solution
cargo init --name telemetry-ingester
cargo add clap --features derive
cargo add rusqlite --features bundled
```

### C++
```bash
cd solution
# Add your CMakeLists.txt and source files
mkdir build && cd build
cmake ..
make
```

## Run

```bash
# Generate test data first (from repo root)
./generator/target/release/telemetry-generator --packets 100000 --output test.bin

# Run your solution
cargo run --release -- --input ../test.bin --db telemetry.db
```

## Verify

```bash
sqlite3 telemetry.db "SELECT COUNT(*) FROM telemetry;"
```

See `../docs/PROBLEM.md` for full specification.
