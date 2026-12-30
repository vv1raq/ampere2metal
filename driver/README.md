# RTX30MetalDriver 0.4.0: read-only bring-up

Does: PCI attach, BAR0 mapping, GA10x identification, VRAM size, PTIMER, VBIOS
dump from PROM, administrator-only user client.

Does not: write MMIO or PCI config, load firmware (GSP), use DMA or interrupts,
submit commands, or provide Metal acceleration.

Status: portable core is unit-tested (`make test`). The IOKit layer has **not**
been compiled against a real KDK or run on hardware.

    make test
    make kext DEVICE_ID=0x250410de   # your card's device ID + vendor 10de
    make ctl
    sudo ./build/rtx30_ctl chip
    sudo ./build/rtx30_ctl vbios gpu.rom

If PROM is unreadable, the driver reports no VBIOS: disabling the ROM shadow
needs a config write, which this stage does not do.
