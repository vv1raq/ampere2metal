use crate::error::{Result, Rtx30Error};
use crate::regs;

/// Read/write MMIO access abstraction.
///
/// Real implementations must enforce:
/// - BAR0 mapping is correct (read-only or read-write depending on boot-arg)
/// - only allowlisted offsets can be accessed
/// - writes are gated behind the write-enabled boot-arg
pub trait Mmio {
    fn read32(&self, offset: u32) -> Result<u32>;
    fn write32(&self, offset: u32, value: u32) -> Result<()>;

    fn read_allowlisted(&self, offset: u32) -> Result<u32> {
        if !regs::is_allowlisted_read(offset) {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        self.read32(offset)
    }

    fn write_allowlisted(&self, offset: u32, value: u32) -> Result<()> {
        if !regs::is_allowlisted_write(offset) {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        self.write32(offset, value)
    }
}

/// Stub MMIO used for development/testing without hardware access.
#[derive(Debug, Default)]
pub struct StubMmio;

impl Mmio for StubMmio {
    fn read32(&self, _offset: u32) -> Result<u32> {
        Err(Rtx30Error::MmioNotMapped)
    }
    fn write32(&self, _offset: u32, _value: u32) -> Result<()> {
        Err(Rtx30Error::MmioNotMapped)
    }
}

/// Real macOS MMIO backend that talks to the RTX30MetalDriver IOUserClient.
/// Reads/writes go through the kernel driver's external methods.
#[cfg(target_os = "macos")]
#[derive(Debug)]
pub struct IokitMmio {
    conn: crate::macos::io_connect_t,
    write_enabled: bool,
}

#[cfg(target_os = "macos")]
impl IokitMmio {
    pub fn new(conn: crate::macos::io_connect_t, write_enabled: bool) -> Self {
        Self { conn, write_enabled }
    }
}

#[cfg(target_os = "macos")]
impl Mmio for IokitMmio {
    fn read32(&self, offset: u32) -> Result<u32> {
        use crate::RTX30RegValue;

        let mut in_val = RTX30RegValue { offset, value: 0 };
        let mut out_val = RTX30RegValue { offset, value: 0 };
        let mut out_size = std::mem::size_of::<RTX30RegValue>();

        unsafe {
            let kr = crate::macos::IOConnectCallStructMethod(
                self.conn,
                crate::macos::kRTX30UCReadReg32,
                &in_val as *const _ as *const std::ffi::c_void,
                std::mem::size_of::<RTX30RegValue>(),
                &mut out_val as *mut _ as *mut std::ffi::c_void,
                &mut out_size,
            );
            if kr != 0 {
                return Err(Rtx30Error::IoKit(format!("IOConnectCallStructMethod failed: 0x{kr:x}")));
            }
        }

        Ok(out_val.value)
    }

    fn write32(&self, offset: u32, value: u32) -> Result<()> {
        if !self.write_enabled {
            return Err(Rtx30Error::RegisterNotAllowed);
        }

        use crate::RTX30RegValue;
        let in_val = RTX30RegValue { offset, value };

        unsafe {
            let kr = crate::macos::IOConnectCallStructMethod(
                self.conn,
                crate::macos::kRTX30UCWriteReg32,
                &in_val as *const _ as *const std::ffi::c_void,
                std::mem::size_of::<RTX30RegValue>(),
                std::ptr::null_mut(),
                std::ptr::null_mut(),
            );
            if kr != 0 {
                return Err(Rtx30Error::IoKit(format!("IOConnectCallStructMethod failed: 0x{kr:x}")));
            }
        }

        Ok(())
    }
}

/// Non-macOS stub for IokitMmio (type exists but methods fail).
#[cfg(not(target_os = "macos"))]
#[derive(Debug)]
pub struct IokitMmio {
    _private: (),
}

#[cfg(not(target_os = "macos"))]
impl IokitMmio {
    pub fn new(_conn: u32, _write_enabled: bool) -> Self {
        Self { _private: () }
    }
}

#[cfg(not(target_os = "macos"))]
impl Mmio for IokitMmio {
    fn read32(&self, _offset: u32) -> Result<u32> {
        Err(Rtx30Error::NotImplemented)
    }
    fn write32(&self, _offset: u32, _value: u32) -> Result<()> {
        Err(Rtx30Error::NotImplemented)
    }
}

// UserClient method selectors (must match driver/RTX30UserClientShared.h).
#[cfg(target_os = "macos")]
pub const kRTX30UCReadReg32: u32 = 3;
#[cfg(target_os = "macos")]
pub const kRTX30UCWriteReg32: u32 = 7;
