# Architecture (draft)

## Principle

No Vulkan translation layer as the primary path.

The intended (hypothetical) stack is:

```text
Metal-facing API/runtime
        |
        v
User-space compiler/runtime (MSL -> IR -> NVIDIA target)
        |
        v
Kernel driver (IOKit) / hardware command submission
        |
        v
RTX 30xx GPU (Ampere)
```

## Possible components

### 1. Kernel driver (`driver/`)
Responsibilities (future):
- PCI device match/attach
- BAR/MMIO mapping
- DMA/interrupt handling
- Firmware load/bootstrap
- Memory manager primitives
- Command channel/ring submission
- Power/clock/reset handling

### 2. User-space runtime (`runtime/`)
Responsibilities (future):
- Metal-facing shim/runtime
- Shader compilation pipeline
- Resource/pipeline state management
- Command buffer encoding

### 3. Research (`research/`)
- register notes
- traces
- firmware notes
- ISA/compiler experiments

## Major unknowns

- How much of Ampere bring-up can be done using public Nouveau/NVK knowledge.
- macOS kernel/userspace boundaries for a custom GPU stack.
- What private Metal integration points would be required.
- Shader compiler cost (MSL semantics to NVIDIA codegen without Vulkan/SPIR-V bridge).
