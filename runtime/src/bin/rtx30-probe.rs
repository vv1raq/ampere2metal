use rtx30_runtime::enumerate_devices;

fn main() {
    println!("RTX30MetalExperiment - real macOS device probe (read-only)\n");
    match enumerate_devices() {
        Ok(devs) => {
            for (i, d) in devs.iter().enumerate() {
                println!("#{}: {}", i, d.name);
                println!("    vendor:  {:#06x}", d.vendor_id);
                println!("    device:  {:#06x}", d.device_id);
                println!("    vram:    {} MB", d.vram_bytes / (1024 * 1024));
            }
        }
        Err(e) => {
            eprintln!("probe failed: {e}");
            std::process::exit(1);
        }
    }
}
