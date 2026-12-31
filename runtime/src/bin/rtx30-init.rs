use rtx30_runtime::init::{known_target_rtx3060_ga106, run_basic_init, InitPlan, InitStatus};

fn main() {
    let target = known_target_rtx3060_ga106();
    let plan = InitPlan::for_target(target.clone());

    println!("RTX30MetalExperiment - basic init");
    println!(
        "Target: {} (vendor={:#06x} device={:#06x}, vram={} MB)",
        target.name,
        target.vendor_id,
        target.device_id,
        target.vram_bytes / (1024 * 1024)
    );
    println!();

    match run_basic_init(&plan) {
        Ok(report) => {
            for result in report {
                let safety = if result.stage.is_safe_read_only() {
                    "read-only"
                } else {
                    "requires-hw"
                };
                println!(
                    "[{:>12}] {:<24} {} ({})",
                    safety,
                    result.stage.name(),
                    result.detail,
                    match result.status {
                        InitStatus::Ok => "OK",
                        InitStatus::NotImplemented => "NOT_IMPLEMENTED",
                        InitStatus::Skipped => "SKIPPED",
                        InitStatus::Failed => "FAILED",
                    }
                );
            }
        }
        Err(e) => {
            eprintln!("init plan failed: {e}");
            std::process::exit(1);
        }
    }
}
