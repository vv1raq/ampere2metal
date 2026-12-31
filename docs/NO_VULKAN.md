# Metal on Ampere without Vulkan

Reference: nullmoth/nvidia-macos-driver. Its path is
`Metal -> AIR to SPIR-V translator -> NVK (Vulkan) -> NVIDIA open kernel modules -> GPU`.

Target path here:
`Metal -> plugin -> AIR to NIR -> NAK -> own command layer -> NVIDIA open kernel modules -> GPU`

NAK is Mesa's NVIDIA shader compiler. It takes NIR, so the Vulkan API layer can
in principle be left out; its coupling to Mesa still has to be worked through.

## Steps, each with a pass condition

1. Kernel: port NVIDIA open-gpu-kernel-modules to macOS instead of writing GSP
   boot and memory management by hand. Pass: GSP boots, RM answers a query.
2. Channel and compute object through RM. Pass: a semaphore release built by
   `gpu/rtx30_pushbuf.c` reaches memory.
3. One hand-compiled compute shader (QMD launch). Pass: vector add is correct.
4. **AIR -> SPIR-V -> NAK for simple compute kernels. Pass: same result from MSL.** (Implemented: `runtime/src/shader/` provides MSL/AIR -> SPIR-V 1.3 via `accel` feature with `emit_nvidia()` for NVIDIA target)
5. Metal plugin: device, buffers, compute pipeline.
6. Graphics pipeline, textures, then display (framebuffer, WindowServer).
7. **GA106 native ISA backend**: `runtime/src/shader/ga106_isa.rs` provides direct MSL/IR -> GA106 machine code for SM86 (Ampere).

The 0.6.0 kext is a diagnostic tool for this; step 1 replaces it.
It must not be loaded together with another driver that owns the GPU.

## Licensing

nullmoth's kexts and plugin are PolyForm Noncommercial 1.0.0 and its translator
is LGPL-3.0-or-later. No nullmoth code is copied into this repository.
