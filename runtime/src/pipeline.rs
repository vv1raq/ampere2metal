use crate::error::{Result, Rtx30Error};

/// Minimal compute kernel interface (Level A scaffold).
///
/// This is a CPU-simulated stand-in for a future GPU compute kernel.
/// The signature is intentionally simple: kernel reads/writes bound buffers.
pub type KernelFn = fn(&mut KernelContext) -> Result<()>;

#[derive(Debug)]
pub struct ComputePipeline {
    name: String,
    kernel: KernelFn,
}

impl ComputePipeline {
    pub fn new(name: impl Into<String>, kernel: KernelFn) -> Self {
        Self {
            name: name.into(),
            kernel,
        }
    }

    pub fn name(&self) -> &str {
        &self.name
    }

    pub fn kernel(&self) -> KernelFn {
        self.kernel
    }
}

/// Execution context passed to a simulated compute kernel.
pub struct KernelContext<'a> {
    pub buffers: &'a mut [&'a mut [u8]],
    pub global_id: u32,
    pub global_size: u32,
}

impl<'a> KernelContext<'a> {
    pub fn buffer(&self, index: usize) -> Result<&[u8]> {
        self.buffers
            .get(index)
            .map(|b| &**b as &[u8])
            .ok_or(Rtx30Error::InvalidArgument)
    }

    pub fn buffer_mut(&mut self, index: usize) -> Result<&mut [u8]> {
        self.buffers
            .get_mut(index)
            .map(|b| &mut **b as &mut [u8])
            .ok_or(Rtx30Error::InvalidArgument)
    }
}
