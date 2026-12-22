#!/usr/bin/env bash
set -euo pipefail

TARGET_DIR="$1"
BINARIES_DIR="${BINARIES_DIR:-$(dirname "$TARGET_DIR")/images}"

# Run upstream Raspberry Pi post-build hook if present
if [ -x "board/raspberrypi3-64/post-build.sh" ]; then
    "board/raspberrypi3-64/post-build.sh" "$TARGET_DIR"
elif [ -x "board/raspberrypi/post-build.sh" ]; then
    "board/raspberrypi/post-build.sh" "$TARGET_DIR"
fi

# Ensure S99dashboard is executable
if [ -f "${TARGET_DIR}/etc/init.d/S99dashboard" ]; then
    chmod 0755 "${TARGET_DIR}/etc/init.d/S99dashboard"
fi

# Disable login prompt on tty1 so SDL2 KMS/DRM owns the display cleanly
if [ -f "${TARGET_DIR}/etc/inittab" ]; then
    sed -i '/^tty1::/s/^/# /' "${TARGET_DIR}/etc/inittab"
fi

# Configure Raspberry Pi config.txt for KMS/DRM + MCP2515 SPI CAN + fast boot
CFG_TXT="${BINARIES_DIR}/rpi-firmware/config.txt"
if [ -f "$CFG_TXT" ]; then
    append_if_missing() {
        local line="$1"
        if ! grep -Fq "$line" "$CFG_TXT"; then
            echo "$line" >> "$CFG_TXT"
        fi
    }
    append_if_missing "dtoverlay=vc4-kms-v3d"
    append_if_missing "gpu_mem=64"
    append_if_missing "dtparam=spi=on"
    append_if_missing "dtoverlay=mcp2515-can0,oscillator=16000000,interrupt=25"
    append_if_missing "disable_splash=1"
    append_if_missing "boot_delay=0"
fi

# Quiet kernel console output for clean ~3-5s boot directly to team logo
CMDLINE_TXT="${BINARIES_DIR}/rpi-firmware/cmdline.txt"
if [ -f "$CMDLINE_TXT" ]; then
    for opt in quiet loglevel=3 logo.nologo vt.global_cursor_default=0; do
        if ! grep -qw "$opt" "$CMDLINE_TXT"; then
            sed -i "s/\$/ $opt/" "$CMDLINE_TXT"
        fi
    done
fi
