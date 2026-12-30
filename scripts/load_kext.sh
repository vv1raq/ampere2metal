#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUNDLE="${1:-$ROOT/build/RTX30MetalDriver.kext}"

if [ ! -d "$BUNDLE" ]; then
  echo "error: bundle not found: $BUNDLE" >&2
  exit 1
fi

echo "SAFETY CHECK"
echo "- This is experimental. Kernel panics are possible."
echo "- Do NOT use on a non-disposable machine."
echo "- Do NOT attach to an active display GPU."
echo "- Confirm IOPCIMatch is set to the intended RTX 30xx device only."
echo
read -r -p "Type LOAD to continue: " ans
if [ "$ans" != "LOAD" ]; then
  echo "aborted"
  exit 1
fi

sudo kmutil load -p "$BUNDLE"
echo "Loaded (requested). Check: kmutil showloaded --list-only | grep RTX30 || true"
