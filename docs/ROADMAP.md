# Roadmap

## Phase 0 — Research scaffold (current)
- [ ] Define scope and constraints (RTX 30xx / Ampere / macOS)
- [ ] Collect public references (Nouveau/envytools/Mesa/NVK, Linux driver interfaces, GPU docs)
- [ ] Document target device IDs (RTX 3060/3070/3080/3090 etc.)
- [ ] Set up repo structure and notes

## Phase 1 — Hardware/OS reconnaissance
- [ ] Inventory RTX 3060 PCI IDs, BARs, basic registers (from Linux reference)
- [ ] Study Nouveau/NVK code paths for GA10x boot/compute basics
- [ ] Study macOS IOKit PCI driver attachment constraints
- [ ] Define minimal "can attach and read MMIO safely" experiment

## Phase 2 — Minimal kernel-side probe
- [ ] IOKit driver skeleton (no GPU programming)
- [ ] PCI attach/match for selected RTX 30xx IDs
- [ ] MMIO BAR mapping + read-only diagnostics
- [ ] Safe logging and bring-up gates

## Phase 3 — Boot/Firmware research
- [ ] Document Ampere boot sequence from open references
- [ ] Identify required firmware/components
- [ ] Evaluate feasibility of command submission without proprietary macOS NVIDIA stack

## Phase 4 — Compute path prototype (long-term)
- [ ] Memory management prototype
- [ ] Command submission prototype
- [ ] Minimal compute shader execution path (off-macOS reference first)

## Phase 5 — Metal-facing layer (very long-term)
- [ ] Define Metal-facing ABI/runtime boundary
- [ ] Shader translation strategy (MSL -> intermediate -> NVIDIA ISA)
- [ ] Resource/buffer/texture model mapping
- [ ] Display/present integration research

## Reality check

This is a multi-year R&D effort with high uncertainty. Early milestones should focus on documentation and safe read-only probing, not on "Metal works".
