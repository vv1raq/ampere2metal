#!/usr/bin/env bash
# Fetches the pinned NVIDIA open kernel modules and builds the OS-agnostic core,
# which contains GSP boot. The result is a Linux ELF object: it is used to measure
# the porting surface and cannot be linked into a macOS kext.
set -euo pipefail
TAG=615.78.08
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="${OGKM:-$ROOT/build/open-gpu-kernel-modules}"
[ -d "$DIR" ] || git clone --depth 1 --branch "$TAG" https://github.com/NVIDIA/open-gpu-kernel-modules "$DIR"
make -C "$DIR/src/nvidia" -j"$(getconf _NPROCESSORS_ONLN)"
