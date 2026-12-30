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
- [ ] IOUserClient контракт runtime<->driver.
- [ ] Реальный driver backend в runtime.
- [ ] Read-only BAR0 MMIO probe на disposable setup.
- [ ] GSP bootstrap.
- [ ] MMU/VRAM/command submission.
- [ ] Первый реальный compute kernel на GPU.
