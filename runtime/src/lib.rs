//! RTX30MetalExperiment runtime (Rust).
//!
//! Base runtime crate: types, register allowlist, staged initialization,
//! and a Level A simulator backend (compute API shape).

pub mod buffer;
pub mod command;
pub mod device;
pub mod error;
pub mod init;
#[cfg(target_os = "macos")]
pub mod macos;
pub mod mmio;
pub mod pipeline;
pub mod regs;

pub use buffer::Buffer;
pub use command::{CommandBuffer, CommandQueue};
pub use device::{enumerate_devices, open_device, BackendKind, Device, DeviceInfo};
pub use error::{Result, Rtx30Error};
pub use init::{run_basic_init, InitPlan, InitStage};
pub use pipeline::{ComputePipeline, KernelContext};

/// Backward-compatible alias.
pub type Rtx30Status = Rtx30Error;

#[cfg(test)]
mod tests {
    use super::*;
    use crate::init::known_target_rtx3060_ga106;

    #[test]
    fn enumerate_devices_macos() {
        let res = enumerate_devices();
        #[cfg(target_os = "macos")]
        {
            // On this target machine we expect at least one NVIDIA GPU.
            // If running elsewhere on macOS without NVIDIA, this may return NoDevice.
            match res {
                Ok(devs) => {
                    assert!(!devs.is_empty());
                    assert!(devs.iter().any(|d| d.vendor_id == 0x10de));
                }
                Err(Rtx30Status::NoDevice) => {}
                Err(e) => panic!("unexpected error: {e}"),
            }
        }
        #[cfg(not(target_os = "macos"))]
        {
            assert_eq!(res.unwrap_err(), Rtx30Status::NotImplemented);
        }
    }

    #[test]
    fn status_display() {
        assert_eq!(Rtx30Status::NotImplemented.to_string(), "NOT_IMPLEMENTED");
    }

    #[test]
    fn init_plan_runs_as_scaffold() {
        let plan = InitPlan::for_target(known_target_rtx3060_ga106());
        let report = run_basic_init(&plan).unwrap();
        assert!(!report.is_empty());
        assert_eq!(report[0].0, InitStage::ProbePci);
    }

    #[test]
    fn allowlist_blocks_unknown_register() {
        use crate::mmio::{Mmio, StubMmio};
        let mmio = StubMmio;
        let err = mmio.read_allowlisted(0xDEAD_BEEF).unwrap_err();
        assert_eq!(err, Rtx30Error::RegisterNotAllowed);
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

        let pipeline = dev.create_compute_pipeline("vector_add", vector_add_kernel).unwrap();
        let queue = dev.create_command_queue().unwrap();
        let mut cb = queue.create_command_buffer().unwrap();
        cb.dispatch_1d(&pipeline, vec![0, 1, 2], 4).unwrap();

        let mut buffers = vec![a, b, c];
        queue.submit_and_wait(&cb, &mut buffers).unwrap();

        for i in 0..4u32 {
            let got = u32::from_le_bytes(buffers[2].read(i as usize * 4, 4).unwrap().try_into().unwrap());
            assert_eq!(got, i + i * 10);
        }
    }
}
