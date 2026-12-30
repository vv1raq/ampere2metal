# Porting NVIDIA's open kernel modules (615.78.08) to macOS

GSP boot lives in the OS-agnostic core (`src/nvidia`). macOS has to supply the
functions that core imports.

    port/build_rm.sh    # fetch and build the core (Linux)
    port/surface.sh     # type-check the XNU layer, regenerate MISSING.txt

Done: memory, strings, time, locks, semaphores, PCI config, physical mappings,
GSP firmware loading. See `MISSING.txt` for everything else.

Not done, so nothing boots yet:
- remaining symbols (nv_*, os_*, libspdm, nvlink, nvswitch);
- Mach-O build of the core with Apple clang (only the Linux ELF build was made);
- the kext glue that fills `nv_state_t` and calls the RM init entry points;
- interrupts and DMA mapping.

`port/check/` holds hand-written stand-ins for XNU headers. Passing them proves
agreement with NVIDIA's prototypes, not that the code builds with a real KDK.
The NVIDIA sources (MIT/GPLv2) and firmware are not stored in this repository.
