use crate::error::{Result, Rtx30Error};
use crate::regs;

/// Read-only MMIO access abstraction.
///
/// Real implementations must enforce:
/// - BAR0 mapping is read-only
/// - only allowlisted offsets can be read
/// - no writes in early bring-up
pub trait Mmio {
    fn read32(&self, offset: u32) -> Result<u32>;

    fn read_allowlisted(&self, offset: u32) -> Result<u32> {
        if !regs::is_allowlisted_read(offset) {
            return Err(Rtx30Error::RegisterNotAllowed);
        }
        self.read32(offset)
    }
}

/// Stub MMIO used for development/testing without hardware access.
#[derive(Debug, Default)]
pub struct StubMmio;

impl Mmio for StubMmio {
    fn read32(&self, _offset: u32) -> Result<u32> {
        Err(Rtx30Error::MmioNotMapped)
    }
}
