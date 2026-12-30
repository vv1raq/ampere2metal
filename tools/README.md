# Tools

Small helper scripts for safe, read-only discovery.

## probe_rtx30_macos.sh

Inventories NVIDIA/RTX display PCI entries on macOS using `system_profiler` and
`ioreg`. Read-only; does not modify the system.

```sh
./tools/probe_rtx30_macos.sh
# or
make probe
```

Use the output to confirm the exact PCI device ID before touching driver match
tables.
