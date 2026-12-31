//! RTX30MetalExperiment runtime (Rust).
//!
//! Base runtime crate: types, register allowlist, staged initialization,
//! and a Level A simulator backend (compute API shape).
//!
//! On macOS, the `MacOsDriver` backend talks to the RTX30MetalDriver
//! IOUserClient for real GPU access (requires write-enabled boot-arg for
//! writes, command submission, GSP bootstrap, etc.).
//!
//! With the `accel` feature, the crate provides an MSL/AIR -> SPIR-V
//! compiler and a Metal-to-NVIDIA bridge (via AIR -> SPIR-V -> NAK/ISA).

pub mod buffer;
pub mod command;
pub mod device;
pub mod error;
pub mod init;
pub mod macos;
pub mod mmio;
pub mod pipeline;
pub mod regs;
#[cfg(feature = "accel")]
pub mod shader;

pub use buffer::Buffer;
pub use command::{CommandBuffer, CommandQueue};
pub use device::{enumerate_devices, open_device, BackendKind, Device, DeviceInfo};
pub use error::{Fence, Result, Rtx30Error};
pub use init::{run_basic_init, run_init_on_device, InitPlan, InitStage, InitStatus};
pub use pipeline::{Binding, ComputePipeline, KernelContext, ShaderMetadata};

/// Backward-compatible alias.
pub type Rtx30Status = Rtx30Error;

#[cfg(test)]
mod tests {
    use super::*;
    use crate::init::known_target_rtx3060_ga106;

    #[test]
    fn status_display() {
        assert_eq!(Rtx30Status::NotImplemented.to_string(), "NOT_IMPLEMENTED");
    }

    #[test]
    fn init_plan_runs_as_scaffold() {
        let plan = InitPlan::for_target(known_target_rtx3060_ga106());
        let report = run_basic_init(&plan).unwrap();
        assert!(!report.is_empty());
        assert_eq!(report[0].stage, InitStage::ProbePci);
    }

    #[test]
    fn allowlist_blocks_unknown_register() {
        use crate::mmio::{Mmio, StubMmio};
        let mmio = StubMmio;
        let err = mmio.read_allowlisted(0xDEAD_BEEF).unwrap_err();
        assert_eq!(err, Rtx30Error::RegisterNotAllowed);
    }

    #[test]
    fn level_a_simulated_compute_vector_add() {
        let dev = Device::new_simulator(known_target_rtx3060_ga106());
        let mut a = dev.create_buffer(16).unwrap();
        let mut b = dev.create_buffer(16).unwrap();
        let c = dev.create_buffer(16).unwrap();

        for i in 0..4u32 {
            a.write(i as usize * 4, &i.to_le_bytes()).unwrap();
            b.write(i as usize * 4, &(i * 10).to_le_bytes()).unwrap();
        }

        let pipeline = dev
            .create_compute_pipeline("vector_add", vector_add_kernel)
            .unwrap();
        let queue = dev.create_command_queue().unwrap();
        let mut cb = queue.create_command_buffer().unwrap();
        cb.dispatch_1d(&pipeline, vec![0, 1, 2], 4).unwrap();

        let mut buffers = vec![a, b, c];
        queue.submit_and_wait(&mut cb, &mut buffers).unwrap();

        for i in 0..4u32 {
            let got = u32::from_le_bytes(
                buffers[2].read(i as usize * 4, 4).unwrap().try_into().unwrap(),
            );
            assert_eq!(got, i + i * 10);
        }
    }

    #[test]
    fn fence_creation_and_wait() {
        let dev = Device::new_simulator(known_target_rtx3060_ga106());
        let queue = dev.create_command_queue().unwrap();
        let fence = queue.create_fence().unwrap();
        assert!(!fence.signaled);
        queue.wait_fence(&fence, 1000).unwrap();
    }

    #[test]
    fn buffer_gpu_visible_size() {
        let dev = Device::new_simulator(known_target_rtx3060_ga106());
        let buf = dev.create_buffer(256).unwrap();
        assert_eq!(buf.size(), 256);
    }

    #[test]
    fn pipeline_bindings() {
        let mut pipeline =
            ComputePipeline::new_simulator("test", |_ctx| Ok(()));
        pipeline.bind_buffer(0, 1, 0, 1024);
        assert_eq!(pipeline.bindings().len(), 1);
        assert_eq!(pipeline.bindings()[0].slot, 0);
        assert_eq!(pipeline.bindings()[0].buffer_index, 1);
    }

    fn vector_add_kernel(ctx: &mut KernelContext) -> Result<()> {
        let i = ctx.global_id as usize;
        let a = {
            let b = ctx.buffer(0)?;
            let start = i * 4;
            u32::from_le_bytes(b[start..start + 4].try_into().unwrap())
        };
        let b = {
            let b = ctx.buffer(1)?;
            let start = i * 4;
            u32::from_le_bytes(b[start..start + 4].try_into().unwrap())
        };
        let out = a + b;
        let dst = ctx.buffer_mut(2)?;
        let start = i * 4;
        dst[start..start + 4].copy_from_slice(&out.to_le_bytes());
        Ok(())
    }
}
