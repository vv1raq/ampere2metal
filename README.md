# RTX30MetalExperiment

Experimental R&D project exploring a **Metal-oriented GPU stack for NVIDIA RTX 30xx (Ampere) on macOS** without a Vulkan translation layer.

> **Status:** research scaffold / base skeleton. There is no working driver, no Metal acceleration, and no hardware support yet.

## Goal

Research what would be required to expose RTX 30xx functionality on macOS through a Metal-facing stack **without Metal->Vulkan retranslating/translation**.

This project is intentionally scoped as a long-term reverse-engineering / systems R&D effort, not a near-term usable driver.

## Non-goals (for now)

- No working Metal driver.
- No production kext.
- No claims of macOS/NVIDIA support.
- No Vulkan translation layer as the primary architecture.
- No bypass instructions for macOS security protections.

## Target

- GPU family: NVIDIA GeForce RTX 30xx (Ampere, GA10x)
- Confirmed local reference device: RTX 3060 GA106 Lite (`10de:2504`, rev A1, 12 GB)
- Host OS: macOS

## Project structure

```text
docs/
  ARCHITECTURE.md      High-level stack
  ROADMAP.md           Phases
  RESEARCH.md          References
  BRINGUP.md           Safe bring-up plan
  INIT.md              Basic initialization sequence
driver/
  rtx30_ids.h          PCI IDs
  rtx30_regs.h         Register offsets + read-only allowlist
  RTX30MetalDriver.*   IOKit PCI skeleton (staged, read-only)
  Info.plist           Kext personality (matching disabled by default)
runtime/               Rust crate (rtx30-runtime)
  src/lib.rs           Exports
  src/error.rs         Errors
  src/regs.rs          Register constants + allowlist
  src/mmio.rs          Read-only MMIO trait
  src/device.rs        Device model (Simulator / future MacOsDriver)
  src/buffer.rs        Buffer API
  src/pipeline.rs      Compute pipeline/kernel context
  src/command.rs       Command buffer/queue/dispatch
  src/init.rs          Staged init plan
  src/bin/rtx30-init.rs      CLI init report
  src/bin/rtx30-sim-demo.rs  Level A simulated compute demo
research/
  device-notes.md      Confirmed card facts
  ga106-register-map.md  GA106/GA10x public register map
tools/
  probe_rtx30_macos.sh Read-only macOS inventory probe
```

## Quick start (safe)

```sh
# Check the Rust runtime
make runtime

# Run runtime tests
make runtime-test

# Print the staged init scaffold
make init

# Run Level A simulated compute demo (CPU simulator, API shape)
make demo

# Inventory NVIDIA GPUs on macOS (read-only)
make probe
```

## Safety

- The driver skeleton is read-only and has PCI matching disabled by default.
- Do not attach experiments to an active display GPU on a non-disposable machine.
- No MMIO writes, no firmware loading, no command submission.

## Starting point

- [docs/METAL_IMPLEMENTATION.md](docs/METAL_IMPLEMENTATION.md)
- [docs/INIT.md](docs/INIT.md)
- [docs/BRINGUP.md](docs/BRINGUP.md)
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- [docs/ROADMAP.md](docs/ROADMAP.md)
- [research/ga106-register-map.md](research/ga106-register-map.md)

## License

TBD.
