# Research Notes

## Initial references to study

- Nouveau (Linux open NVIDIA driver)
- envytools / nvidia-mmio documentation
- Mesa NVK (for GA10x/NVIDIA compiler/driver knowledge)
- Linux DRM/KMS NVIDIA UAPI behavior (for sequencing reference only)

## Target device (initial)

- NVIDIA GeForce RTX 3060
- NVIDIA PCI vendor: `0x10de`
- RTX 3060 device IDs vary by variant (common examples include GA106 IDs such as `0x2504`; must be confirmed per card)

## First safe experiments

1. Read-only PCI ID/BAR discovery in a controlled environment.
2. Compare against Linux lspci/sysfs values.
3. No MMIO writes until boot sequence is understood.

## Constraints

- No Vulkan translation layer.
- macOS-first target.
- Must avoid destabilizing the host system during early bring-up.
