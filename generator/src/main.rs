use clap::Parser;
use rand::Rng;
use std::fs::File;
use std::io::{BufWriter, Write};
use std::time::{SystemTime, UNIX_EPOCH};

const MAGIC: u32 = 0xDEADBEEF;
const VERSION: u8 = 0x01;

#[derive(Parser)]
#[command(name = "telemetry-generator")]
#[command(about = "Generate binary telemetry test data")]
struct Args {
    /// Number of packets to generate
    #[arg(long, default_value = "100000")]
    packets: u32,

    /// Output file path
    #[arg(long, short, default_value = "test.bin")]
    output: String,

    /// Percentage of corrupted packets (0-100)
    #[arg(long, default_value = "1")]
    corrupt_percent: u8,

    /// Percentage of invalid sensor IDs (0-100)
    #[arg(long, default_value = "0")]
    invalid_sensor_percent: u8,

    /// Percentage of out-of-range values (0-100)
    #[arg(long, default_value = "0")]
    invalid_value_percent: u8,
}

fn generate_packet(
    rng: &mut impl Rng,
    corrupt_checksum: bool,
    invalid_sensor: bool,
    invalid_value: bool,
) -> [u8; 20] {
    let mut packet = [0u8; 20];

    // Magic (4 bytes, little-endian)
    packet[0..4].copy_from_slice(&MAGIC.to_le_bytes());

    // Version (1 byte)
    packet[4] = VERSION;

    // Timestamp (8 bytes, little-endian) - milliseconds since epoch
    let timestamp = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_millis() as u64;
    packet[5..13].copy_from_slice(&timestamp.to_le_bytes());

    // Sensor ID (2 bytes, little-endian) - valid range 1-1000
    let sensor_id: u16 = if invalid_sensor {
        rng.gen_range(1001..=65535)
    } else {
        rng.gen_range(1..=1000)
    };
    packet[13..15].copy_from_slice(&sensor_id.to_le_bytes());

    // Value (4 bytes, float32, little-endian) - valid range -100.0 to 100.0
    let value: f32 = if invalid_value {
        if rng.gen_bool(0.5) {
            rng.gen_range(100.1..1000.0)
        } else {
            rng.gen_range(-1000.0..-100.1)
        }
    } else {
        rng.gen_range(-100.0..=100.0)
    };
    packet[15..19].copy_from_slice(&value.to_le_bytes());

    // Checksum (1 byte) - XOR of all previous 19 bytes
    let mut checksum: u8 = 0;
    for byte in &packet[0..19] {
        checksum ^= byte;
    }

    if corrupt_checksum {
        checksum ^= 0xFF; // Intentionally corrupt
    }

    packet[19] = checksum;
    packet
}

fn main() -> std::io::Result<()> {
    let args = Args::parse();

    let file = File::create(&args.output)?;
    let mut writer = BufWriter::new(file);
    let mut rng = rand::thread_rng();

    let mut stats = Stats::default();

    for _ in 0..args.packets {
        let corrupt_checksum = rng.gen_range(0..100) < args.corrupt_percent;
        let invalid_sensor = rng.gen_range(0..100) < args.invalid_sensor_percent;
        let invalid_value = rng.gen_range(0..100) < args.invalid_value_percent;

        if corrupt_checksum {
            stats.corrupted += 1;
        }
        if invalid_sensor {
            stats.invalid_sensor += 1;
        }
        if invalid_value {
            stats.invalid_value += 1;
        }

        let packet = generate_packet(&mut rng, corrupt_checksum, invalid_sensor, invalid_value);
        writer.write_all(&packet)?;
    }

    writer.flush()?;

    println!("Generated {} packets to '{}'", args.packets, args.output);
    println!("  - Corrupted checksums: {}", stats.corrupted);
    println!("  - Invalid sensor IDs:  {}", stats.invalid_sensor);
    println!("  - Out-of-range values: {}", stats.invalid_value);
    println!(
        "  - Valid packets:       {}",
        args.packets - stats.corrupted - stats.invalid_sensor - stats.invalid_value
    );

    Ok(())
}

#[derive(Default)]
struct Stats {
    corrupted: u32,
    invalid_sensor: u32,
    invalid_value: u32,
}
