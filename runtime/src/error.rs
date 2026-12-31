use std::fmt;

/// Errors returned by the RTX30 runtime.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Rtx30Error {
    NotImplemented,
    NoDevice,
    InvalidArgument,
    MmioNotMapped,
    RegisterNotAllowed,
    InitFailed(&'static str),
    Internal,
    IoKit(String),
    DeviceBusy,
    Timeout,
    MemoryError,
    ShaderError(&'static str),
}

impl fmt::Display for Rtx30Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        let s = match self {
            Rtx30Error::NotImplemented => "NOT_IMPLEMENTED",
            Rtx30Error::NoDevice => "NO_DEVICE",
            Rtx30Error::InvalidArgument => "INVALID_ARGUMENT",
            Rtx30Error::MmioNotMapped => "MMIO_NOT_MAPPED",
            Rtx30Error::RegisterNotAllowed => "REGISTER_NOT_ALLOWED",
            Rtx30Error::InitFailed(step) => return write!(f, "INIT_FAILED({step})"),
            Rtx30Error::Internal => "INTERNAL",
            Rtx30Error::IoKit(msg) => return write!(f, "IOKIT({msg})"),
            Rtx30Error::DeviceBusy => "DEVICE_BUSY",
            Rtx30Error::Timeout => "TIMEOUT",
            Rtx30Error::MemoryError => "MEMORY_ERROR",
            Rtx30Error::ShaderError(msg) => return write!(f, "SHADER_ERROR({msg})"),
        };
        write!(f, "{s}")
    }
}

impl std::error::Error for Rtx30Error {}

pub type Result<T> = std::result::Result<T, Rtx30Error>;

/// A GPU-side fence that can be waited on.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Fence {
    pub id: u64,
    pub signaled: bool,
}

impl Fence {
    pub fn new(id: u64) -> Self {
        Self { id, signaled: false }
    }
}
