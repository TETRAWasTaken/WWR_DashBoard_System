# WWR_Dashboard_C — Formula Student Digital Telemetry Cluster

Pure **C11 + SDL2** motorsport instrument cluster for **Raspberry Pi (3A / 3A+ / 3B+)**, engineered for direct hardware boot via Linux **KMS/DRM** (no X11 or Wayland desktop) with native **SocketCAN** (`can0`) and **MQTT** (`sensor/speeduino_data`) telemetry.

Ported from the Wrench Wielders Racing (`WWR_DashBoard_System`) architecture and separated cleanly into `frontend`, `backend`, and `shared` layers.

---

## Key Features

- **Curved Sweeping Tachometer (`0–9000 RPM`):** 18 pre-rendered anti-aliased segments (`500 RPM` each) along a bottom-horizontal-to-right-vertical curve with slanted `0–9` ticks, redline zone (`>= 7500 RPM`), and full-screen shift-now flash (`>= 8000 RPM`).
- **High-Contrast Tabular Bold Digits:** GPU-cached TrueType digits with fixed-width numeric cells so RPM, Gear (`N`, `1–5`), Exhaust °C, and Coolant °C never jitter horizontally.
- **Thermal & Fuel/AFR Monitoring:**
  - Top-left **Fuel %** bar with `20%` low-fuel warning alert and **AFR / Lambda** (`0.80–1.20`) bar.
  - Left-side **EXHAUST °C** (`>= 850°C` hot alert) and **COOLANT °C** (`>= 105°C` hot alert) cards with thermal gradient bars.
- **Zero-Desktop Direct Boot:** Supports both a custom **Buildroot** read-only Linux image (~3–5 s boot, kill-switch safe) and **Raspberry Pi OS Lite** (`systemd`).
- **Decoupled Backend & Headless Test Suite:** Includes standalone `pi_can_comm` CAN-to-MQTT bridge, non-compounding environmental calibration, and an automated `SDL_VIDEODRIVER=dummy` offscreen + randomized CAN/MQTT test suite.

---

## Repository Structure

```text
WWR_Dashboard_C/
├── CMakeLists.txt                     # Builds fs_dashboard, pi_can_comm, and dashboard_tests
├── Makefile                           # Direct GCC/pkg-config build for Linux / Raspberry Pi
├── LOGO.png                           # Team splash & header logo
├── src/
│   ├── shared/
│   │   └── config.h                   # RPM thresholds, fuel alerts, MQTT defaults
│   ├── frontend/
│   │   ├── main.c                     # SDL2 init, 2.5s splash -> dashboard, 60 FPS loop
│   │   ├── splash.c / .h              # Startup splash screen (logo + #E87424 bar)
│   │   ├── dashboard.c / .h           # Calibration sweep, shift-flash timer, state machine
│   │   ├── cluster_widgets.c / .h     # Curved RPM bar, tabular digits, temp/fuel/AFR HUD
│   │   └── gfx.c / .h                 # Anti-aliased RGBA32 primitives, font & asset loaders
│   └── backend/
│       ├── can_bus.c / .h             # SocketCAN (can0) decoder (0x100-0x105, 0x200)
│       ├── mqtt_client.c / .h         # Zero-dependency MQTT 3.1.1 client & JSON parser
│       ├── telemetry.c / .h           # Unified transport layer (MQTT / CAN / Demo / UDP)
│       └── can_comm_main.c            # Standalone pi_can_comm CAN-to-MQTT daemon
├── tests/
│   └── dashboard_tests.c              # Randomized CAN fuzzing + headless offscreen MQTT test
├── buildroot/                         # Custom Buildroot BR2_EXTERNAL tree for Pi 3B+
│   ├── setup_buildroot.sh             # One-shot image builder (outputs sdcard.img)
│   ├── configs/wwr_rpi3bp.fragment    # Mesa VC4 + SDL2 KMSDRM + read-only rootfs config
│   ├── package/wwr-dashboard/         # Buildroot package definition
│   └── board/wwr-rpi3bp/              # rootfs_overlay (S99dashboard), post-build & post-image
└── pi/                                # Raspberry Pi OS Lite deployment files
    ├── setup_pi.sh
    ├── fs-dashboard.service
    └── pi-can-comm.service
```

---

## Option 1: Custom Buildroot OS Image (Recommended for Car Deployment)

Buildroot compiles a minimal (~60–80 MB) Linux image specifically for the **Raspberry Pi 3B+** (64-bit) with **no Raspberry Pi OS**, **no desktop environment**, and a **read-only root filesystem** so cutting battery power via the car's master kill switch cannot corrupt the SD card.

> **Important:** Buildroot must be run on **Linux** or **Windows WSL2 (Ubuntu/Debian)**—not directly in Windows PowerShell.

### Step 1: Set Up Linux / WSL2 Host Dependencies
If you are on Windows and don't have WSL2 yet, open PowerShell as Administrator:
```powershell
wsl --install -d Ubuntu
```
Restart if prompted, open **Ubuntu**, and install Buildroot's host prerequisites:
```bash
sudo apt-get update
sudo apt-get install -y \
    build-essential git wget cpio unzip rsync bc \
    libncurses-dev python3 file bzip2 xz-utils
```

### Step 2: Review Hardware & Boot Options (Optional)
Before building, check these files if your hardware differs from the defaults:
- **CAN HAT crystal & interrupt pin** in [buildroot/board/wwr-rpi3bp/post-build.sh](buildroot/board/wwr-rpi3bp/post-build.sh):
  ```ini
  dtoverlay=vc4-kms-v3d
  gpu_mem=64
  dtparam=spi=on
  dtoverlay=mcp2515-can0,oscillator=16000000,interrupt=25
  ```
  *(Change `oscillator=8000000` if your MCP2515 board uses an 8 MHz crystal, or `interrupt=<GPIO>` to match your wiring.)*
- **Startup mode & CAN bitrate** in [buildroot/board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard](buildroot/board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard):
  - Default launches `fs_dashboard --fullscreen --can can0` at `500000` bps on `tty1`.
  - To build a bench-demo SD card without an ECU connected, switch `ARGS` to `--fullscreen --demo`.

### Step 3: Build the Bootable SD Card Image (`sdcard.img`)
Run the automated setup script from WSL2/Linux (it clones Buildroot into `~/buildroot-wwr` outside OneDrive/Windows folders, merges `wwr_rpi3bp.fragment` onto `raspberrypi3_64_defconfig`, and builds the full image):

```bash
cd /mnt/c/Users/<YOUR_USER>/OneDrive/Desktop/VsCode/WWR_Dashboard_C/buildroot
sed -i 's/\r$//' setup_buildroot.sh board/wwr-rpi3bp/*.sh board/wwr-rpi3bp/rootfs_overlay/etc/init.d/S99dashboard
chmod +x setup_buildroot.sh board/wwr-rpi3bp/post-build.sh board/wwr-rpi3bp/post-image.sh
./setup_buildroot.sh
```

*(The first build downloads and cross-compiles the toolchain, kernel, Mesa VC4, SDL2, and `WWR_Dashboard_C`—typically 20–45 minutes depending on CPU/internet; incremental rebuilds take seconds.)*

### Step 4: Flash to microSD & Boot
When finished, your bootable image is at:
```text
~/buildroot-wwr/output-rpi3bp/images/sdcard.img
```
- **On Windows:** Copy `sdcard.img` from `\\wsl$\Ubuntu\home\<user>\buildroot-wwr\output-rpi3bp\images\sdcard.img` and flash it using **Raspberry Pi Imager** (`Operating System -> Use custom`) or **BalenaEtcher**.
- **On Linux:**
  ```bash
  sudo dd if=~/buildroot-wwr/output-rpi3bp/images/sdcard.img of=/dev/sdX bs=4M status=progress conv=fsync
  ```
Insert the microSD card into the Raspberry Pi 3B+ and power on—the Pi boots directly into `fs_dashboard` in ~3–5 seconds.

---

## Option 2: Direct Boot on Raspberry Pi OS Lite (3A / 3A+ / 3B+)

If you prefer using **Raspberry Pi OS Lite (Bookworm, 32-bit or 64-bit)**:

1. Copy `WWR_Dashboard_C` to your Pi (e.g., `/home/pi/WWR_Dashboard_C`).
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
4. Build and install the `systemd` auto-boot service:
   ```bash
   cd ~/WWR_Dashboard_C
   chmod +x pi/setup_pi.sh
   ./pi/setup_pi.sh
   sudo reboot
   ```
   *(If you started from Raspberry Pi OS **Desktop**, switch to console boot first: `sudo systemctl set-default multi-user.target`.)*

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

## Local Build & Automated Testing (Windows / Linux)

### Windows (MSYS2 UCRT64)
```powershell
# One-time MSYS2 packages:
# pacman -S mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-SDL2_ttf mingw-w64-ucrt-x86_64-SDL2_image

cd WWR_Dashboard_C
$env:PATH = "C:\msys64\ucrt64\bin;" + $env:PATH
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=C:/msys64/ucrt64/bin/gcc.exe
cmake --build build
ctest --test-dir build --output-on-failure
.\build\fs_dashboard.exe --demo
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

The automated test binary (`dashboard_tests`) runs completely headless (`SDL_VIDEODRIVER=dummy`) and verifies:
1. **250 randomized CAN cycles + fuzzing** across `0x100–0x105` (including negative temperatures, malformed DLCs, and unknown IDs).
2. **Offscreen pixel readback (`SDL_RenderReadPixels`)** across splash screen, calibration sweep, 32 randomized MQTT packets (plus malformed JSON rejection) over a live loopback TCP MQTT 3.1.1 broker, and `>= 8000 RPM` shift-flash rendering.
