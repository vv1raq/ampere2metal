use crate::error::{Result, Rtx30Error};

/// Host-backed buffer used by the simulator backend.
/// In a real driver path this would be a GPU-visible allocation.
#[derive(Debug, Clone)]
pub struct Buffer {
    data: Vec<u8>,
}

impl Buffer {
    pub fn new(size: usize) -> Result<Self> {
        if size == 0 {
            return Err(Rtx30Error::InvalidArgument);
        }
        Ok(Self {
            data: vec![0u8; size],
        })
    }

    pub fn size(&self) -> usize {
        self.data.len()
    }

    pub fn as_slice(&self) -> &[u8] {
        &self.data
    }

    pub fn as_mut_slice(&mut self) -> &mut [u8] {
        &mut self.data
    }

    pub fn write(&mut self, offset: usize, bytes: &[u8]) -> Result<()> {
        let end = offset.checked_add(bytes.len()).ok_or(Rtx30Error::InvalidArgument)?;
        if end > self.data.len() {
            return Err(Rtx30Error::InvalidArgument);
        }
        self.data[offset..end].copy_from_slice(bytes);
        Ok(())
    }

    pub fn read(&self, offset: usize, len: usize) -> Result<&[u8]> {
        let end = offset.checked_add(len).ok_or(Rtx30Error::InvalidArgument)?;
        if end > self.data.len() {
            return Err(Rtx30Error::InvalidArgument);
        }
        Ok(&self.data[offset..end])
    }
}
