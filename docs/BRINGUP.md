# Bring-up Notes (safe, early stage)

This document defines the **first safe milestones** for RTX 30xx on macOS.
It is intentionally conservative.

## Safety rules

- Test on a disposable machine. Kernel experiments can panic the system.
- No MMIO writes until the boot sequence is understood.
- No firmware uploads until the required blobs and sequencing are confirmed.
- Prefer read-only diagnostics first (PCI config, BAR sizes, registry state).
- Keep a known-good boot path (second GPU / remote access / recovery plan).

## Milestone 1: Inventory (host-side, no kext)

Goal: confirm the exact GPU and its PCI identity.

- Run `make probe` (wraps `tools/probe_rtx30_macos.sh`).
- Record:
  - PCI vendor/device ID
  - subsystem ID
  - BAR addresses/sizes (from system tools / Linux reference)
  - GPU variant (GA102/GA104/GA106)

Output should go into `research/device-notes.md`.

## Milestone 2: IOKit attach (read-only)

Goal: confirm a driver can match and attach to the PCI device.

- Use `driver/` skeleton.
- Match by explicit PCI ID only.
- On `start()`:
  - read PCI config (vendor/device/revision)
  - log BAR metadata
  - do **not** map MMIO as writable
  - do **not** touch GPU registers

Success criteria: system remains stable; logs show expected IDs/BARs.

## Milestone 3: Read-only MMIO mapping (later)

Goal: map a BAR read-only and read a small set of well-understood registers.

This requires:
- confirmed BAR layout from Nouveau/envytools
- a strict allowlist of registers
- no writes, no interrupts, no DMA

## Milestone 4: Off-macOS reference

Before any serious macOS bring-up, reproduce the same device's boot/compute
behavior on Linux using Nouveau/NVK references:
- capture logs/traces
- document register sequences
- identify firmware dependencies

## What "done" means for the base

The base is ready when:
- the repo documents the target device and constraints
- the probe tool works on macOS
- the driver skeleton compiles as a project scaffold (in a proper KDK setup)
- the runtime API boundary is defined as stubs
