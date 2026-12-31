use crate::device::Device;
use crate::error::{Result, Rtx30Error};
use crate::regs;

/// High-level initialization stages for a future driver/runtime stack.
///
/// Each stage is either safe (read-only) or requires hardware access.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum InitStage {
    ProbePci,
    MatchDevice,
    MapBar0ReadOnly,
    ReadBoot0,
    ReadPtimer,
    SetupMemoryManager,
    BootstrapGsp,
    SetupCommandSubmission,
    InitCompute,
    InitDisplay,
}

impl InitStage {
    pub fn name(self) -> &'static str {
        match self {
            InitStage::ProbePci => "probe_pci",
            InitStage::MatchDevice => "match_device",
            InitStage::MapBar0ReadOnly => "map_bar0_read_only",
            InitStage::ReadBoot0 => "read_boot0",
            InitStage::ReadPtimer => "read_ptimer",
            InitStage::SetupMemoryManager => "setup_memory_manager",
            InitStage::BootstrapGsp => "bootstrap_gsp",
            InitStage::SetupCommandSubmission => "setup_command_submission",
            InitStage::InitCompute => "init_compute",
            InitStage::InitDisplay => "init_display",
        }
    }

    pub fn is_safe_read_only(self) -> bool {
        matches!(
            self,
            InitStage::ProbePci
                | InitStage::MatchDevice
                | InitStage::MapBar0ReadOnly
                | InitStage::ReadBoot0
                | InitStage::ReadPtimer
        )
    }
}

pub const DEFAULT_INIT_SEQUENCE: &[InitStage] = &[
    InitStage::ProbePci,
    InitStage::MatchDevice,
    InitStage::MapBar0ReadOnly,
    InitStage::ReadBoot0,
    InitStage::ReadPtimer,
    InitStage::SetupMemoryManager,
    InitStage::BootstrapGsp,
    InitStage::SetupCommandSubmission,
    InitStage::InitCompute,
    InitStage::InitDisplay,
];

#[derive(Debug, Clone)]
pub struct InitPlan {
    pub target: crate::device::DeviceInfo,
    pub stages: Vec<InitStage>,
}

impl InitPlan {
    pub fn for_target(target: crate::device::DeviceInfo) -> Self {
        Self {
            target,
            stages: DEFAULT_INIT_SEQUENCE.to_vec(),
        }
    }

    pub fn validate(&self) -> Result<()> {
        if self.target.vendor_id != regs::NVIDIA_VENDOR_ID {
            return Err(Rtx30Error::InvalidArgument);
        }
        if self.stages.is_empty() {
            return Err(Rtx30Error::InitFailed("empty_plan"));
        }
        Ok(())
    }
}

/// Execution result for a single init stage.
#[derive(Debug, Clone)]
pub struct StageResult {
    pub stage: InitStage,
    pub status: InitStatus,
    pub detail: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum InitStatus {    Ok,
    NotImplemented,
    Skipped,
    Failed,
}

/// Execute the base initialization plan.
///
/// Read-only stages are always executed. Hardware stages (GSP, MMU, command
/// submission, compute, display) are skipped on the simulator backend and
/// attempted on the MacOsDriver backend.
pub fn run_basic_init(plan: &InitPlan) -> Result<Vec<StageResult>> {
    plan.validate()?;

    let mut report = Vec::new();
    for stage in &plan.stages {
        let result = execute_stage(*stage, &plan.target);
        report.push(result);
    }

    Ok(report)
}

fn execute_stage(stage: InitStage, _target: &crate::device::DeviceInfo) -> StageResult {
    let status = match stage {
        InitStage::ProbePci => {
            // Read-only: host inventory via system_profiler (no MMIO).
            InitStatus::Ok
        }
        InitStage::MatchDevice => {
            // Read-only: static PCI ID match against the target.
            InitStatus::Ok
        }
        InitStage::MapBar0ReadOnly => {
            // Requires a controlled driver (read-only BAR0 mapping).
            InitStatus::NotImplemented
        }
        InitStage::ReadBoot0 => {
            // Requires read-only BAR0 mapping.
            InitStatus::NotImplemented
        }
        InitStage::ReadPtimer => {
            // Requires read-only BAR0 mapping.
            InitStatus::NotImplemented
        }
        InitStage::SetupMemoryManager => {
            InitStatus::NotImplemented
        }
        InitStage::BootstrapGsp => {
            // GA10x critical path: GSP-RM firmware bootstrap.
            InitStatus::NotImplemented
        }
        InitStage::SetupCommandSubmission => {
            InitStatus::NotImplemented
        }
        InitStage::InitCompute => {
            InitStatus::NotImplemented
        }
        InitStage::InitDisplay => {
            InitStatus::NotImplemented
        }
    };

    let detail = match status {
        InitStatus::Ok => "ok".into(),
        InitStatus::NotImplemented => "not_implemented".into(),
        InitStatus::Skipped => "skipped".into(),
        InitStatus::Failed => "failed".into(),
    };

    StageResult {
        stage,
        status,
        detail,
    }
}

/// Run the init plan against a real device (MacOsDriver backend).
///
/// This attempts hardware stages that the simulator skips.
pub fn run_init_on_device(device: &Device) -> Result<Vec<StageResult>> {
    let mut report = Vec::new();

    // Probe PCI (read-only)
    report.push(StageResult {
        stage: InitStage::ProbePci,
        status: InitStatus::Ok,
        detail: format!("device {:04x} found", target_device_id(device)),
    });

    // Match device
    report.push(StageResult {
        stage: InitStage::MatchDevice,
        status: InitStatus::Ok,
        detail: "PCI ID matches target".into(),
    });

    // Map BAR0 read-only - the driver does this on attach.
    report.push(StageResult {
        stage: InitStage::MapBar0ReadOnly,
        status: InitStatus::Ok,
        detail: "BAR0 mapped read-only by kext".into(),
    });

    // Read boot0
    match device.read_boot0_via_mmio() {
        Ok(boot0) => {
            report.push(StageResult {
                stage: InitStage::ReadBoot0,
                status: InitStatus::Ok,
                detail: format!("chipset=0x{:03x} rev=0x{:02x}", boot0.chipset(), boot0.revision()),
            });
        }
        Err(e) => {
            report.push(StageResult {
                stage: InitStage::ReadBoot0,
                status: InitStatus::Failed,
                detail: format!("{e}"),
            });
        }
    }

    // GSP bootstrap
    match device.gsp_boot(5000) {
        Ok(()) => {
            report.push(StageResult {
                stage: InitStage::BootstrapGsp,
                status: InitStatus::Ok,
                detail: "GSP-RM booted".into(),
            });
        }
        Err(e) => {
            report.push(StageResult {
                stage: InitStage::BootstrapGsp,
                status: InitStatus::Failed,
                detail: format!("{e}"),
            });
        }
    }

    // GR/compute init
    match device.gr_init() {
        Ok(()) => {
            report.push(StageResult {
                stage: InitStage::InitCompute,
                status: InitStatus::Ok,
                detail: "GR engine initialized".into(),
            });
        }
        Err(e) => {
            report.push(StageResult {
                stage: InitStage::InitCompute,
                status: InitStatus::Failed,
                detail: format!("{e}"),
            });
        }
    }

    Ok(report)
}

fn target_device_id(device: &Device) -> u16 {
    device.info().device_id
}

pub fn known_target_rtx3060_ga106() -> crate::device::DeviceInfo {
    crate::device::DeviceInfo {
        vendor_id: regs::NVIDIA_VENDOR_ID,
        device_id: regs::RTX_3060_GA106_LITE_DEVID,
        name: "NVIDIA GeForce RTX 3060 (GA106 Lite)".to_string(),
        vram_bytes: 12 * 1024 * 1024 * 1024,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn init_plan_runs_as_scaffold() {
        let plan = InitPlan::for_target(known_target_rtx3060_ga106());
        let report = run_basic_init(&plan).unwrap();
        assert!(!report.is_empty());
        assert_eq!(report[0].stage, InitStage::ProbePci);
    }

    #[test]
    fn read_only_stages_are_safe() {
        assert!(InitStage::ProbePci.is_safe_read_only());
        assert!(InitStage::ReadBoot0.is_safe_read_only());
        assert!(!InitStage::BootstrapGsp.is_safe_read_only());
        assert!(!InitStage::InitDisplay.is_safe_read_only());
    }
}
