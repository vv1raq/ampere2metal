# Runtime (Rust stub)

User-space runtime boundary placeholder, implemented as a Rust library crate.

## What exists

- `Cargo.toml` - `rtx30-runtime` crate
- `src/` modules:
  - `error.rs` - error types
  - `regs.rs` - GA106 register offsets + read-only allowlist
  - `mmio.rs` - read-only MMIO trait (allowlist enforced)
  - `device.rs` - device model (`Simulator` / future `MacOsDriver` backend)
  - `buffer.rs` - buffer API
  - `pipeline.rs` - compute pipeline/kernel context (Level A scaffold)
  - `command.rs` - command buffer/queue + simulated dispatch
  - `init.rs` - staged initialization plan
- `src/bin/rtx30-init.rs` - prints init plan
- `src/bin/rtx30-sim-demo.rs` - Level A simulated compute demo (vector add)

## Purpose

Define the intended Metal-facing runtime boundary early, without claiming a
working Metal implementation. The long-term direction is:

`MSL / Metal-facing API -> IR -> NVIDIA target (no Vulkan translation layer)`

## Build / test

From the repo root:

```sh
make runtime       # cargo check
make runtime-test  # cargo test
```
