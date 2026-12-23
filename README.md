# WWR Dashboard (C++ / LVGL)

Driver dashboard for the Wrench Wielders Racing 2027 car. It is written in C++17 with LVGL 9.2 for a Raspberry Pi 3 and an 800x480 screen.

![Dashboard](assets/preview.png)

It does three jobs, and the screen never waits for the disk or the network:

- **Display:** logo, a gauge sweep as a self-test, then live RPM, gear, fuel, AFR and temperatures.
- **Log:** every raw CAN frame is saved to `logs/can_<date>_<time>.log` in `candump` format.
- **MQTT (optional):** with `--mqtt`, values are sent as JSON about 10 times a second to `sensor/speeduino_data`.

## Tested status

| Platform | Display | Real CAN | Status |
|---|---|---|---|
| Linux desktop | SDL window | SocketCAN | Simulation and MQTT tested; live CAN not tested |
| Raspberry Pi OS | Framebuffer | SocketCAN | Framebuffer build compiles on Linux; not run on a Pi |
| Buildroot | Framebuffer | SocketCAN | Not tested |
| Windows | SDL window | No | Not tested |
| macOS | SDL window | No | Not tested |

## Program structure

```
.
├── CMakeLists.txt        Build settings; downloads LVGL v9.2.2
├── lv_conf.h             LVGL configuration
├── src/
│   ├── main.cpp          Options, startup, splash, self-test, screen loop
│   ├── data.hpp          CAN IDs and the thread-safe store of latest values
│   ├── io.cpp / io.hpp   CAN, logger, simulator and MQTT threads
│   ├── ui.cpp / ui.hpp   Everything drawn on screen
│   └── logo.c            Generated logo image (do not edit)
├── assets/               Logo and preview picture
├── tools/make_logo.py    Rebuilds logo.c (needs Pillow)
└── deploy/               systemd service for start on boot
```

Data flow:

```
ECU --CAN--> CAN thread --> Store --> main thread --> screen
                 |            |
                 v            +-----> MQTT thread --> broker --> pit laptop
           logger thread --> log file
```

With `--sim`, a simulator thread replaces the CAN thread and nothing is logged.

## Options

| Option | Meaning | Default |
|---|---|---|
| `--sim` | Use fake data | off |
| `--mqtt` | Send values to an MQTT broker | off |
| `--broker HOST` | Broker address | `localhost` |
| `--port N` | Broker port | `1883` |
| `--can IFACE` | CAN interface | `can0` |
| `--log-dir DIR` | Log folder | `logs` |
| `--fb DEVICE` | Framebuffer device | `/dev/fb0` |

## Get the code

```bash
git clone -b cpp-lvgl-beta https://github.com/TETRAWasTaken/WWR_DashBoard_System.git
cd WWR_DashBoard_System
```

This branch must contain the C++ code (merge the pull request first). The first build downloads LVGL, so it needs internet.

## Raspberry Pi OS

Use Raspberry Pi OS Lite, because the dashboard draws straight to the screen without a desktop.

```bash
sudo apt update
sudo apt install git cmake g++ libmosquitto-dev can-utils
cmake -B build
cmake --build build -j2
```

The Pi 3 has no built-in CAN. Add a CAN HAT or MCP2515 module and enable it in `/boot/firmware/config.txt`. This is an example only, so match the crystal frequency and interrupt pin to your board:

```
dtparam=spi=on
dtoverlay=mcp2515-can0,oscillator=8000000,interrupt=25
```

Reboot, then run:

```bash
sudo ip link set can0 up type can bitrate 500000
sudo ./build/dashboard
```

To start on boot, point the service at this folder and enable it:

```bash
sed "s|/home/pi/wwr-dashboard|$PWD|g" deploy/wwr-dashboard.service | sudo tee /etc/systemd/system/wwr-dashboard.service
sudo systemctl daemon-reload
sudo systemctl enable --now wwr-dashboard
```

To hide the console cursor, add `vt.global_cursor_default=0` to the single line in `/boot/firmware/cmdline.txt`.

## Buildroot (fast boot image)

Build on a Linux PC, not on the Pi.

**1. Configure Buildroot**

```bash
git clone https://gitlab.com/buildroot.org/buildroot.git
cd buildroot
make raspberrypi3_64_defconfig
make menuconfig
```

Enable:

- C++ support (`BR2_TOOLCHAIN_BUILDROOT_CXX`)
- `/dev` management with eudev (`BR2_ROOTFS_DEVICE_CREATION_DYNAMIC_EUDEV`), so drivers load automatically
- `mosquitto` (`BR2_PACKAGE_MOSQUITTO`)
- `iproute2` (`BR2_PACKAGE_IPROUTE2`), needed to set the CAN bitrate
- Raspberry Pi DTB overlays (`BR2_PACKAGE_RPI_FIRMWARE_INSTALL_DTB_OVERLAYS`)

**2. Build the system and toolchain**

```bash
make
```

**3. Cross-compile the dashboard**

Run this from the dashboard folder, and set `BR` to your Buildroot folder:

```bash
BR=$HOME/buildroot
cmake -B build-br -DCMAKE_TOOLCHAIN_FILE=$BR/output/host/share/buildroot/toolchainfile.cmake -DBUILD_SHARED_LIBS=OFF
cmake --build build-br -j
```

**4. Add it to the image**

```bash
mkdir -p $BR/overlay/usr/bin $BR/overlay/etc/init.d
cp build-br/dashboard $BR/overlay/usr/bin/
cat > $BR/overlay/etc/init.d/S99dashboard <<'EOF'
#!/bin/sh
case "$1" in
  start)
    ip link set can0 up type can bitrate 500000
    start-stop-daemon -S -b -m -p /run/dashboard.pid -x /usr/bin/dashboard -- --log-dir /root/logs
    ;;
  stop)
    start-stop-daemon -K -p /run/dashboard.pid
    ;;
esac
EOF
chmod +x $BR/overlay/etc/init.d/S99dashboard
```

In `make menuconfig`, set the root filesystem overlay (`BR2_ROOTFS_OVERLAY`) to `$(TOPDIR)/overlay`.

**5. Enable CAN and write the SD card**

Add the two CAN lines from the Raspberry Pi OS section to the `config.txt` template named in `BR2_PACKAGE_RPI_FIRMWARE_CONFIG_FILE`. Then run `make` again and write the image:

```bash
sudo dd if=output/images/sdcard.img of=/dev/sdX bs=4M conv=fsync status=progress
```

**Warning:** replace `/dev/sdX` with your SD card (check with `lsblk`). The wrong device will be erased.

If `can0` is missing, check that the `overlays` folder is on the boot partition and that the `mcp251x` driver is enabled in the kernel.

## Linux desktop

For Debian or Ubuntu:

```bash
sudo apt install git cmake g++ libsdl2-dev libmosquitto-dev
cmake -B build -DWWR_SDL=ON
cmake --build build -j
./build/dashboard --sim
```

To test the CAN path without hardware:

```bash
sudo apt install can-utils
sudo modprobe vcan
sudo ip link add vcan0 type vcan
sudo ip link set vcan0 up
./build/dashboard --can vcan0
```

In a second terminal, `cansend vcan0 102#1F40` shows 8000 RPM for one second.

## Windows

Install [MSYS2](https://www.msys2.org), open the **UCRT64** shell and run:

```bash
pacman -S git mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,SDL2,mosquitto}
cmake -B build -G Ninja
cmake --build build
./build/dashboard.exe --sim
```

## macOS

Install [Homebrew](https://brew.sh) and the Xcode command line tools (`xcode-select --install`), then:

```bash
brew install cmake sdl2 mosquitto
cmake -B build -DWWR_SDL=ON -DCMAKE_PREFIX_PATH="$(brew --prefix)" \
  -DCMAKE_C_FLAGS="-I$(brew --prefix)/include" -DCMAKE_CXX_FLAGS="-I$(brew --prefix)/include"
cmake --build build -j
./build/dashboard --sim
```

## Watching from the pits

Create `pits.conf` on the laptop:

```
listener 1883
allow_anonymous true
```

This lets anyone on the network connect, so use a private team Wi-Fi.

```bash
mosquitto -c pits.conf -v                       # laptop, terminal 1
mosquitto_sub -t sensor/speeduino_data          # laptop, terminal 2
sudo ./build/dashboard --mqtt --broker LAPTOP_IP   # Pi
```

## CAN messages

Bitrate is 500 kbit/s and values are big-endian. IDs are set in `src/data.hpp` and must match the ECU.

| ID | Signal | Bytes | Unit |
|---|---|---|---|
| `0x100` | Throttle | 2 | % |
| `0x101` | Lambda (labelled AFR on screen) | 2 | value x 100 |
| `0x102` | RPM | 2 | rpm |
| `0x103` | Gear | 1 | 0 = neutral |
| `0x104` | Coolant | 2 | °C |
| `0x105` | Exhaust (**placeholder ID**) | 2 | °C |
| `0x106` | Fuel (**placeholder ID**) | 2 | % |

A value that stops arriving turns into dashes, after 1 s (3 s for temperatures and fuel).
