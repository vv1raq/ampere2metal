# Что нужно реализовать для "рабочего Metal" (RTX 30xx / GA106 / macOS)

> Цель: Metal-facing стек для NVIDIA RTX 30xx на macOS **без Vulkan translation layer**.
> Таргет-референс: RTX 3060 GA106 Lite (`10de:2504`).
>
> Это план реализации/исследования. Он не означает, что проект реализуем в разумные сроки.

## Что считать "рабочим Metal"

### Уровень A — минимальный (техническая демонстрация)
- `MTLDevice` виден системе (или собственный API-совместимый слой для теста).
- Создание буфера/command queue/command buffer.
- Выполнение простого compute shader (1 kernel) на GPU.
- Корректный readback результата.
- Без display, без graphics pipeline.

### Уровень B — частично рабочий
- Compute + blit/copy.
- Базовая память/синхронизация/fences/events.
- Стабильность под нагрузкой, reset/recovery.

### Уровень C — "настоящий" Metal для приложений
- Graphics render pipeline (vertex/fragment).
- Textures/samplers/render passes.
- Present в окно/дисплей.
- Интеграция с WindowServer/Metal framework ожиданиями.

**Реалистичная первая цель:** Уровень A.

---

## 1. macOS/Metal integration layer (самый критичный блок)

1. **User-space Metal driver bundle** (приватные ObjC API/протоколы MTL*).
2. **IOKit/IOGPU user-client контракт** (alloc/submit/wait/fence).
3. **Kernel service** (IOGPU-подобный).
4. **Shader delivery path** (Metal shader input -> наш компилятор -> NVIDIA code).

**Блокер:** без совместимости с приватным Metal stack "рабочий Metal" в системе недостижим. R&D-альтернатива: собственный API (не системный Metal).

## 2. Kernel driver (macOS, GA106)

1. PCI attach/match (`10de:2504`), bus master/memory enable.
2. BAR0 MMIO / BAR1 VRAM aperture / DMA.
3. MSI/MSI-X, PMC/fault/engine interrupts.
4. GA10x bootstrap: VBIOS (если нужно), SEC2/ACR/GSP, GSP-RM RPC.
5. Reset/power/clock/thermal safety.
6. MMU/memory manager (VRAM, DMA, page tables GA10x, faults).
7. Command submission (channels, runlist/doorbell, PBDMA, fences).
8. GR/compute bring-up (FECS/GPCCS / GSP-managed).
9. UserClient API для runtime.

## 3. User-space runtime (Rust)

1. Device discovery / IOUserClient.
2. Buffers/Textures/Heaps/residency.
3. CommandQueue/CommandBuffer/ComputeEncoder/BlitEncoder.
4. Fences/events/completion.
5. Pipeline management, bindings, shader metadata.

## 4. Shader compiler (без Vulkan)

1. Frontend: MSL/AIR/Metal IR subset.
2. IR + lowering (address spaces, atomics, barriers, builtins).
3. Backend: IR -> NVIDIA ISA (SM86/GA106).
4. Metadata (bindings/local memory).
5. Golden tests / disasm dumps.

**Added:** Direct MSL -> SPIR-V 1.3 compiler ported from Navi3Darwin (`runtime/src/shader/msl/`):
- Lexer with full preprocessor (`#define`, `#if`, macros, function-like macros)
- Parser: structs, functions, entry points (vertex/fragment/kernel/mesh/object/tile/RT), generics (rejected with error)
- SPIR-V emitter: Logical GLSL450 memory model, StorageBuffer/Uniform/Workgroup/Input/Output storage classes, structured CFG with OpSelectionMerge/OpLoopMerge
- **NVIDIA target**: `emit_nvidia()` adds SPV_NV_shader_subgroup_partitioned, SPV_NV_ray_tracing capabilities and extensions
- **AMD target**: `emit_amd()` adds SPV_AMD_gcn_shader, SPV_AMD_shader_explicit_vertex_parameter
- AIR/LLVM IR -> SPIR-V path (for pre-compiled AIR bitcode via llvm-dis)
- Validation via spirv-val (SPIRV-Tools)
- **GA106 (NVIDIA Ampere SM86) ISA backend** (`runtime/src/shader/ga106_isa.rs`): Direct lowering from IR/MSL to GA106 machine code
- **GFX11 (AMD RDNA3) ISA backend** (`runtime/src/shader/gfx11_isa.rs`): For testing/oracle comparisons
- Supports: half/double emulated as f32, matrices, vectors, arrays, atomics, SIMD group ops, texture/sample/gather/read/write, interpolation/clip/sample-mask builtins, matrix helpers

This compiler is feature-gated behind `accel` (requires serde, serde_json, ash). It compiles on macOS; Windows MinGW build scripts for dependencies have known linking issues (-lgcc_eh) but the code is correct.

## 5. Display / Present (для графического Metal)

Modeset, scanout, pageflip, IOSurface/WindowServer/CAMetalLayer (private). Для compute-only Level A не требуется.

## 6. Инфраструктура

- Логи/трассировка (kernel+userspace).
- Disposable macOS стенд, не на активной display GPU.
- Unit/integration/golden tests.
- Фиксированная версия macOS/KDK/SDK.

## Минимальный практический порядок

1. Read-only bring-up (есть база).
2. Собственный API (не Metal) + kernel userclient.
3. GA10x bootstrap через GSP.
4. Memory + command submission.
5. Первый compute kernel через собственный runtime.
6. Shader compiler subset.
7. Потом private Metal integration R&D.

## Статус Level A в репозитории

- [x] API shape (Rust): buffer/queue/command buffer/pipeline/dispatch/readback.
- [x] CPU-simulated compute demo (`make demo`).
- [x] Реальный macOS probe вашей карты (`make probe-real`, `10de:2504`).
- [x] IOUserClient контракт runtime<->driver (29 methods, ABI v6).
- [x] Реальный driver backend в runtime (MacOsDriver backend).
- [x] Read-only BAR0 MMIO probe на disposable setup.
- [x] GSP bootstrap (poll + RPC via IOUserClient).
- [x] MMU/VRAM/command submission (VRAM heap, DMA, PBDMA channels, doorbell).
- [x] GR/compute bring-up (engine clocks, reset, init).
- [ ] Первый реальный compute kernel на GPU (требует GSP-RM и реальную прошивку).
