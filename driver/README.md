# RTX30MetalDriver 0.5.0

| Feature | Default | boot-arg `rtx30_write=1` |
|---|---|---|
| Chip ID, VRAM size, PTIMER, VBIOS | yes | yes |
| MMIO read | allowlist | any aligned BAR0 offset |
| MMIO write | no | yes, unfiltered |
| VRAM alloc / read / write (PRAMIN) | no | yes |
| DMA system memory buffers | no | yes |

Initialisation waits for the card's own firmware (GFW) before using VRAM.
The heap skips the first 256 MiB and last 512 MiB of VRAM (a chosen safety
margin, not a documented boundary).

Not implemented: GPU page tables, interrupts, GSP firmware, channels, compute,
Metal.

Status: `make test` covers the portable core on an emulated BAR0. The IOKit
layer has **not** been built against a KDK or run on hardware.

Use only a disposable machine and a GPU that drives no display.

    make test
    make kext DEVICE_ID=0x250410de
    make ctl
    sudo ./build/rtx30_ctl chip
    sudo ./build/rtx30_ctl vram-test
    sudo ./build/rtx30_ctl dma-test
    sudo ./build/rtx30_ctl write <offset> <value>
