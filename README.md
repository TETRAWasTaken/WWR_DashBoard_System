# WWR Dashboard (C11 + SDL2)

Formula Student digital dashboard written in C11 and SDL2 for a Raspberry Pi (3A / 3A+ / 3B+). It reads ECU data over SocketCAN (`can0`) or MQTT (`sensor/speeduino_data`) and draws an 800×480 instrument cluster straight to the display via Linux KMS/DRM, without X11 or Wayland.

## Project Layout

```text
CMakeLists.txt                       # Top-level CMake + CTest + CPack (.deb) build
Makefile                             # Direct GCC build for Linux / Raspberry Pi
README.md
buildroot/                           # Buildroot external tree for Raspberry Pi 3B+
├── setup_buildroot.sh               # Builds a bootable sdcard.img
├── configs/wwr_rpi3bp.fragment      # Mesa VC4 + SDL2 KMSDRM + read-only rootfs
├── package/wwr-dashboard/           # Buildroot CMake package rules
└── board/wwr-rpi3bp/                # Boot init script (S99dashboard), post-build & post-image
packaging/
└── linux/
    ├── fs-dashboard.service         # systemd KMS/DRM service on tty1
    ├── pi-can-comm.service          # systemd CAN-to-MQTT bridge service
    ├── setup_pi.sh                  # Install and enable script for Raspberry Pi OS Lite
    ├── wwr-dashboard.desktop        # Desktop entry
    └── postinst / prerm             # Debian package scripts
src/
├── shared/
│   └── config.h                     # RPM limits, fuel threshold, and MQTT defaults
├── backend/                         # CAN decoding, SocketCAN, and MQTT publisher
│   ├── CMakeLists.txt
│   ├── include/wwr/                 # can_bus.h, mqtt_client.h, telemetry.h
│   ├── src/                         # can_bus.c, mqtt_client.c, telemetry.c, can_comm_main.c
│   └── tests/backend_tests.c        # CAN decoding, calibration, and JSON tests
└── frontend/                        # SDL2 cluster UI and telemetry consumer
    ├── CMakeLists.txt
    ├── assets/LOGO.png              # Splash and header logo
    ├── include/wwr/                 # cluster_widgets.h, dashboard.h, gfx.h, splash.h
    ├── src/                         # main.c, splash.c, dashboard.c, cluster_widgets.c, gfx.c
    └── tests/dashboard_tests.c      # Headless offscreen render and randomized CAN/MQTT tests
```

---

## Booting on Raspberry Pi with Buildroot (No Raspberry Pi OS)

This builds a small (~60–80 MB) Linux image for the Raspberry Pi 3B+ (64-bit) with only the kernel, Mesa VC4, SDL2, SocketCAN, and the dashboard. The root filesystem is read-only so cutting power with the car's master kill switch won't corrupt the SD card.

Buildroot has to run on Linux with a case-sensitive `ext4` filesystem:
- On **Windows**, use **WSL2 (Ubuntu/Debian)**.
- On **macOS**, use a Linux container or VM (**Docker**, **Lima**, or **UTM**).

### 1. Set Up the Linux Environment

**Windows (WSL2):**
Open PowerShell as Administrator and install Ubuntu:
```powershell
wsl --install -d Ubuntu
```
Restart if asked, open **Ubuntu**, clear Windows spaces out of `PATH`, and install Buildroot's build dependencies:
```bash
export PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"
sudo apt-get update
sudo apt-get install -y \
    build-essential git wget cpio unzip rsync bc \
    libncurses-dev python3 file bzip2 xz-utils
```

**macOS (Docker Desktop / OrbStack):**
Create a Docker volume for an `ext4` workspace and start Ubuntu inside it:
```bash
cd WWR_DashBoard_System_Fork
docker volume create buildroot-wwr
docker run --rm -it \
    -v "$(pwd)":/src:ro \
    -v "$HOME/Desktop":/out \
    -v buildroot-wwr:/root/buildroot-wwr \
    ubuntu:24.04 bash
```
Inside the container, install the dependencies, run the build, and copy `sdcard.img` out to your Desktop:
```bash
apt-get update && apt-get install -y \
    build-essential git wget cpio unzip rsync bc \
    libncurses-dev python3 file bzip2 xz-utils
FORCE_UNSAFE_CONFIGURE=1 /src/buildroot/setup_buildroot.sh
cp /root/buildroot-wwr/output-rpi3bp/images/sdcard.img /out/
```

### 2. Check Hardware Settings (Optional)
- **CAN HAT crystal & interrupt pin** (`buildroot/board/wwr-rpi3bp/post-build.sh`):
  ```ini
  dtoverlay=vc4-kms-v3d
  gpu_mem=64
  dtparam=spi=on
  dtoverlay=mcp2515-can0,oscillator=16000000,interrupt=25
  ```
  Change `oscillator` (e.g. `8000000`) or `interrupt` if your CAN board uses different hardware values.
- **Startup mode** (`buildroot/board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard`):
  Starts `fs_dashboard --fullscreen --can can0` at `500000` bps by default. Swap `--can can0` for `--demo` to test without an ECU.

### 3. Build and Flash `sdcard.img` (WSL2 / Linux)
```bash
cd /mnt/c/Users/<YOUR_USER>/OneDrive/Desktop/VsCode/Fork/WWR_DashBoard_System_Fork/buildroot
sed -i 's/\r$//' setup_buildroot.sh board/wwr-rpi3bp/*.sh board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard
chmod +x setup_buildroot.sh board/wwr-rpi3bp/post-build.sh board/wwr-rpi3bp/post-image.sh
./setup_buildroot.sh
```
The first run downloads and builds the toolchain, kernel, and SDL2 (~20–45 minutes). When it finishes, flash `~/buildroot-wwr/output-rpi3bp/images/sdcard.img` to a microSD card using **Raspberry Pi Imager** (`Use custom`) or `dd`, plug it into the Pi 3B+, and power on.

---

## Booting on Raspberry Pi OS Lite

### Setup Script (`systemd` on `tty1`)
1. Copy the repo to the Pi (for example `/home/pi/WWR_DashBoard_System_Fork`).
2. Add the display and CAN overlays to `/boot/firmware/config.txt`:
   ```ini
   dtoverlay=vc4-kms-v3d
   gpu_mem=64
   dtparam=spi=on
   dtoverlay=mcp2515-can0,oscillator=16000000,interrupt=25
   ```
3. Bring `can0` up at boot in `/etc/network/interfaces.d/can0`:
   ```text
   auto can0
   iface can0 inet manual
       pre-up /sbin/ip link set can0 type can bitrate 500000
       up /sbin/ifconfig can0 up
       down /sbin/ifconfig can0 down
   ```
4. Build and install the boot service:
   ```bash
   cd ~/WWR_DashBoard_System_Fork
   chmod +x packaging/linux/setup_pi.sh
   ./packaging/linux/setup_pi.sh
   sudo reboot
   ```
   *(If you are on Raspberry Pi OS Desktop instead of Lite, switch to console boot first with `sudo systemctl set-default multi-user.target`.)*

### Building a `.deb` Package (`CMake + CPack`)
```bash
cmake -S . -B build/pkg
cmake --build build/pkg
ctest --test-dir build/pkg --output-on-failure
cpack --config build/pkg/CPackConfig.cmake -G DEB
sudo apt install ./build/pkg/wwr-dashboard_*.deb
```

---

## CAN Bus & MQTT Reference

### SocketCAN Frames (`500 kbps`, Standard 11-bit IDs)

| CAN ID | Signal | DLC | Format | Range / Notes |
| :--- | :--- | :--- | :--- | :--- |
| `0x100` | Throttle | 2 | `uint16` big-endian | `0–100 %` |
| `0x101` | Lambda / AFR | 2 | `uint16` big-endian | Divided by `100` (`98` → `0.98`) |
| `0x102` | Engine RPM | 2 | `uint16` big-endian | `0–9000 RPM` (`7500` redline, `8000` shift flash) |
| `0x103` | Gear | 1 | `uint8` | `0 = N`, `1–5` |
| `0x104` | Coolant Temp | 2 | `int16` big-endian | Signed °C |
| `0x105` | Exhaust Temp | 2 | `int16` big-endian | Signed °C |
| `0x200` | ECU Command | ≥1 | `uint8` | Diagnostic/command byte |

### CLI Options & Environment Variables

```text
fs_dashboard [--demo | --can [iface] | --mqtt [host] | --udp [port]] [--no-splash] [--fullscreen] [--logo <path>]
pi_can_comm  [--iface <if>] [--mqtt-host <host>] [--mqtt-port <port>] [--mqtt-topic <topic>] [--cmd-interval <sec>] [--no-mqtt]
```

Environment variables: `CAN_INTERFACE` (`can0`), `CAN_COMMAND_INTERVAL_SEC` (`0`), `MQTT_BROKER` (`localhost`), `MQTT_PORT` (`1883`), `MQTT_TOPIC` (`sensor/speeduino_data`), `MQTT_USERNAME`, `MQTT_PASSWORD`, `AMBIENT_TEMP_C` (`20.0`), `BAROMETRIC_PRESSURE_PA` (`101325.0`).

---

## Building & Testing Locally

### Windows (MSYS2 UCRT64)
```powershell
# pacman -S mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_ttf mingw-w64-ucrt-x86_64-SDL2_image
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe
cmake --build build
ctest --test-dir build --output-on-failure
.\build\fs_dashboard.exe --demo
```

### macOS (Homebrew)
```bash
xcode-select --install 2>/dev/null || true
brew install cmake ninja pkg-config sdl2 sdl2_ttf sdl2_image
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/fs_dashboard --demo
```

### Linux (Debian / Ubuntu)
```bash
sudo apt-get install -y build-essential cmake ninja-build pkg-config \
    libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev fonts-dejavu-core
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
./build/fs_dashboard --demo
```
