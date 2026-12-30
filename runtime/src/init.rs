use crate::device::DeviceInfo;
use crate::error::{Result, Rtx30Error};
use crate::regs;

/// High-level initialization stages for a future driver/runtime stack.
///
/// This is a safe scaffold: it describes and validates the sequence, but does
/// not perform MMIO writes or firmware loads.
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
    pub target: DeviceInfo,
    pub stages: Vec<InitStage>,
}

impl InitPlan {
    pub fn for_target(target: DeviceInfo) -> Self {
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

/// Execute the base initialization plan.
///
/// Current behavior: validates the plan and performs only local checks.
/// Hardware/MMIO/GSP steps are intentionally not implemented.
pub fn run_basic_init(plan: &InitPlan) -> Result<Vec<(InitStage, &'static str)>> {
    plan.validate()?;

    let mut report = Vec::new();
    for stage in &plan.stages {
        let status = match stage {
            InitStage::ProbePci => "ok (host inventory via system tools; no MMIO)",
            InitStage::MatchDevice => "ok (static PCI ID match)",
            InitStage::MapBar0ReadOnly => "not_implemented (requires controlled driver)",
            InitStage::ReadBoot0 => "not_implemented (requires read-only BAR0 mapping)",
            InitStage::ReadPtimer => "not_implemented (requires read-only BAR0 mapping)",
            InitStage::SetupMemoryManager => "not_implemented",
            InitStage::BootstrapGsp => "not_implemented (GA10x critical path)",
            InitStage::SetupCommandSubmission => "not_implemented",
            InitStage::InitCompute => "not_implemented",
            InitStage::InitDisplay => "not_implemented",
        };
        report.push((*stage, status));
    }

    Ok(report)
}

pub fn known_target_rtx3060_ga106() -> DeviceInfo {
    DeviceInfo {
        vendor_id: regs::NVIDIA_VENDOR_ID,
        device_id: regs::RTX_3060_GA106_LITE_DEVID,
        name: "NVIDIA GeForce RTX 3060 (GA106 Lite)".to_string(),
        vram_bytes: 12 * 1024 * 1024 * 1024,
    }
}
