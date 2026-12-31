use crate::buffer::Buffer;
use crate::device::{Channel, PageTable};
use crate::error::{Fence, Result, Rtx30Error};
use crate::macos::{channel_submit, channel_wait_idle, dma_alloc, dma_free, dma_map, dma_unmap, RTX30ChannelSubmit};
use crate::macos::io_connect_t;
use crate::pipeline::{ComputePipeline, KernelContext};
#[cfg(feature = "accel")]
use crate::shader::ga106_isa::Ga106ShaderBinary;

/// A dummy shader binary for when accel feature is not enabled.
#[cfg(not(feature = "accel"))]
#[derive(Debug, Clone, Default)]
pub struct Ga106ShaderBinary {
    pub code: Vec<u32>,
    pub config: Ga106ShaderConfig,
    pub disasm: String,
}

#[cfg(not(feature = "accel"))]
#[derive(Debug, Clone, Default)]
pub struct Ga106ShaderConfig {
    pub stage: String,
    pub regs_per_thread: u32,
    pub max_threads_per_block: u32,
    pub shared_mem_bytes: u32,
    pub entry: String,
}

/// A pushbuffer allocated for command submission.
#[derive(Debug)]
pub struct PushBuffer {
    conn: io_connect_t,
    handle: u64,
    bus_address: u64,
    size: usize,
    mapped_ptr: Option<(*mut u8, usize)>,
    /// Current write offset in dwords.
    write_offset: usize,
}

impl PushBuffer {
    /// Create a new pushbuffer of the given size (in bytes).
    pub fn new(conn: io_connect_t, size: usize) -> Result<Self> {
        let page_size = 4096usize;
        let alloc_size = (size + page_size - 1) & !(page_size - 1);
        let (handle, bus_address) = dma_alloc(conn, alloc_size as u64)?;
        Ok(Self {
            conn,
            handle,
            bus_address,
            size: alloc_size,
            mapped_ptr: None,
            write_offset: 0,
        })
    }

    /// Get the GPU virtual address of this pushbuffer.
    pub fn gpu_va(&self) -> u64 {
        self.bus_address
    }

    /// Get the bus address (device-visible address).
    pub fn bus_address(&self) -> u64 {
        self.bus_address
    }

    /// Get the total size in bytes.
    pub fn size(&self) -> usize {
        self.size
    }

    /// Get the current write offset in dwords.
    pub fn write_offset(&self) -> usize {
        self.write_offset
    }

    /// Get the remaining space in dwords.
    pub fn remaining_dwords(&self) -> usize {
        (self.size / 4).saturating_sub(self.write_offset)
    }

    /// Get the mapped pointer and length in dwords.
    fn map_ptr(&mut self) -> Result<(*mut u32, usize)> {
        if self.mapped_ptr.is_none() {
            let (ptr, mapped_size) = dma_map(self.conn, self.handle as u32)?;
            self.mapped_ptr = Some((ptr as *mut u8, mapped_size));
        }
        let (ptr, mapped_size) = self.mapped_ptr.as_ref().unwrap();
        Ok((*ptr as *mut u32, mapped_size / 4))
    }

    /// Write a single dword to the pushbuffer.
    pub fn push_dword(&mut self, value: u32) -> Result<()> {
        let (ptr, len) = self.map_ptr()?;
        if self.write_offset >= len {
            return Err(Rtx30Error::MemoryError);
        }
        unsafe {
            *ptr.add(self.write_offset) = value;
        }
        self.write_offset += 1;
        Ok(())
    }

    /// Write multiple dwords to the pushbuffer.
    pub fn push_dwords(&mut self, values: &[u32]) -> Result<()> {
        let (ptr, len) = self.map_ptr()?;
        if self.write_offset + values.len() > len {
            return Err(Rtx30Error::MemoryError);
        }
        unsafe {
            std::ptr::copy_nonoverlapping(values.as_ptr(), ptr.add(self.write_offset), values.len());
        }
        self.write_offset += values.len();
        Ok(())
    }

    /// Write a QMD (Queue Method Descriptor) for compute dispatch.
    /// This encodes the method call for the GR engine.
    pub fn push_qmd_compute(&mut self, qmd: &ComputeQmd) -> Result<()> {
        // QMD format for Ampere (simplified):
        // DWORD 0: Method header (opcode + count)
        // DWORD 1-7: QMD data
        let method_header = 0x2000_0007; // Example: SET_QMD_COMPUTE, 7 dwords
        self.push_dword(method_header)?;
        self.push_dwords(&qmd.to_dwords())?;
        Ok(())
    }

    /// Reset the write offset to 0.
    pub fn reset(&mut self) {
        self.write_offset = 0;
    }
}

impl Drop for PushBuffer {
    fn drop(&mut self) {
        if let Some((ptr, size)) = self.mapped_ptr.take() {
            dma_unmap(self.conn, self.handle as u32, ptr as *mut _, size);
        }
        let _ = dma_free(self.conn, self.handle);
    }
}

/// Compute Queue Method Descriptor (QMD) for Ampere.
/// This is a simplified version matching the hardware format.
#[derive(Debug, Clone, Copy)]
pub struct ComputeQmd {
    /// Global work size (x, y, z).
    pub global_size: [u32; 3],
    /// Local work size (x, y, z).
    pub local_size: [u32; 3],
    /// Shader program address (GPU VA).
    pub shader_address: u64,
    /// Shader configuration (registers, shared memory, etc.).
    pub shader_config: u32,
    /// Parameter buffer address (GPU VA).
    pub param_address: u64,
    /// Parameter buffer size.
    pub param_size: u32,
    /// Flags.
    pub flags: u32,
}

impl ComputeQmd {
    pub fn new() -> Self {
        Self {
            global_size: [1, 1, 1],
            local_size: [1, 1, 1],
            shader_address: 0,
            shader_config: 0,
            param_address: 0,
            param_size: 0,
            flags: 0,
        }
    }

    pub fn with_global_size(mut self, x: u32, y: u32, z: u32) -> Self {
        self.global_size = [x, y, z];
        self
    }

    pub fn with_local_size(mut self, x: u32, y: u32, z: u32) -> Self {
        self.local_size = [x, y, z];
        self
    }

    pub fn with_shader(mut self, address: u64, config: u32) -> Self {
        self.shader_address = address;
        self.shader_config = config;
        self
    }

    pub fn with_params(mut self, address: u64, size: u32) -> Self {
        self.param_address = address;
        self.param_size = size;
        self
    }

    pub fn with_flags(mut self, flags: u32) -> Self {
        self.flags = flags;
        self
    }

    /// Convert QMD to dwords for pushbuffer.
    pub fn to_dwords(&self) -> [u32; 7] {
        [
            // DWORD 1: global_size.x | (global_size.y << 16)
            self.global_size[0] | (self.global_size[1] << 16),
            // DWORD 2: global_size.z | (local_size.x << 16)
            self.global_size[2] | (self.local_size[0] << 16),
            // DWORD 3: local_size.y | (local_size.z << 16)
            self.local_size[1] | (self.local_size[2] << 16),
            // DWORD 4: shader_address (low 32 bits)
            self.shader_address as u32,
            // DWORD 5: shader_address (high 32 bits) | (shader_config << 16)
            (self.shader_address >> 32) as u32 | (self.shader_config << 16),
            // DWORD 6: param_address (low 32 bits)
            self.param_address as u32,
            // DWORD 7: param_address (high 32 bits) | (param_size << 16) | flags
            (self.param_address >> 32) as u32 | (self.param_size << 16) | self.flags,
        ]
    }
}

impl Default for ComputeQmd {
    fn default() -> Self {
        Self::new()
    }
}

#[derive(Debug, Clone)]
pub enum Command {
    Dispatch1D {
        pipeline_name: String,
        kernel: Option<fn(&mut KernelContext) -> Result<()>>,
        buffer_indices: Vec<usize>,
        global_size: u32,
    },
    Blit {
        src_buffer_index: usize,
        dst_buffer_index: usize,
        offset: u64,
        size: u64,
    },
    SignalFence {
        fence_id: u64,
    },
    WaitFence {
        fence_id: u64,
    },
}

#[derive(Debug, Default)]
pub struct CommandBuffer {
    commands: Vec<Command>,
    /// Associated pushbuffer for driver backend.
    pushbuffer: Option<PushBuffer>,
    /// Shader binary for the pipeline being dispatched.
    shader_binary: Option<Ga106ShaderBinary>,
}

impl CommandBuffer {
    pub fn new() -> Self {
        Self { commands: Vec::new(), pushbuffer: None, shader_binary: None }
    }

    /// Set the pushbuffer for driver submission.
    pub fn set_pushbuffer(&mut self, pushbuffer: PushBuffer) {
        self.pushbuffer = Some(pushbuffer);
    }

    /// Set the shader binary for this command buffer.
    pub fn set_shader_binary(&mut self, binary: Ga106ShaderBinary) {
        self.shader_binary = Some(binary);
    }

    pub fn dispatch_1d(
        &mut self,
        pipeline: &ComputePipeline,
        buffer_indices: Vec<usize>,
        global_size: u32,
    ) -> Result<()> {
        if global_size == 0 {
            return Err(Rtx30Error::InvalidArgument);
        }
        self.commands.push(Command::Dispatch1D {
            pipeline_name: pipeline.name().to_string(),
            kernel: pipeline.kernel(),
            buffer_indices,
            global_size,
        });
        Ok(())
    }

    /// Record a blit (copy) between two buffers.
    pub fn blit(
        &mut self,
        src_buffer_index: usize,
        dst_buffer_index: usize,
        offset: u64,
        size: u64,
    ) -> Result<()> {
        self.commands.push(Command::Blit {
            src_buffer_index,
            dst_buffer_index,
            offset,
            size,
        });
        Ok(())
    }

    /// Record a signal on a fence.
    pub fn signal_fence(&mut self, fence_id: u64) -> Result<()> {
        self.commands.push(Command::SignalFence { fence_id });
        Ok(())
    }

    /// Record a wait on a fence.
    pub fn wait_fence(&mut self, fence_id: u64) -> Result<()> {
        self.commands.push(Command::WaitFence { fence_id });
        Ok(())
    }

    pub fn commands(&self) -> &[Command] {
        &self.commands
    }

    pub fn is_empty(&self) -> bool {
        self.commands.is_empty()
    }

    pub fn len(&self) -> usize {
        self.commands.len()
    }

    /// Get the pushbuffer if available.
    pub fn pushbuffer(&self) -> Option<&PushBuffer> {
        self.pushbuffer.as_ref()
    }

    /// Get the pushbuffer mutably if available.
    pub fn pushbuffer_mut(&mut self) -> Option<&mut PushBuffer> {
        self.pushbuffer.as_mut()
    }
}

/// A command queue that submits work to the GPU.
#[derive(Debug)]
pub enum CommandQueueKind {
    Simulator,
    Driver {
        conn: io_connect_t,
        channel: Channel,
        page_table: PageTable,
        next_fence_id: std::sync::atomic::AtomicU64,
    },
}

#[derive(Debug)]
pub struct CommandQueue {
    kind: CommandQueueKind,
}

impl CommandQueue {
    pub fn new_simulator() -> Self {
        Self {
            kind: CommandQueueKind::Simulator,
        }
    }

    pub fn new_driver(
        conn: io_connect_t,
        channel: Channel,
        page_table: PageTable,
    ) -> Self {
        Self {
            kind: CommandQueueKind::Driver {
                conn,
                channel,
                page_table,
                next_fence_id: std::sync::atomic::AtomicU64::new(1),
            },
        }
    }

    /// Create a new command buffer.
    pub fn create_command_buffer(&self) -> Result<CommandBuffer> {
        Ok(CommandBuffer::new())
    }

    /// Create a pushbuffer for command submission.
    pub fn create_pushbuffer(&self, size: usize) -> Result<PushBuffer> {
        match &self.kind {
            CommandQueueKind::Simulator => Err(Rtx30Error::NotImplemented),
            CommandQueueKind::Driver { conn, .. } => PushBuffer::new(*conn, size),
        }
    }

    /// Allocate a new fence ID.
    pub fn create_fence(&self) -> Result<Fence> {
        match &self.kind {
            CommandQueueKind::Simulator => Ok(Fence::new(0)),
            CommandQueueKind::Driver { next_fence_id, .. } => {
                let id = next_fence_id.fetch_add(1, std::sync::atomic::Ordering::Relaxed);
                Ok(Fence::new(id))
            }
        }
    }

    /// Submit and execute immediately (simulator backend).
    pub fn submit_and_wait(&self, cb: &mut CommandBuffer, buffers: &mut [Buffer]) -> Result<()> {
        match &self.kind {
            CommandQueueKind::Simulator => {
                for cmd in cb.commands() {
                    match cmd {
                        Command::Dispatch1D {
                            kernel,
                            buffer_indices,
                            global_size,
                            ..
                        } => {
                            if let Some(kernel) = kernel {
                                execute_dispatch_1d(*kernel, buffer_indices, *global_size, buffers)?;
                            }
                        }
                        Command::Blit {
                            src_buffer_index,
                            dst_buffer_index,
                            offset,
                            size,
                        } => {
                            execute_blit(*src_buffer_index, *dst_buffer_index, *offset, *size, buffers)?;
                        }
                        Command::SignalFence { fence_id } => {
                            let _ = fence_id;
                        }
                        Command::WaitFence { fence_id } => {
                            let _ = fence_id;
                        }
                    }
                }
                Ok(())
            }
            CommandQueueKind::Driver { conn, channel, page_table, .. } => {
                submit_command_buffer_driver(*conn, *channel, *page_table, cb, buffers)
            }
        }
    }

    /// Submit a command buffer asynchronously (driver backend).
    pub fn submit(&self, cb: &mut CommandBuffer, buffers: &mut [Buffer]) -> Result<()> {
        match &self.kind {
            CommandQueueKind::Simulator => {
                // For simulator, submit_and_wait is the same.
                self.submit_and_wait(cb, buffers)
            }
            CommandQueueKind::Driver { conn, channel, page_table, .. } => {
                submit_command_buffer_driver(*conn, *channel, *page_table, cb, buffers)
            }
        }
    }

    /// Wait for a fence to be signaled.
    pub fn wait_fence(&self, _fence: &Fence, timeout_ms: u32) -> Result<()> {
        match &self.kind {
            CommandQueueKind::Simulator => Ok(()),
            CommandQueueKind::Driver { conn, channel, .. } => {
                channel_wait_idle(*conn, channel.id as u32, timeout_ms)?;
                Ok(())
            }
        }
    }
}

fn execute_dispatch_1d(
    kernel: fn(&mut KernelContext) -> Result<()>,
    buffer_indices: &[usize],
    global_size: u32,
    buffers: &mut [Buffer],
) -> Result<()> {
    // Validate indices up front.
    for &idx in buffer_indices {
        if idx >= buffers.len() {
            return Err(Rtx30Error::InvalidArgument);
        }
    }

    for global_id in 0..global_size {
        let mut seen = std::collections::BTreeSet::new();
        for &idx in buffer_indices {
            if !seen.insert(idx) {
                return Err(Rtx30Error::InvalidArgument);
            }
        }

        let mut views: Vec<&mut [u8]> = Vec::with_capacity(buffer_indices.len());
        unsafe {
            let base = buffers.as_mut_ptr();
            for &idx in buffer_indices {
                let buf = &mut *base.add(idx);
                views.push(buf.as_mut_slice());
            }
        }

        let mut ctx = KernelContext {
            buffers: &mut views,
            global_id,
            global_size,
        };
        kernel(&mut ctx)?;
    }

    Ok(())
}

fn execute_blit(
    src_index: usize,
    dst_index: usize,
    offset: u64,
    size: u64,
    buffers: &mut [Buffer],
) -> Result<()> {
    if src_index >= buffers.len() || dst_index >= buffers.len() {
        return Err(Rtx30Error::InvalidArgument);
    }

    let src_size = buffers[src_index].size();
    let dst_size = buffers[dst_index].size();

    let end = offset.checked_add(size).ok_or(Rtx30Error::InvalidArgument)?;
    if end > src_size as u64 || end > dst_size as u64 {
        return Err(Rtx30Error::InvalidArgument);
    }

    if src_index == dst_index {
        return Ok(());
    }

    // Split borrows so we can read from src and write to dst simultaneously.
    let (src_buf, dst_buf) = if src_index < dst_index {
        let (left, right) = buffers.split_at_mut(dst_index);
        (&mut left[src_index], &mut right[0])
    } else {
        let (left, right) = buffers.split_at_mut(src_index);
        (&mut right[0], &mut left[dst_index])
    };

    let src_data = src_buf.read(offset as usize, size as usize)?;
    let dst = dst_buf.as_mut_slice();
    dst[offset as usize..end as usize].copy_from_slice(src_data);

    Ok(())
}

fn submit_command_buffer_driver(
    conn: io_connect_t,
    channel: Channel,
    _page_table: PageTable,
    cb: &mut CommandBuffer,
    buffers: &mut [Buffer],
) -> Result<()> {
    // If there's no pushbuffer, allocate one.
    if cb.pushbuffer.is_none() {
        let pb = PushBuffer::new(conn, 64 * 1024)?; // 64KB default
        cb.set_pushbuffer(pb);
    }

    // Get the shader binary first (before mutable borrow of pushbuffer).
    let shader_binary = cb.shader_binary.clone()
        .ok_or(Rtx30Error::ShaderError("No shader binary for pipeline"))?;

    // Collect commands to avoid borrow conflicts.
    let commands: Vec<Command> = cb.commands().to_vec();

    // Map all buffers referenced by commands and record their GPU VAs.
    for cmd in &commands {
        match cmd {
            Command::Dispatch1D { buffer_indices, .. } => {
                for &idx in buffer_indices {
                    if idx >= buffers.len() {
                        return Err(Rtx30Error::InvalidArgument);
                    }
                    buffers[idx].map_mut()?;
                }
            }
            Command::Blit { src_buffer_index, dst_buffer_index, .. } => {
                if *src_buffer_index >= buffers.len() || *dst_buffer_index >= buffers.len() {
                    return Err(Rtx30Error::InvalidArgument);
                }
                buffers[*src_buffer_index].map_mut()?;
                buffers[*dst_buffer_index].map_mut()?;
            }
            _ => {}
        }
    }

    // Now get mutable access to pushbuffer.
    let pushbuffer = cb.pushbuffer_mut().unwrap();

    // Encode commands into the pushbuffer.
    for cmd in &commands {
        match cmd {
            Command::Dispatch1D {
                pipeline_name: _,
                buffer_indices,
                global_size,
                ..
            } => {
                // Build QMD for compute dispatch.
                let mut qmd = ComputeQmd::new()
                    .with_global_size(*global_size, 1, 1)
                    .with_local_size(256, 1, 1)
                    .with_shader(shader_binary.config.regs_per_thread as u64, shader_binary.config.regs_per_thread)
                    .with_flags(0x1); // Valid flag

                // Set parameter buffer (first bound buffer's GPU VA)
                if let Some(&first_idx) = buffer_indices.first() {
                    if let Some(gpu_va) = buffers[first_idx].gpu_va() {
                        qmd = qmd.with_params(gpu_va, buffers[first_idx].size() as u32);
                    }
                }

                pushbuffer.push_qmd_compute(&qmd)?;
            }
            Command::Blit { .. } => {
                // Blit would be encoded as a separate method call
                // For now, skip in driver path
            }
            Command::SignalFence { fence_id } => {
                // Encode semaphore signal
                let method_header = 0x3000_0001; // SIGNAL_SEMAPHORE
                pushbuffer.push_dword(method_header)?;
                pushbuffer.push_dword(*fence_id as u32)?;
                pushbuffer.push_dword((*fence_id >> 32) as u32)?;
            }
            Command::WaitFence { fence_id } => {
                // Encode semaphore wait
                let method_header = 0x3000_0002; // WAIT_SEMAPHORE
                pushbuffer.push_dword(method_header)?;
                pushbuffer.push_dword(*fence_id as u32)?;
                pushbuffer.push_dword((*fence_id >> 32) as u32)?;
            }
        }
    }

    // Submit the pushbuffer via channel_submit.
    let dwords = pushbuffer.write_offset();
    let submit = RTX30ChannelSubmit {
        channel_id: channel.id as u32,
        gp_get: 0,
        pushbuf_va: pushbuffer.gpu_va(),
        dwords: dwords as u32,
    };

    let _result = channel_submit(conn, &submit)?;
    Ok(())
}