# WWR Dashboard — Pure C11 + SDL2 Formula Student Cluster

A pure **C11 + SDL2** driver telemetry application for a **Raspberry Pi (3A / 3A+ / 3B+)** Formula Student car. It combines a SocketCAN + pure-C MQTT 3.1.1 backend (`pi_can_comm` / `wwr_backend_core`) and an 800×480 KMS/DRM digital instrument cluster (`fs_dashboard`), packaged with CMake + CPack (`.deb` + `systemd`), Buildroot (`sdcard.img`), and automated headless tests.

## Repository Layout

```text
CMakeLists.txt                       # Top-level CMake + CTest + CPack (.deb) packaging
Makefile                             # Direct Linux / Raspberry Pi GCC build
README.md
buildroot/                           # Custom Buildroot BR2_EXTERNAL tree for Pi 3B+
├── setup_buildroot.sh               # One-shot image builder (outputs sdcard.img)
├── configs/wwr_rpi3bp.fragment      # Mesa VC4 + SDL2 KMSDRM + read-only rootfs
├── package/wwr-dashboard/           # Buildroot CMake package definition
└── board/wwr-rpi3bp/                # rootfs_overlay (S99dashboard), post-build & post-image
packaging/
└── linux/
    ├── fs-dashboard.service         # systemd KMS/DRM service on tty1
    ├── pi-can-comm.service          # systemd CAN-to-MQTT bridge service
    ├── setup_pi.sh                  # Raspberry Pi OS Lite install & enable script
    ├── wwr-dashboard.desktop        # Desktop application entry
    └── postinst / prerm             # Debian maintainer scripts
src/
├── shared/
│   └── config.h                     # Shared RPM thresholds, fuel alerts & MQTT defaults
├── backend/                         # ECU acquisition, SocketCAN & MQTT publisher
│   ├── CMakeLists.txt               # Builds wwr_backend_core, pi_can_comm & wwr_backend_tests
│   ├── include/wwr/                 # can_bus.h, mqtt_client.h, telemetry.h
│   ├── src/                         # can_bus.c, mqtt_client.c, telemetry.c, can_comm_main.c
│   └── tests/backend_tests.c        # CAN decoding, calibration & JSON unit tests
└── frontend/                        # SDL2 KMS/DRM GUI & telemetry consumer
    ├── CMakeLists.txt               # Builds wwr_frontend_core, fs_dashboard & dashboard_tests
    ├── assets/LOGO.png              # Team splash & header logo
    ├── include/wwr/                 # cluster_widgets.h, dashboard.h, gfx.h, splash.h
    ├── src/                         # main.c, splash.c, dashboard.c, cluster_widgets.c, gfx.c
    └── tests/dashboard_tests.c      # Headless offscreen pixel & randomized CAN/MQTT test
```

---

## Option 1: Custom Buildroot OS Image (Recommended for Car Deployment)

Buildroot compiles a minimal (~60–80 MB) Linux image specifically for the **Raspberry Pi 3B+** (64-bit) with **no Raspberry Pi OS**, **no desktop environment**, and a **read-only root filesystem** so cutting battery power via the car's master kill switch cannot corrupt the SD card.

> **Important:** Buildroot requires Linux (with a case-sensitive `ext4` filesystem). On **Windows**, run it inside **WSL2 (Ubuntu/Debian)**; on **macOS**, run it inside a Linux container/VM (**Docker**, **Lima**, or **UTM**).

### Step 1: Set Up the Linux Build Environment
- **Windows (WSL2):** Open PowerShell as Administrator and install Ubuntu:
  ```powershell
  wsl --install -d Ubuntu
  ```
  Restart if prompted, open **Ubuntu**, and install Buildroot's host prerequisites (resetting `PATH` so Windows paths with spaces don't break Buildroot):
  ```bash
  export PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
  sudo apt-get update
  sudo apt-get install -y \
      build-essential git wget cpio unzip rsync bc \
      libncurses-dev python3 file bzip2 xz-utils
  ```
- **macOS (via Docker Desktop or OrbStack):**
  Because macOS's default APFS filesystem is case-insensitive, create a Docker volume for the Linux `ext4` build workspace and launch Ubuntu inside it:
  ```bash
  cd WWR_DashBoard_System_Fork
  docker volume create buildroot-wwr
  docker run --rm -it \
      -v "$(pwd)":/src:ro \
      -v "$HOME/Desktop":/out \
      -v buildroot-wwr:/root/buildroot-wwr \
      ubuntu:24.04 bash
  ```
  Inside that container, install prerequisites, run Buildroot, and copy `sdcard.img` to your Mac Desktop:
  ```bash
  apt-get update && apt-get install -y \
      build-essential git wget cpio unzip rsync bc \
      libncurses-dev python3 file bzip2 xz-utils
  FORCE_UNSAFE_CONFIGURE=1 /src/buildroot/setup_buildroot.sh
  cp /root/buildroot-wwr/output-rpi3bp/images/sdcard.img /out/
  ```

### Step 2: Review Hardware & Boot Options (Optional)
- **CAN HAT crystal & interrupt pin** in `buildroot/board/wwr-rpi3bp/post-build.sh`:
  ```ini
  dtoverlay=vc4-kms-v3d
  gpu_mem=64
  dtparam=spi=on
  dtoverlay=mcp2515-can0,oscillator=16000000,interrupt=25
  ```
- **Startup mode & CAN bitrate** in `buildroot/board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard` (`--fullscreen --can can0` by default, or `--fullscreen --demo` for bench testing).

### Step 3: Build & Flash `sdcard.img` (WSL2 / Linux)
```bash
cd /mnt/c/Users/<YOUR_USER>/OneDrive/Desktop/VsCode/Fork/WWR_DashBoard_System_Fork/buildroot
sed -i 's/\r$//' setup_buildroot.sh board/wwr-rpi3bp/*.sh board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard
chmod +x setup_buildroot.sh board/wwr-rpi3bp/post-build.sh board/wwr-rpi3bp/post-image.sh
./setup_buildroot.sh
```
Flash `~/buildroot-wwr/output-rpi3bp/images/sdcard.img` to microSD using **Raspberry Pi Imager** (`Use custom`) or `dd`, insert into the Pi 3B+, and power on (~3–5 s boot).

---

## Option 2: Direct Boot on Raspberry Pi OS Lite / Debian `.deb`

### Method A: One-Shot `setup_pi.sh` (`systemd` on `tty1`)
1. Copy this repository onto your Pi (e.g., `/home/pi/WWR_DashBoard_System_Fork`).
2. Configure display & CAN in `/boot/firmware/config.txt`:
   ```ini
   dtoverlay=vc4-kms-v3d
   gpu_mem=64
   dtparam=spi=on
   dtoverlay=mcp2515-can0,oscillator=16000000,interrupt=25
   ```
3. Bring up `can0` at boot in `/etc/network/interfaces.d/can0`:
   ```text
   auto can0
   iface can0 inet manual
       pre-up /sbin/ip link set can0 type can bitrate 500000
       up /sbin/ifconfig can0 up
       down /sbin/ifconfig can0 down
   ```
4. Build and enable the boot service:
   ```bash
   cd ~/WWR_DashBoard_System_Fork
   chmod +x packaging/linux/setup_pi.sh
   ./packaging/linux/setup_pi.sh
   sudo reboot
   ```

### Method B: Debian `.deb` Package (`CMake + CPack`)
```bash
cmake -S . -B build/pkg
cmake --build build/pkg
ctest --test-dir build/pkg --output-on-failure
cpack --config build/pkg/CPackConfig.cmake -G DEB
sudo apt install ./build/pkg/wwr-dashboard_*.deb
```

---

## CAN Bus & MQTT Telemetry Protocol

### SocketCAN Frame Specification (`500 kbps`, Standard 11-bit IDs)

| CAN ID | Signal | DLC | Payload Encoding | Notes |
| :--- | :--- | :--- | :--- | :--- |
| `0x100` | Throttle | 2 | `uint16` big-endian | `0–100 %` |
| `0x101` | Lambda / AFR | 2 | `uint16` big-endian | Scaled by `100` (`98` → `0.98`) |
| `0x102` | Engine RPM | 2 | `uint16` big-endian | `0–9000 RPM` |
| `0x103` | Gear | 1 | `uint8` | `0 = N`, `1–5` |
| `0x104` | Coolant Temp | 2 | `int16` big-endian | Signed °C (supports sub-zero) |
| `0x105` | Exhaust Temp | 2 | `int16` big-endian | Signed °C |
| `0x200` | ECU Command | ≥1 | `uint8` | Command / diagnostic byte |

### CLI Flags & Environment Variables

```text
fs_dashboard [--demo | --can [iface] | --mqtt [host] | --udp [port]] [--no-splash] [--fullscreen] [--logo <path>]
pi_can_comm  [--iface <if>] [--mqtt-host <host>] [--mqtt-port <port>] [--mqtt-topic <topic>] [--cmd-interval <sec>] [--no-mqtt]
```

Supported environment variables: `CAN_INTERFACE` (`can0`), `CAN_COMMAND_INTERVAL_SEC` (`0`), `MQTT_BROKER` (`localhost`), `MQTT_PORT` (`1883`), `MQTT_TOPIC` (`sensor/speeduino_data`), `MQTT_USERNAME`, `MQTT_PASSWORD`, `AMBIENT_TEMP_C` (`20.0`), `BAROMETRIC_PRESSURE_PA` (`101325.0`).

---

## Local Build & Automated Testing (Windows / macOS / Linux)

### Windows (MSYS2 UCRT64)
```powershell
# pacman -S mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_ttf mingw-w64-ucrt-x86_64-SDL2_image
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe
cmake --build build
ctest --test-dir build --output-on-failure
.\build\fs_dashboard.exe --demo
```

### macOS (Apple Silicon & Intel via Homebrew)
```bash
xcode-select --install 2>/dev/null || true
brew install cmake ninja pkg-config sdl2 sdl2_ttf sdl2_image
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/fs_dashboard --demo
```

### Linux / Debian / Ubuntu
```bash
sudo apt-get install -y build-essential cmake ninja-build pkg-config \
    libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev fonts-dejavu-core
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/fs_dashboard --demo
```
