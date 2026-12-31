use rtx30_runtime::init::known_target_rtx3060_ga106;
use rtx30_runtime::{Device, KernelContext, Result};

fn vector_add_kernel(ctx: &mut KernelContext) -> Result<()> {
    let i = ctx.global_id as usize;
    let a = {
        let b = ctx.buffer(0)?;
        let start = i * 4;
        u32::from_le_bytes(b[start..start + 4].try_into().unwrap())
    };
    let bval = {
        let b = ctx.buffer(1)?;
        let start = i * 4;
        u32::from_le_bytes(b[start..start + 4].try_into().unwrap())
    };
    let out = a + bval;
    let dst = ctx.buffer_mut(2)?;
    let start = i * 4;
    dst[start..start + 4].copy_from_slice(&out.to_le_bytes());
    Ok(())
}

fn main() -> std::result::Result<(), Box<dyn std::error::Error>> {
    let dev = Device::new_simulator(known_target_rtx3060_ga106());
    println!("Level A simulator demo");
    println!("Device: {} ({:?})", dev.info().name, dev.backend());

    let n = 8u32;
    let mut a = dev.create_buffer((n * 4) as usize)?;
    let mut b = dev.create_buffer((n * 4) as usize)?;
    let c = dev.create_buffer((n * 4) as usize)?;
    for i in 0..n {
        a.write(i as usize * 4, &i.to_le_bytes())?;
        b.write(i as usize * 4, &(100 + i).to_le_bytes())?;
    }

    let pipeline = dev.create_compute_pipeline("vector_add", vector_add_kernel)?;
    let queue = dev.create_command_queue()?;
    let mut cb = queue.create_command_buffer()?;
    cb.dispatch_1d(&pipeline, vec![0, 1, 2], n)?;

    let mut buffers = vec![a, b, c];
    queue.submit_and_wait(&mut cb, &mut buffers)?;

    for i in 0..n {
        let got = u32::from_le_bytes(buffers[2].read(i as usize * 4, 4)?.try_into().unwrap());
        println!("out[{i}] = {got}");
    }
    Ok(())
}
