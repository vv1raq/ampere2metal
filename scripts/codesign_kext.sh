#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUNDLE="${1:-$ROOT/build/RTX30MetalDriver.kext}"
IDENTITY="${KEXT_CODESIGN_IDENTITY:--}" # ad-hoc by default (local testing only)

if [ ! -d "$BUNDLE" ]; then
  echo "error: bundle not found: $BUNDLE" >&2
  exit 1
fi

echo "Signing $BUNDLE with identity: $IDENTITY"
codesign --force --deep --options runtime --timestamp=none --sign "$IDENTITY" "$BUNDLE"
codesign --verify --verbose=2 "$BUNDLE"
echo "OK"
