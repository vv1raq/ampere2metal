use crate::error::{Result, Rtx30Error};

/// Minimal compute kernel interface (Level A scaffold).
///
/// This is a CPU-simulated stand-in for a future GPU compute kernel.
/// The signature is intentionally simple: kernel reads/writes bound buffers.
pub type KernelFn = fn(&mut KernelContext) -> Result<()>;

/// Shader metadata describing a compiled kernel.
#[derive(Debug, Clone)]
pub struct ShaderMetadata {
    pub name: String,
    /// Target architecture (e.g. "sm86" for GA106).
    pub arch: String,
    /// Entry point name.
    pub entry_point: String,
    /// Number of registers used per thread.
    pub registers_per_thread: u32,
    /// Shared memory required per block (bytes).
    pub shared_memory_bytes: u32,
    /// Binding descriptors (buffer/sampler/texture slots).
    pub bindings: Vec<Binding>,
}

/// A resource binding in a pipeline.
#[derive(Debug, Clone)]
pub struct Binding {
    /// Slot index (0-based).
    pub slot: u32,
    /// Buffer index bound to this slot.
    pub buffer_index: u32,
    /// Offset within the buffer (bytes).
    pub offset: u64,
    /// Size of the binding (bytes).
    pub size: u64,
}

/// A compute pipeline with associated shader metadata and bindings.
#[derive(Debug)]
pub struct ComputePipeline {
    name: String,
    kernel: Option<KernelFn>,
    metadata: ShaderMetadata,
    bindings: Vec<Binding>,
    /// Compiled GA106 shader binary for GPU execution.
    #[cfg(feature = "accel")]
    ga106_binary: Option<crate::shader::ga106_isa::Ga106ShaderBinary>,
}

impl ComputePipeline {
    /// Create a simulator pipeline (CPU-executed kernel).
    pub fn new_simulator(name: impl Into<String>, kernel: KernelFn) -> Self {
        let name = name.into();
        Self {
            name: name.clone(),
            kernel: Some(kernel),
            metadata: ShaderMetadata {
                name,
                arch: "simulator".into(),
                entry_point: "main".into(),
                registers_per_thread: 0,
                shared_memory_bytes: 0,
                bindings: Vec::new(),
            },
            bindings: Vec::new(),
            #[cfg(feature = "accel")]
            ga106_binary: None,
        }
    }

    /// Create a driver-backed pipeline (shader compiled for GPU).
    pub fn new_driver(name: String, _fence_id: u64) -> Self {
        Self {
            name,
            kernel: None,
            metadata: ShaderMetadata {
                name: String::new(),
                arch: "sm86".into(),
                entry_point: "main".into(),
                registers_per_thread: 0,
                shared_memory_bytes: 0,
                bindings: Vec::new(),
            },
            bindings: Vec::new(),
            #[cfg(feature = "accel")]
            ga106_binary: None,
        }
    }

    /// Set the GA106 shader binary for this pipeline.
    #[cfg(feature = "accel")]
    pub fn set_shader_binary(&mut self, binary: crate::shader::ga106_isa::Ga106ShaderBinary) {
        self.ga106_binary = Some(binary.clone());
        self.metadata.arch = "sm86".into();
        self.metadata.registers_per_thread = binary.config.regs_per_thread;
        self.metadata.shared_memory_bytes = binary.config.shared_mem_bytes;
        self.metadata.entry_point = binary.config.entry.clone();
    }

    /// Compile MSL source to GA106 ISA and set as this pipeline's shader.
    #[cfg(feature = "accel")]
    pub fn compile_msl_to_ga106(&mut self, msl_source: &str) -> Result<()> {
        let binary = crate::shader::compile_msl_to_ga106(msl_source, "compute", Some(&self.metadata.entry_point))
            .map_err(|e| Rtx30Error::ShaderError(Box::leak(e.into_boxed_str())))?;
        self.set_shader_binary(binary);
        Ok(())
    }

    /// Compile MSL/LLVM IR/AIR source to GA106 ISA (auto-detect format).
    #[cfg(feature = "accel")]
    pub fn compile_auto_to_ga106(&mut self, source: &str) -> Result<()> {
        let binary = crate::shader::compile_auto_to_ga106(source, "compute", Some(&self.metadata.entry_point))
            .map_err(|e| Rtx30Error::ShaderError(Box::leak(e.into_boxed_str())))?;
        self.set_shader_binary(binary);
        Ok(())
    }

    /// Compile MSL source to GA106 ISA from a file.
    #[cfg(feature = "accel")]
    pub fn compile_msl_file_to_ga106(&mut self, path: &std::path::Path) -> Result<()> {
        let source = std::fs::read_to_string(path)
            .map_err(|_| Rtx30Error::ShaderError("Failed to read MSL file"))?;
        self.compile_msl_to_ga106(&source)
    }

    pub fn name(&self) -> &str {
        &self.name
    }

    pub fn kernel(&self) -> Option<KernelFn> {
        self.kernel
    }

    pub fn metadata(&self) -> &ShaderMetadata {
        &self.metadata
    }

    pub fn bindings(&self) -> &[Binding] {
        &self.bindings
    }

    /// Bind a buffer to a slot in this pipeline.
    pub fn bind_buffer(&mut self, slot: u32, buffer_index: u32, offset: u64, size: u64) {
        if let Some(binding) = self.bindings.iter_mut().find(|b| b.slot == slot) {
            binding.buffer_index = buffer_index;
            binding.offset = offset;
            binding.size = size;
        } else {
            self.bindings.push(Binding {
                slot,
                buffer_index,
                offset,
                size,
            });
        }
        self.metadata.bindings = self.bindings.clone();
    }

    /// Bind resources for GPU execution (driver backend).
    /// This sets up the parameter buffer with buffer GPU VAs.
    pub fn bind_resources(&mut self, _buffer_gpu_vas: &[u64]) -> Result<()> {
        Ok(())
    }

    /// Get the compiled shader code as u32 words for pushbuffer upload.
    #[cfg(feature = "accel")]
    pub fn shader_code(&self) -> Option<&[u32]> {
        self.ga106_binary.as_ref().map(|b| b.code.as_slice())
    }

    /// Get the shader configuration for QMD.
    #[cfg(feature = "accel")]
    pub fn shader_config(&self) -> u32 {
        self.ga106_binary
            .as_ref()
            .map(|b| b.config.regs_per_thread)
            .unwrap_or(0)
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