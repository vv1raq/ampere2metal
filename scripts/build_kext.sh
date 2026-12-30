#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

KDK="${KDK:-$(ls -d /Library/Developer/KDKs/*.kdk 2>/dev/null | tail -1 || true)}"
if [ -z "${KDK}" ]; then
  echo "error: KDK not found. Install matching KDK and/or set KDK=/path/to/KDK" >&2
  exit 1
fi

make kext KDK="${KDK}"
echo
echo "Bundle: build/RTX30MetalDriver.kext"
