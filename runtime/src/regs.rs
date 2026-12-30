//! Public GA106/GA10x register names and offsets (reference: Nouveau/envytools).
//!
//! Only a small read-only allowlist is intended for early bring-up.
//! Do NOT add write helpers here without a validated sequence.

/// NVIDIA PCI vendor ID.
pub const NVIDIA_VENDOR_ID: u16 = 0x10DE;
/// RTX 3060 Lite GA106 (confirmed target on this machine).
pub const RTX_3060_GA106_LITE_DEVID: u16 = 0x2504;

// BAR0 MMIO register offsets (public reference names).
pub const NV_PMC_BOOT_0: u32 = 0x0000_0000;
pub const NV_PMC_BOOT_42: u32 = 0x0000_0A00; // arch-dependent, confirm before use
pub const NV_PMC_ENABLE: u32 = 0x0000_0200;
pub const NV_PMC_DEVICE_ENABLE: u32 = 0x0000_0600;

pub const NV_PTIMER_TIME_0: u32 = 0x0000_9400;
pub const NV_PTIMER_TIME_1: u32 = 0x0000_9410;

pub const NV_PBUS_VBIOS_SCRATCH: u32 = 0x0000_1400; // scratch area base (example)

/// Registers that are considered safe to READ for early probing.
/// This list must stay small and reviewed.
pub const EARLY_READ_ALLOWLIST: &[u32] = &[
    NV_PMC_BOOT_0,
    NV_PMC_ENABLE,
    NV_PMC_DEVICE_ENABLE,
    NV_PTIMER_TIME_0,
    NV_PTIMER_TIME_1,
];

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct RegRead {
    pub offset: u32,
    pub value: u32,
}

pub fn is_allowlisted_read(offset: u32) -> bool {
    EARLY_READ_ALLOWLIST.contains(&offset)
}

pub fn reg_name(offset: u32) -> &'static str {
    match offset {
        NV_PMC_BOOT_0 => "NV_PMC_BOOT_0",
        NV_PMC_BOOT_42 => "NV_PMC_BOOT_42",
        NV_PMC_ENABLE => "NV_PMC_ENABLE",
        NV_PMC_DEVICE_ENABLE => "NV_PMC_DEVICE_ENABLE",
        NV_PTIMER_TIME_0 => "NV_PTIMER_TIME_0",
        NV_PTIMER_TIME_1 => "NV_PTIMER_TIME_1",
        _ => "UNKNOWN",
    }
}

/// Decode BOOT_0 fields (high-level; verify bit layout against envytools for GA10x).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Boot0 {
    pub raw: u32,
}

impl Boot0 {
    pub fn new(raw: u32) -> Self {
        Self { raw }
    }

    /// Raw value; detailed field decode should be validated against GA10x rnndb.
    pub fn raw(self) -> u32 {
        self.raw
    }
}
