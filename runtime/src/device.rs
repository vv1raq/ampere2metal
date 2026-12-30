use crate::buffer::Buffer;
use crate::command::CommandQueue;
use crate::error::{Result, Rtx30Error};
use crate::mmio::Mmio;
use crate::pipeline::ComputePipeline;
use crate::regs::{self, Boot0, RegRead};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DeviceInfo {
    pub vendor_id: u16,
    pub device_id: u16,
    pub name: String,
    pub vram_bytes: u64,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum BackendKind {
    /// No real hardware backend. Used for API shape validation.
    Simulator,
    /// Future macOS kernel driver / IOUserClient backend.
    MacOsDriver,
}

#[derive(Debug)]
pub struct Device {
    info: DeviceInfo,
    backend: BackendKind,
}

impl Device {
    pub fn new(info: DeviceInfo, backend: BackendKind) -> Self {
        Self { info, backend }
    }

    /// Simulator device for Level A API development.
    pub fn new_simulator(info: DeviceInfo) -> Self {
        Self::new(info, BackendKind::Simulator)
    }

    pub fn info(&self) -> &DeviceInfo {
        &self.info
    }

    pub fn backend(&self) -> BackendKind {
        self.backend
    }

    /// Read a small, allowlisted set of early-boot registers.
    pub fn read_early_registers<M: Mmio>(&self, mmio: &M) -> Result<Vec<RegRead>> {
        let mut out = Vec::new();
        for &offset in regs::EARLY_READ_ALLOWLIST {
            let value = mmio.read_allowlisted(offset)?;
            out.push(RegRead { offset, value });
        }
        Ok(out)
    }

    pub fn read_boot0<M: Mmio>(&self, mmio: &M) -> Result<Boot0> {
        let raw = mmio.read_allowlisted(regs::NV_PMC_BOOT_0)?;
        Ok(Boot0::new(raw))
    }

    pub fn create_buffer(&self, size: usize) -> Result<Buffer> {
        match self.backend {
            BackendKind::Simulator => Buffer::new(size),
            BackendKind::MacOsDriver => Err(Rtx30Error::NotImplemented),
        }
    }

    pub fn create_command_queue(&self) -> Result<CommandQueue> {
        match self.backend {
            BackendKind::Simulator => Ok(CommandQueue::new()),
            BackendKind::MacOsDriver => Err(Rtx30Error::NotImplemented),
        }
    }

    pub fn create_compute_pipeline(
        &self,
        name: impl Into<String>,
        kernel: crate::pipeline::KernelFn,
    ) -> Result<ComputePipeline> {
        match self.backend {
            BackendKind::Simulator => Ok(ComputePipeline::new(name, kernel)),
            BackendKind::MacOsDriver => Err(Rtx30Error::NotImplemented),
        }
    }
}

/// Enumerate supported RTX 30xx devices.
///
/// On macOS this uses read-only system_profiler inventory.
pub fn enumerate_devices() -> Result<Vec<DeviceInfo>> {
    #[cfg(target_os = "macos")]
    {
        return crate::macos::enumerate_nvidia_displays();
    }
    #[cfg(not(target_os = "macos"))]
    {
        Err(Rtx30Error::NotImplemented)
    }
}

/// Open a device by PCI device ID.
///
/// Stub: no hardware access.
pub fn open_device(_device_id: u16) -> Result<Device> {
    Err(Rtx30Error::NotImplemented)
}
