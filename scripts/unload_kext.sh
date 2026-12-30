#!/usr/bin/env bash
set -euo pipefail
BUNDLE_ID="com.rtx30metal.driver.RTX30MetalDriver"
sudo kmutil unload -b "$BUNDLE_ID"
echo "Unloaded (requested): $BUNDLE_ID"
