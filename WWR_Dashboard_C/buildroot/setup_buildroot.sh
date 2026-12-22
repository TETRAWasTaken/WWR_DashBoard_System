#!/usr/bin/env bash
set -euo pipefail

# Build a custom ~3-5s bootable Buildroot image (sdcard.img) for Raspberry Pi 3B+
# Run inside Linux or WSL2 (do NOT run from Windows PowerShell directly).

BR2_EXT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILDROOT_VER="${BUILDROOT_VER:-2024.11}"
WORK_DIR="${WORK_DIR:-$HOME/buildroot-wwr}"
BR2_SRC="${WORK_DIR}/buildroot-${BUILDROOT_VER}"
OUT_DIR="${WORK_DIR}/output-rpi3bp"

echo "==> Buildroot external tree: ${BR2_EXT_DIR}"
echo "==> Build workspace:       ${WORK_DIR}"

mkdir -p "${WORK_DIR}"

if [ ! -d "${BR2_SRC}" ]; then
    echo "==> Downloading Buildroot ${BUILDROOT_VER}..."
    TARBALL="buildroot-${BUILDROOT_VER}.tar.xz"
    wget -O "${WORK_DIR}/${TARBALL}" "https://buildroot.org/downloads/${TARBALL}"
    tar -xf "${WORK_DIR}/${TARBALL}" -C "${WORK_DIR}"
    rm -f "${WORK_DIR}/${TARBALL}"
fi

echo "==> Configuring Buildroot for Raspberry Pi 3B+ (64-bit)..."
make -C "${BR2_SRC}" O="${OUT_DIR}" BR2_EXTERNAL="${BR2_EXT_DIR}" raspberrypi3_64_defconfig

echo "==> Applying WWR Dashboard + KMS/DRM + read-only rootfs fragment..."
"${BR2_SRC}/support/kconfig/merge_config.sh" -m -O "${OUT_DIR}" \
    "${OUT_DIR}/.config" \
    "${BR2_EXT_DIR}/configs/wwr_rpi3bp.fragment"

make -C "${BR2_SRC}" O="${OUT_DIR}" BR2_EXTERNAL="${BR2_EXT_DIR}" olddefconfig

echo "==> Building sdcard.img (first build downloads & compiles toolchain, ~20-45 min)..."
make -C "${BR2_SRC}" O="${OUT_DIR}" BR2_EXTERNAL="${BR2_EXT_DIR}" -j"$(nproc)"

echo ""
echo "========================================================================="
echo " Build complete!"
echo " Image: ${OUT_DIR}/images/sdcard.img"
echo " Flash to microSD using Raspberry Pi Imager (Custom Image) or BalenaEtcher"
echo " or on Linux: sudo dd if=${OUT_DIR}/images/sdcard.img of=/dev/sdX bs=4M status=progress conv=fsync"
echo "========================================================================="
