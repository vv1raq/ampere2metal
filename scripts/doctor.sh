#!/usr/bin/env bash
set -euo pipefail

echo "== RTX30MetalExperiment doctor =="
echo "macOS: $(sw_vers -productVersion 2>/dev/null || true) ($(uname -m))"
echo "clang: $(clang++ --version 2>/dev/null | head -1 || true)"
echo "codesign: $(command -v codesign || echo missing)"
echo "kmutil: $(command -v kmutil || echo missing)"
echo "kextutil: $(command -v kextutil || echo missing)"

KDK=$(ls -d /Library/Developer/KDKs/*.kdk 2>/dev/null | tail -1 || true)
if [ -n "${KDK}" ]; then
  echo "KDK: ${KDK}"
  echo "Kernel headers: ${KDK}/System/Library/Frameworks/Kernel.framework/Headers"
else
  echo "KDK: NOT FOUND (install matching KDK from Apple Developer)"
fi

echo
echo "== NVIDIA GPUs (system_profiler, read-only) =="
system_profiler SPDisplaysDataType 2>/dev/null | egrep "Chipset Model|Vendor|Device ID|VRAM|Bus|Metal Support" || true

echo
echo "== Safety =="
echo "- Do NOT load on active display GPU / non-disposable machine."
echo "- Keep IOPCIMatch disabled (0x00000000) until you confirm target device."
