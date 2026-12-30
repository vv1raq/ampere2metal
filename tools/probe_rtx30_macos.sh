#!/usr/bin/env bash
set -euo pipefail

# Read-only inventory probe for NVIDIA RTX 30xx devices on macOS.
# Does not modify the system. Does not write MMIO.

echo "== NVIDIA PCI display devices (system_profiler) =="
system_profiler SPDisplaysDataType 2>/dev/null || true

echo
echo "== I/O Registry NVIDIA entries (ioreg) =="
# Show PCI devices with NVIDIA vendor 0x10de. Output can be verbose; keep it filtered.
ioreg -lrw0 -c IOPCIDevice | grep -i -E "(nvidia|geforce|rtx|0x10de|model|IOName|vendor-id|device-id|class-code)" || true

echo
echo "== Known RTX 30xx IDs (reference) =="
cat <<'IDS'
Vendor: 0x10de (NVIDIA)
0x2503  GeForce RTX 3060 (GA106)
0x2504  GeForce RTX 3060 Lite (GA106)
0x2487  GeForce RTX 3060 (GA104)
0x2486  GeForce RTX 3060 Ti (GA104)
0x2484  GeForce RTX 3070 (GA104)
0x2482  GeForce RTX 3070 Ti (GA104)
0x2206  GeForce RTX 3080 (GA102)
0x2208  GeForce RTX 3080 Ti (GA102)
0x2204  GeForce RTX 3090 (GA102)
IDS

echo
echo "Note: confirm the exact device ID for your card before using driver match tables."
