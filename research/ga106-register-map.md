# GA106 / RTX 3060 (0x2504) Register Map (Public Reference)

> **Target card (confirmed):** NVIDIA GeForce RTX 3060, GA106, PCI `10de:2504`, rev `a1`, 12 GB.
>
> **Important honesty note:** this is **not** a live MMIO dump from your GPU.
> A safe "dump all registers" from a running macOS system is not practical here
> without a controlled driver and an allowlist (blind MMIO reads can be unsafe).
> Also, "all registers required for a full driver" is not fully publicly
> documented for GA10x.
>
> This document compiles the **public baseline register blocks/names** (Nouveau /
> envytools naming) that are relevant to building a real driver for GA10x/GA106.
> Use it as a working map; verify each register against Nouveau code and
> envytools before touching hardware.

## Primary references (source of truth)

- envytools docs: https://envytools.readthedocs.io/en/latest/hw/index.html
- envytools register DB/XML: https://github.com/envytools/envytools/
- Nouveau (Linux): `drivers/gpu/drm/nouveau/` (especially `nvkm/subdev/`, `nvkm/engine/`)
- Mesa NVK: `src/nouveau/` (GA10x/NVK paths)
- Linux pci.ids / local `lspci -nnvv` for BAR layout

For GA10x specifically, check Nouveau paths:
- `nvkm/subdev/mc/ga100.c` (master control)
- `nvkm/subdev/fb/ga102.c` / memory
- `nvkm/subdev/gsp/ga102.c` (GSP boot path, critical on Ampere)
- `nvkm/subdev/top/ga100.c`
- `nvkm/engine/fifo/ga102.c`, `nvkm/engine/gr/ga102.c`

---

## 0. PCI config space (required for attach/probe)

Source: PCIe spec + Nouveau `nvkm/subdev/pci/`.

| Register | Offset | Size | Purpose |
|---|---:|---:|---|
| `PCI_VENDOR_ID` | 0x00 | 16 | Vendor (0x10DE) |
| `PCI_DEVICE_ID` | 0x02 | 16 | Device (0x2504 for this card) |
| `PCI_COMMAND` | 0x04 | 16 | Bus master/memory/io enable |
| `PCI_STATUS` | 0x06 | 16 | Status |
| `PCI_REVISION_ID` | 0x08 | 8 | Revision (0xA1) |
| `PCI_CLASS_*` | 0x09/0x0A/0x0B | 8/8/8 | Class code (VGA/3D) |
| `PCI_HEADER_TYPE` | 0x0E | 8 | Header type |
| `PCI_BAR0..BAR5` | 0x10..0x24 | 32/64 | MMIO/VRAM apertures |
| `PCI_SUBSYSTEM_VENDOR/DEVICE` | 0x2C/0x2E | 16 | Board ID |
| `PCI_CAP_PTR` | 0x34 | 8 | Capability list |
| `PCI_INTERRUPT_LINE/PIN` | 0x3C/0x3D | 8 | Legacy INTx |
| PCIe/PM/MSI/MSI-X caps | cap list | var | Power management, MSI/MSI-X, PCIe link |

**GA106 note:** BAR0 is the main MMIO window (PRAMIN/MMIO registers). BAR1 is typically a large VRAM aperture. Confirm exact sizes on this card.

---

## 1. PMC - Master Control (boot/enable) [BAR0 + 0x000000]

Source: envytools `pmc.xml`, Nouveau `nvkm/subdev/mc/`.

| Register | Address | Purpose |
|---|---:|---|
| `NV_PMC_BOOT_0` | 0x000000 | GPU architecture/stepping ID (critical for GA106 identification) |
| `NV_PMC_BOOT_1` | 0x000004 | Strap/info (variant-dependent) |
| `NV_PMC_BOOT_2` | 0x000008 | (platform/strap, variant) |
| `NV_PMC_INTR_0` | 0x000100 | Pending interrupts (top-level) |
| `NV_PMC_INTR_1` | 0x000104 | Pending interrupts (engine routing, arch-dependent) |
| `NV_PMC_INTR_EN_0` | 0x000140 | Interrupt enable (legacy) |
| `NV_PMC_INTR_EN_1` | 0x000144 | Interrupt enable |
| `NV_PMC_ENABLE` / `NV_PMC_DEVICE_ENABLE` | 0x000200 | Engine enable bits (PFIFO/PGRAPH/PFB/PTIMER/CE/DISP etc.) |
| `NV_PMC_ELPG_ENABLE` | 0x00020C | Power gating control (careful) |

**Full-driver need:** read boot ID for chip identification; manage engine enable/reset; handle top-level IRQ dispatch.

---

## 2. PBUS / PBUS - Bus control [BAR0 + 0x001000]

Source: envytools `pbus.xml`, Nouveau `nvkm/subdev/bus/`.

| Register | Address | Purpose |
|---|---:|---|
| `NV_PBUS_SW_SCRATCH(i)` | 0x001400 + i*4 | Scratch registers |
| `NV_PBUS_INTR_*` | 0x001100 range | Bus interrupts |
| `NV_PBUS_BAR1_BLOCK` | 0x001704 (arch-dep) | BAR1 config |
| `NV_PBUS_EXT_CG_*` | ~0x001500+ | Clock gating (platform-specific) |

**Full-driver need:** basic bus init sanity, scratch/debug, BAR config understanding.

---

## 3. PTIMER - Time / timer [BAR0 + 0x009000]

Source: envytools `ptimer.xml`, Nouveau `nvkm/subdev/timer/`.

| Register | Address | Purpose |
|---|---:|---|
| `NV_PTIMER_INTR_0` | 0x009100 | Timer interrupt status |
| `NV_PTIMER_INTR_EN_0` | 0x009140 | Timer interrupt enable |
| `NV_PTIMER_NUMERATOR` | 0x009210 | Clock ratio numerator |
| `NV_PTIMER_DENOMINATOR` | 0x009220 | Clock ratio denominator |
| `NV_PTIMER_TIME_0` | 0x009400 | Time low |
| `NV_PTIMER_TIME_1` | 0x009410 | Time high |
| `NV_PTIMER_ALARM_0` | 0x009420 | Alarm |

**Full-driver need:** timestamping, scheduling/alarm.

---

## 4. PFB / Memory controller / VRAM [BAR0 + 0x100000 range]

Source: envytools `memory/nv50-pfb.xml` and GA10x-specific Nouveau code.

| Block/Register area | Address range | Purpose |
|---|---:|---|
| `PFB` / priv ring aliases | 0x100000.. | Memory controller / VRAM config |
| `NV_PFB_CSTATUS` (legacy name varies) | ~0x10020C | VRAM size/status (arch-dependent) |
| `PFB_PA_*` page tables / partition | 0x100000+ | Partition/memory config |
| `PBFB` (per partition) | varies by chip | Physical FB partitions |

**GA10x note:** Memory subsystem is significantly different from older chips; Nouveau GA102 FB code is the reference. VRAM size/type/training is also tied to VBIOS/GSP init.

**Full-driver need:** VRAM size, memory partitions, page table format, BAR/PRAMIN access.

---

## 5. PRAMIN / PRAM / BAR2 window [BAR0 + 0x00700000 area, arch-dependent]

Source: envytools `pmemory.xml`.

| Register/area | Address | Purpose |
|---|---:|---|
| `PRAMIN` window | 0x700000..0x7FFFFF (older mapping concept) | VRAM-in-BAR0 window (legacy) |
| `PBUS_BAR0_WINDOW` / BAR2 config | PBUS regs | Mapping control (arch-dependent) |

**GA10x note:** prefer modern MMU mappings over legacy PRAMIN assumptions; verify with Nouveau.

---

## 6. PFIFO / PBDMA / Runlist (command submission) [BAR0 + 0x002000 / 0x800000+]

Source: envytools `pfifo.xml`, Nouveau `nvkm/engine/fifo/ga102.c`.

This is one of the most critical and arch-sensitive blocks.

| Block | Typical range | Purpose |
|---|---:|---|
| `PFIFO` control | 0x002000.. | Top-level FIFO control/interrupts |
| `PFIFO_RUNLIST` | 0x022700/0x02A000 areas (arch-dep) | Runlist submission |
| `PFIFO_USERMODE` | BAR0 usermode doorbells (GA10x specific) | Usermode doorbell |
| `PBDMA` engines | 0x040000+ per engine | DMA/pushbuffer engines |
| `PBDMA_INTR_*` | per PBDMA | PBDMA interrupts |
| `PBDMA_METHOD_*` | per PBDMA | Method submission state |

**GA10x/Ampere note:** GA102+ uses the newer runlist/channel model (GSP-RM assisted on Nouveau/NVK path). A "full driver" likely needs either:
- GSP-RM firmware path (matches Nouveau/NVK modern path), or
- deep reverse engineering of non-GSP scheduling (much harder).

**Full-driver need:** channel allocation, runlist, doorbells, fault handling.

---

## 7. PGRAPH / GR / Compute engine [BAR0 + 0x400000+]

Source: envytools `graph/` (large), Nouveau `nvkm/engine/gr/`.

| Block | Range | Purpose |
|---|---:|---|
| `PGRAPH` | 0x400000..0x5FFFFF | Graphics/compute engine |
| `PGRAPH_INTR` | 0x400100 | GR interrupt status |
| `PGRAPH_INTR_EN` | 0x40013C/0x400140 | GR interrupt enable |
| `PGRAPH_TRAP_*` | 0x400108+ | Trap reasons |
| `PGRAPH_GPC_*` | per-GPC offsets | GPC units |
| `PGRAPH_TPC_*` | per-TPC offsets | TPC units |
| `PGRAPH_ROP_*` | per-ROP | ROP units |
| `PGRAPH_FECS/GPCCS` falcon | GR falcon areas | GR context switching microcontrollers |

**GA106 specifics (from public GA10x info):** GA106 has fewer GPC/TPC units than GA102; counts must be read from topology registers.

**Full-driver need:** GR init, context init, FECS/GPCCS firmware, shader launch, compute class methods.

---

## 8. CE (Copy Engines) [engine ranges]

Source: Nouveau `nvkm/engine/ce/`.

| Block | Purpose |
|---|---|
| `CE*_LAUNCH` / PBDMA-backed CE | Async copy engine |
| CE interrupt registers | Completion/errors |

**Full-driver need:** buffer copies, DMA transfers, VRAM<->sysmem.

---

## 9. GSP / Falcon / ACR (critical for Ampere) [falcon regs]

Source: Nouveau `nvkm/subdev/gsp/ga102.c`, `nvkm/subdev/sec2/`.

Ampere (GA10x) practical bring-up on open drivers is heavily GSP-based.

| Block | Purpose |
|---|---|
| `GSP_FALCON_*` | GSP falcon control |
| `SEC2_FALCON_*` | Security engine (firmware bootstrap) |
| `NVDEC/other falcons` | Media engines |
| `ACR/ WPR` regions | Secure boot / WPR memory regions |
| GSP message queues / CMDQ | RM<->GSP RPC transport |

**Key registers/concepts (names vary):**
- `FALCON_IRQSSET/CLR/STAT/MODE`
- `FALCON_MAILBOX0/1`
- `FALCON_ITFEN`, `FALCON_CPUCTL`, `FALCON_BOOTVEC`, `FALCON_DMACTL`
- `FALCON_HWCFG`, `FALCON_SCTL`

**Full-driver need (realistic GA10x path):** load GSP firmware, establish RPC, let GSP-RM manage many GPU subsystems.

---

## 10. NVDEC / NVENC / NVJPG / OFA (media, optional for "full")

Source: Nouveau falcon engine code.

| Engine | Purpose |
|---|---|
| NVDEC | Video decode |
| NVENC | Video encode |
| NVJPG | JPEG |
| OFA | Optical flow |

**Full-driver need:** only for media acceleration; not required for basic compute/display.

---

## 11. Display (PDisplay / EVO) [BAR0 + 0x610000 / 0x640000+]

Source: envytools `display/`, Nouveau `nvkm/engine/disp/`.

| Block | Range | Purpose |
|---|---:|---|
| `PDISP` core | 0x610000 | Display core control/interrupts |
| `PDISPLAY.INTR_*` | 0x610000+ | Display interrupts |
| `EVO` / `NVKMS` channels | 0x640000+ / channel regs | Display channel submission |
| `SOR/DFP/HDMI` regs | display subblocks | Output encoders |
| `PPLL` / clock regs | display clocking | Pixel/link clocks |

**GA10x note:** display is complex; modern NVIDIA uses EVO/NVKMS-style channel programming.

**Full-driver need:** modeset, scanout, cursor, pageflip, hotplug (optional but needed for real desktop).

---

## 12. PCIe / link / power / thermal / clocks

Source: Nouveau `nvkm/subdev/therm/`, `clk/`, `pmu/`, `pci/`.

| Block | Purpose |
|---|---|
| `PTherm` (0x20000) | Thermal sensors/fan/PWM |
| `PWR/PMU falcon` (0x10A000) | Power management microcontroller |
| `PCLOCK/PCTRL` | Clocks/pll (chip-specific) |
| `FUSE` (0x21000 / 0x224000 ranges vary) | Fused config (TPC/GPC counts, SKU) |
| `PGPIO` (0x0D000) | GPIO/fan/external devices |
| `I2C`/`DDC` | Display EDID/I2C |

**Full-driver need:** safe clock/power init, thermal protection, fan control, reading fused topology.

---

## 13. MMU / memory management

Source: envytools memory docs, Nouveau `nvkm/subdev/mmu/`.

| Concept | Purpose |
|---|---|
| Page directory/page table formats (GA10x) | Virtual memory |
| Fault buffer (`MMU_FAULT`) | Page fault reporting |
| BAR faults | Host access faults |
| PRAMIN vs BAR1/2 mapping | Apertures |

**GA10x note:** MMU format differs from Maxwell/Pascal/Turing; use GA100/GA102 MMU definitions.

---

## 14. Minimal "full driver" register checklist (practical)

If the goal is a *working* driver (not just probe), the minimum real blocks are:

1. **PCI config** - identify/match, enable bus master/memory, MSI/MSI-X.
2. **PMC_BOOT/ENABLE/INTR** - chip ID, engine enable, IRQ.
3. **PTIMER** - timebase.
4. **PBUS** - basic bus state.
5. **PFB/MMU/FUSE** - VRAM size, topology, memory map.
6. **GSP/SEC2/ACR falcon regs** - GA10x bootstrap (practical path).
7. **PFIFO/PBDMA/runlist/usermode** - command submission.
8. **PGRAPH/GR/GPC/TPC** - compute/graphics execution.
9. **CE** - DMA copies.
10. **PTherm/PMU/clk** - safe power/thermal.
11. **PDISP/EVO** - display output (for desktop).

Without (6) GSP path, GA10x bring-up is drastically harder.

---

## What to do next on this machine (safe)

1. Keep using read-only inventory (`make probe`) and record BAR sizes.
2. On Linux (same card), capture `lspci -vvnn` and Nouveau dmesg for authoritative BAR/boot reference.
3. Cross-reference this map with:
   - `envytools/rnndb` (register definitions)
   - `nouveau/nvkm/subdev/gsp/ga102.c` (Ampere bootstrap)
4. Only after that, build a controlled read-only MMIO probe for a **small allowlist**
   (e.g. `PMC_BOOT_0`, `PTIMER` time, fuse/topology regs) inside a disposable test setup.

## Explicit limitation

This file cannot honestly claim to be "every register required for a full driver".
A production-quality NVIDIA driver touches thousands of registers/fields across
chip generations and depends on firmware (GSP/VBIOS) behavior. This is the
correct GA106/GA10x baseline map to start from.
