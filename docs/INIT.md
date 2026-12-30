# Basic Initialization (scaffold)

This document defines the base initialization flow for the project.
It matches the current code scaffolding in `driver/` and `runtime/`.

## Principles

- Read-only first.
- Explicit allowlist for any MMIO reads.
- No MMIO writes, no firmware load, no command submission in the base.
- GA10x real bring-up is expected to be GSP-RM-assisted (see research notes).

## Stages

| Stage | Component | Status | Notes |
|---|---|---|---|
| 1. PCI probe | tools/driver | implemented (scaffold) | `make probe` / IOKit match |
| 2. PCI attach | driver | scaffold | `IOPCIDevice::open` |
| 3. Read PCI config/BARs | driver | scaffold | vendor/device/rev/BAR metadata |
| 4. BAR0 map (read-only) | driver | scaffold | `mapDeviceMemoryWithIndex(0, kIOMapReadOnly)` |
| 5. Read allowlisted regs | driver/runtime | scaffold | `PMC_BOOT_0`, `PMC_ENABLE`, `PTIMER` |
| 6. Memory manager | runtime/driver | not implemented | VRAM/page tables/MMU |
| 7. GSP bootstrap | driver | not implemented | critical for GA10x |
| 8. Command submission | driver/runtime | not implemented | PFIFO/PBDMA/runlist/doorbells |
| 9. Compute init | runtime | not implemented | minimal compute path |
| 10. Display init | driver/runtime | not implemented | PDISP/EVO |

## Runtime (Rust) mapping

- `runtime/src/regs.rs` - register offsets + allowlist
- `runtime/src/mmio.rs` - read-only MMIO trait (allowlist enforced)
- `runtime/src/device.rs` - device/open/read early regs
- `runtime/src/init.rs` - init plan + staged execution report
- `runtime/src/bin/rtx30-init.rs` - CLI that prints the init plan

Run:

```sh
cargo run --manifest-path runtime/Cargo.toml --bin rtx30-init
```

## Driver (IOKit) mapping

- `driver/rtx30_ids.h` - PCI IDs
- `driver/rtx30_regs.h` - register offsets + allowlist
- `driver/RTX30MetalDriver.*` - staged read-only probe/init skeleton
- `driver/RTX30MetalUserClient.*` - IOUserClient (read-only external methods)
- `driver/RTX30UserClientShared.h` - kernel/user ABI

## Safety gate before real hardware reads

Before reading MMIO on a live card:
- use a disposable machine
- ensure the GPU is not the active display target
- keep BAR0 read-only
- read only allowlisted registers
- log and compare with Linux/Nouveau reference
