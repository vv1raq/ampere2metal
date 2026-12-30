# Driver (IOKit skeleton)

Experimental macOS kernel-side skeleton for RTX 30xx (Ampere).

## Files

- `rtx30_ids.h` - known RTX 30xx PCI IDs (seed list, must be verified per card)
- `rtx30_regs.h` - GA106/GA10x register offsets + read-only allowlist
- `RTX30MetalDriver.hpp/.cpp` - IOKit `IOService`/`IOPCIDevice` skeleton
- `Info.plist` - kext personality template (**matching disabled by default for safety**)

## Basic initialization sequence (current scaffold)

1. Probe/match NVIDIA RTX 30xx PCI device (`probe`).
2. Attach PCI provider (`start`).
3. Read PCI config (vendor/device/revision) and log BAR metadata.
4. Map BAR0 read-only (if possible).
5. Read **allowlisted** early registers only (e.g. `PMC_BOOT_0`, `PTIMER`).
6. Stop there. No GSP bootstrap, no memory manager, no command submission.

## Safety

- **No MMIO writes.**
- No firmware loading.
- No command submission.
- `Info.plist` has a dummy `IOPCIMatch` by default; do not enable matching on an
  active display GPU / non-disposable machine.
- A real kext build requires macOS KDK, signing, and a disposable test setup.
