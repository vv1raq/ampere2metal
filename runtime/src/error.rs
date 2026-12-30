use std::fmt;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Rtx30Error {
    NotImplemented,
    NoDevice,
    InvalidArgument,
    MmioNotMapped,
    RegisterNotAllowed,
    InitFailed(&'static str),
    Internal,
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
        };
        write!(f, "{s}")
    }
}

impl std::error::Error for Rtx30Error {}

pub type Result<T> = std::result::Result<T, Rtx30Error>;
