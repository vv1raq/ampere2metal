# RTX30MetalExperiment

Experimental R&D project exploring a **Metal-oriented GPU stack for NVIDIA RTX 30xx (Ampere) on macOS** without a Vulkan translation layer.

> **Status:** research scaffold. Real IOKit kext + IOUserClient code exists (read-only), but there is no loaded/working driver, no Metal acceleration, and no hardware support yet.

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
- Initial reference device: RTX 3060 (12 GB)
- Host OS: macOS (Hackintosh/Apple Silicon not a target)

## Why this is hard

A practical path would require most of the following:

- PCIe/MMIO bring-up and device ownership on macOS
- Firmware/bootstrap understanding
- Memory manager (VRAM/GTT, page tables, residency)
- Command submission / channels / scheduling
- Compute/graphics engine initialization
- Shader compiler/toolchain (Metal shader model -> NVIDIA ISA/microcode path)
- Display/output path (optional but needed for real desktop use)
- IOKit/Metal integration surface (private Apple GPU stack interfaces)

## Repository layout

```text
docs/        Research notes, roadmap, architecture
driver/      Future macOS kernel-side experiments (IOKit/kext)
runtime/     Future user-space runtime/compiler experiments
research/    Hardware/firmware/ISA notes and traces
tools/       Helper scripts
scripts/     Build/package scripts
```

## Starting point

See:
- [docs/ROADMAP.md](docs/ROADMAP.md)
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)
- [docs/RESEARCH.md](docs/RESEARCH.md)

## Legal / safety

This repository is for experimental research. Do not use on production systems. Kernel/driver experiments may panic or destabilize macOS.

## License

TBD.
