# Driver (IOKit kext + IOUserClient)

Experimental macOS kernel-side driver for RTX 30xx (Ampere).

This is a **real IOKit kext** implementation (IOService + IOUserClient), kept
read-only and safety-gated. It is not a production driver.

## Files

- `rtx30_ids.h` - known RTX 30xx PCI IDs (seed list, must be verified per card)
- `rtx30_regs.h` - GA106/GA10x register offsets + read-only allowlist
- `RTX30UserClientShared.h` - shared kernel/user ABI (method selectors + structs)
- `RTX30MetalDriver.hpp/.cpp` - IOKit `IOService`/`IOPCIDevice` driver
- `RTX30MetalUserClient.hpp/.cpp` - IOUserClient (external method dispatch)
- `Info.plist` - kext personality template (**matching disabled by default for safety**)

## What the driver does

1. Matches an NVIDIA RTX 30xx PCI device (`probe`).
2. Attaches to the PCI provider (`start`).
3. Reads PCI config (vendor/device/revision/subsystem) and logs BAR metadata.
4. Maps BAR0 read-only (if possible).
5. Reads **allowlisted** early registers only (`PMC_BOOT_0`, `PMC_ENABLE`, `PMC_DEVICE_ENABLE`, `PTIMER`).
6. Registers the service for `IOServiceOpen()`.
7. Serves a read-only IOUserClient for user-space diagnostics.

## IOUserClient ABI (read-only)

External methods (see `RTX30UserClientShared.h`):

| Selector | Name | Input | Output | Description |
|---|---:|---|---|---|
| 0 | `GetDriverVersion` | - | `RTX30DriverStatus` | Driver version/status |
| 1 | `GetDeviceInfo` | - | `RTX30DeviceInfo` | PCI identity + BAR summary |
| 2 | `GetBarInfo` | scalar: BAR index | `RTX30BarInfo` | BAR base/size |
| 3 | `ReadReg32` | `RTX30ReadReg32In` | `RTX30ReadReg32Out` | Read allowlisted BAR0 reg |
| 4 | `GetStatus` | - | `RTX30DriverStatus` | Attach/map/client status |

Safety properties:
- No MMIO writes.
- No firmware loading.
- No command submission / DMA.
- `ReadReg32` accepts only 4-byte-aligned, allowlisted offsets.
- `IOPCIMatch` is disabled by default (`0x00000000`).

## User-space client

`tools/rtx30_ctl.c` is a minimal IOKit client:

```sh
make ctl
./build/rtx30_ctl status
./build/rtx30_ctl info
./build/rtx30_ctl bars
./build/rtx30_ctl read 0x00000000
```

## Build (kext, best-effort)

Requires macOS KDK installed:

```sh
make kext-info
make kext
```

Output bundle: `build/RTX30MetalDriver.kext`

Real loading requires code signing/entitlements and a disposable macOS test setup.
Do **not** load on a non-disposable machine or against an active display GPU.
