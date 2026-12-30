# Device Notes (RTX 30xx / Ampere)

Use this file to record confirmed facts about the target card(s).

## Confirmed target (this machine)

### Card
- Name: NVIDIA GeForce RTX 3060
- Board/variant: GA106 Lite (as reported by macOS)
- GPU die: GA106
- VRAM: 12 GB
- PCI vendor:device: `10de:2504`
- Subsystem vendor:device: `10de:????` (seen as 0x10de in ioreg; confirm full value)
- Revision: `0x00a1` (A1)
- Bus: PCIe x16
- Bus location (macOS): PCI display device (ioreg: `pci10de,2504` display node)
- Audio function: `10de:228e` (GA106 HD Audio)
- macOS display name: `NVIDIA GeForce RTX 3060` / Metal 3 reported by host driver

### BARs
| BAR | Size | Type | Notes |
|-----|------|------|-------|
| 0   | TBD  | MMIO | Main GPU MMIO (to confirm) |
| 1   | TBD  | VRAM aperture | (to confirm) |
| 2/3 | TBD  |      | (to confirm) |
| 5   | TBD  |      | (to confirm) |

> BAR sizes not read in this pass (read-only inventory only). Confirm via Linux `lspci -vv` or controlled macOS driver probe.

### Observations
- Card is present and driven by macOS stock NVIDIA/WebDriver-era stack as reported by system.
- Device ID matches `RTX_3060_LITE_GA106_DEVID` (0x2504) in `driver/rtx30_ids.h`.

### References
- `system_profiler SPDisplaysDataType` (local)
- `ioreg -lrw0 -c IOPCIDevice` (local)
- Nouveau source path: `drivers/gpu/drm/nouveau/` (GA10x)
- envytools/mmio docs: https://envytools.readthedocs.io/

## Template (for additional cards)

### Card
- Name:
- Board/variant:
- GPU die: (GA102 / GA104 / GA106 / ...)
- VRAM:
- PCI vendor:device: `10de:xxxx`
- Subsystem vendor:device:
- Bus location (macOS):
- Bus location (Linux):

### BARs
| BAR | Size | Type | Notes |
|-----|------|------|-------|
| 0   |      |      |       |

## Known IDs (seed, verify)

| Device ID | Name |
|-----------|------|
| 0x2503 | GeForce RTX 3060 (GA106) |
| 0x2504 | GeForce RTX 3060 Lite (GA106) |
| 0x2487 | GeForce RTX 3060 (GA104) |
| 0x2486 | GeForce RTX 3060 Ti (GA104) |
| 0x2484 | GeForce RTX 3070 (GA104) |
| 0x2482 | GeForce RTX 3070 Ti (GA104) |
| 0x2206 | GeForce RTX 3080 (GA102) |
| 0x2208 | GeForce RTX 3080 Ti (GA102) |
| 0x2204 | GeForce RTX 3090 (GA102) |

*Note: IDs vary by SKU/board revision. Confirm with your actual hardware.*
