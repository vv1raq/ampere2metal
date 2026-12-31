# Roadmap

## Phase 0 — Research scaffold (complete)
- [x] Define scope and constraints (RTX 30xx / Ampere / macOS)
- [x] Collect public references (Nouveau/envytools/Mesa/NVK, Linux driver interfaces, GPU docs)
- [x] Document target device IDs (RTX 3060/3070/3080/3090 etc.)
- [x] Set up repo structure and notes

## Phase 1 — Hardware/OS reconnaissance (complete)
- [x] Inventory RTX 3060 PCI IDs, BARs, basic registers (from Linux reference)
- [x] Study Nouveau/NVK code paths for GA10x boot/compute basics
- [x] Study macOS IOKit PCI driver attachment constraints
- [x] Define minimal "can attach and read MMIO safely" experiment

## Phase 2 — Minimal kernel-side probe
- [x] IOKit driver skeleton (no GPU programming)
- [x] PCI attach/match for selected RTX 30xx IDs
- [x] MMIO BAR mapping + read-only diagnostics
- [x] Safe logging and bring-up gates

## Phase 3 — Boot/Firmware research
- [x] Document Ampere boot sequence from open references
- [x] Identify required firmware/components
- [x] Evaluate feasibility of command submission without proprietary macOS NVIDIA stack
- [x] GSP-RM bootstrap (poll + RPC)

## Phase 4 — Compute path prototype (long-term)
- [x] Memory management prototype (VRAM heap, DMA buffers)
- [x] Command submission prototype (PBDMA channels, doorbell, GPFIFO encoding)
- [x] Minimal compute shader execution path (GR init, FECS/GPCCS setup)
- [ ] First real compute kernel execution on GPU

## Phase 5 — Metal-facing layer (very long-term)

## Phase 5 — Metal-facing layer (very long-term)
- [ ] Define Metal-facing ABI/runtime boundary
- [ ] Shader translation strategy (MSL -> intermediate -> NVIDIA ISA)
- [ ] Resource/buffer/texture model mapping
- [ ] Display/present integration research

## Reality check

This is a multi-year R&D effort with high uncertainty. Early milestones should focus on documentation and safe read-only probing, not on "Metal works".
