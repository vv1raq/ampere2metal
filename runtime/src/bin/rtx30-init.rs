use rtx30_runtime::init::{known_target_rtx3060_ga106, run_basic_init, InitPlan};

fn main() {
    let target = known_target_rtx3060_ga106();
    let plan = InitPlan::for_target(target.clone());

    println!("RTX30MetalExperiment - basic init scaffold");
    println!("Target: {} (vendor={:#06x} device={:#06x}, vram={} MB)",
        target.name,
        target.vendor_id,
        target.device_id,
        target.vram_bytes / (1024 * 1024)
    );
    println!();

    match run_basic_init(&plan) {
        Ok(report) => {
            for (stage, status) in report {
                let safety = if stage.is_safe_read_only() { "read-only" } else { "requires-hw" };
                println!("[{:>12}] {:<24} {}", safety, stage.name(), status);
            }
        }
        Err(e) => {
            eprintln!("init plan failed: {e}");
            std::process::exit(1);
        }
    }
}
