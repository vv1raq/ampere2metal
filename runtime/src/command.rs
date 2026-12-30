use crate::buffer::Buffer;
use crate::error::{Result, Rtx30Error};
use crate::pipeline::{ComputePipeline, KernelContext};

#[derive(Debug)]
pub enum Command {
    Dispatch1D {
        pipeline_name: String,
        kernel: fn(&mut KernelContext) -> Result<()>,
        buffer_indices: Vec<usize>,
        global_size: u32,
    },
}

#[derive(Debug, Default)]
pub struct CommandBuffer {
    commands: Vec<Command>,
}

impl CommandBuffer {
    pub fn new() -> Self {
        Self { commands: Vec::new() }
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

    pub fn commands(&self) -> &[Command] {
        &self.commands
    }

    pub fn is_empty(&self) -> bool {
        self.commands.is_empty()
    }
}

#[derive(Debug, Default)]
pub struct CommandQueue;

impl CommandQueue {
    pub fn new() -> Self {
        Self
    }

    pub fn create_command_buffer(&self) -> Result<CommandBuffer> {
        Ok(CommandBuffer::new())
    }

    /// Submit and execute immediately (simulator backend).
    ///
    /// Real backend will submit to GPU and return a fence/event.
    pub fn submit_and_wait(&self, cb: &CommandBuffer, buffers: &mut [Buffer]) -> Result<()> {
        for cmd in cb.commands() {
            match cmd {
                Command::Dispatch1D {
                    kernel,
                    buffer_indices,
                    global_size,
                    ..
                } => {
                    execute_dispatch_1d(*kernel, buffer_indices, *global_size, buffers)?;
                }
            }
        }
        Ok(())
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
        // Build per-dispatch mutable views. For the simulator we split borrows
        // by creating raw pointers; indices must be unique for mutable aliasing safety.
        let mut seen = std::collections::BTreeSet::new();
        for &idx in buffer_indices {
            if !seen.insert(idx) {
                return Err(Rtx30Error::InvalidArgument);
            }
        }

        let mut views: Vec<&mut [u8]> = Vec::with_capacity(buffer_indices.len());
        // SAFETY: indices are validated unique and in-bounds. We only create one mutable
        // reference per selected buffer for this dispatch iteration.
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
