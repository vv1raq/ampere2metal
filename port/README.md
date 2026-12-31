# Porting NVIDIA's open kernel modules (615.78.08) to macOS

GSP boot lives in the OS-agnostic core (`src/nvidia`). macOS has to supply the
functions that core imports.

    port/build_rm.sh    # fetch and build the core (Linux)
    port/surface.sh     # type-check the XNU layer, regenerate MISSING.txt
    port/build_macho.py build/open-gpu-kernel-modules build/macho   # needs clang, llvm-ar

Done: memory, strings, time, locks, semaphores, PCI config, physical mappings,
reader/writer locks, wait queues, "feature absent" answers, GSP firmware loading. See `MISSING.txt` for everything else.

Not done, so nothing boots yet:
- remaining symbols (nv_*, os_*, libspdm, nvlink, nvswitch);
- the kext glue that fills `nv_state_t` and calls the RM init entry points;
- interrupts and DMA mapping.

Mach-O: all 1100 core files compile with clang 18 for x86_64-apple-macos11.
Upstream has no macOS branch, so `__APPLE__` is undefined and the Linux/Unix
paths are taken. That proves compilation, not correct behaviour on XNU, and the
archive has not been linked into a kext with Apple's linker.

`port/check/` holds hand-written stand-ins for XNU headers. Passing them proves
agreement with NVIDIA's prototypes, not that the code builds with a real KDK.
The NVIDIA sources (MIT/GPLv2) and firmware are not stored in this repository.
