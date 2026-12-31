#!/usr/bin/env bash
# Type-checks the XNU layer against NVIDIA's headers and lists what is still missing.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OGKM="${OGKM:-$ROOT/build/open-gpu-kernel-modules}"
OUT="$ROOT/build/port"
rm -rf "$OUT"
mkdir -p "$OUT"
FLAGS=(-std=c++17 -Wall -Wextra -Wno-unused-parameter -c -DNVRM -DNV_VERSION_STRING='"615.78.08"'
       -I"$ROOT/port/check" -I"$ROOT/port" -I"$OGKM/kernel-open/common/inc"
       -I"$OGKM/src/common/sdk/nvidia/inc" -I"$OGKM/src/common/inc")
for f in nv_os_xnu nv_os_sync_xnu nv_os_absent_xnu nv_firmware_xnu; do
    g++ "${FLAGS[@]}" "$ROOT/port/$f.cpp" -o "$OUT/$f.o"
done
nm -u "$OGKM/src/nvidia/_out/Linux_x86_64/nv-kernel.o" | awk '{print $2}' |
    grep -v '^__x86_indirect' | LC_ALL=C sort > "$OUT/required.txt"
nm --defined-only -g "$OUT"/*.o | awk 'NF==3{print $3}' | LC_ALL=C sort > "$OUT/defined.txt"
LC_ALL=C comm -23 "$OUT/required.txt" "$OUT/defined.txt" > "$ROOT/port/MISSING.txt"
echo "required: $(wc -l < "$OUT/required.txt")"
echo "provided: $(LC_ALL=C comm -12 "$OUT/required.txt" "$OUT/defined.txt" | wc -l)"
echo "missing:  $(wc -l < "$ROOT/port/MISSING.txt")"
