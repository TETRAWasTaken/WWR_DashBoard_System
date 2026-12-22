#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
INSTALL_DIR="/opt/fs-dashboard"

echo "==> Installing build tools and SDL2 dependencies..."
sudo apt-get update
sudo apt-get install -y \
    build-essential \
    pkg-config \
    libsdl2-dev \
    libsdl2-ttf-dev \
    libsdl2-image-dev \
    fonts-dejavu-core \
    can-utils

echo "==> Building fs_dashboard and pi_can_comm in ${PROJECT_DIR}..."
make -C "${PROJECT_DIR}" clean
make -C "${PROJECT_DIR}" -j"$(nproc)"

echo "==> Installing to ${INSTALL_DIR}..."
sudo mkdir -p "${INSTALL_DIR}"
sudo cp "${PROJECT_DIR}/fs_dashboard" "${INSTALL_DIR}/fs_dashboard"
sudo cp "${PROJECT_DIR}/pi_can_comm" "${INSTALL_DIR}/pi_can_comm"
sudo chmod +x "${INSTALL_DIR}/fs_dashboard" "${INSTALL_DIR}/pi_can_comm"

if [ -f "${PROJECT_DIR}/src/frontend/assets/LOGO.png" ]; then
    sudo cp "${PROJECT_DIR}/src/frontend/assets/LOGO.png" "${INSTALL_DIR}/LOGO.png"
elif [ -f "${PROJECT_DIR}/src/frontend/assets/LOGO.jpeg" ]; then
    sudo cp "${PROJECT_DIR}/src/frontend/assets/LOGO.jpeg" "${INSTALL_DIR}/LOGO.jpeg"
fi

echo "==> Installing systemd service (direct SocketCAN mode on tty1)..."
sudo cp "${SCRIPT_DIR}/fs-dashboard.service" /etc/systemd/system/fs-dashboard.service
sudo cp "${SCRIPT_DIR}/pi-can-comm.service" /etc/systemd/system/pi-can-comm.service
sudo systemctl daemon-reload
sudo systemctl disable getty@tty1.service || true
sudo systemctl enable fs-dashboard.service

echo "==> Optional fast-boot optimizations..."
sudo systemctl disable NetworkManager-wait-online.service 2>/dev/null || true
sudo systemctl disable systemd-networkd-wait-online.service 2>/dev/null || true

echo ""
echo "Done! Make sure can0 is configured at boot (see README.md), then reboot:"
echo "  sudo reboot"
echo "Or start immediately:"
echo "  sudo systemctl start fs-dashboard"
