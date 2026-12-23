# WWR Dashboard

Driver dashboard for the Wrench Wielders Racing car (2027), written in C++17 with LVGL 9.2 for a Raspberry Pi 3 and an 800x480 screen.

![Dashboard](assets/preview.png)

One program does three jobs, each in its own thread:

1. **Display**: logo, a one-time gauge sweep as a self-test, then live RPM, gear, fuel, AFR and temperatures.
2. **Log**: every raw CAN frame goes to `logs/can_<date>_<time>.log` (`candump` format).
3. **MQTT** (optional, `--mqtt`): values as JSON about 10 times a second on `sensor/speeduino_data`.

The screen never waits for the disk or the network.

## Build and run on the Pi

Use Raspberry Pi OS Lite (no desktop). The first build downloads LVGL, so it needs internet.

```bash
sudo apt install git cmake g++ libmosquitto-dev can-utils
cmake -B build
cmake --build build -j2
sudo ip link set can0 up type can bitrate 500000
sudo ./build/dashboard
```

The Pi 3 has no built-in CAN, so `can0` needs a CAN HAT or MCP2515 module, set up in `/boot/firmware/config.txt` as its maker describes (check the crystal frequency).

Start on boot:

```bash
sudo cp deploy/wwr-dashboard.service /etc/systemd/system/
sudo systemctl enable --now wwr-dashboard
```

To hide the blinking console cursor, add `vt.global_cursor_default=0` to the line in `/boot/firmware/cmdline.txt`.

## Test on Windows with fake data

Install [MSYS2](https://www.msys2.org), open the **UCRT64** shell, then:

```bash
pacman -S git mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,SDL2,mosquitto}
cmake -B build -G Ninja
cmake --build build
./build/dashboard.exe --sim
```

On a Linux desktop: install `libsdl2-dev` and configure with `-DWWR_SDL=ON`.

## Options

| Option | Meaning | Default |
|---|---|---|
| `--sim` | Fake data instead of CAN (nothing is logged) | off |
| `--mqtt` | Send values to an MQTT broker | off |
| `--broker HOST`, `--port N` | Broker address | `localhost`, `1883` |
| `--can IFACE` | CAN interface | `can0` |
| `--log-dir DIR` | Where logs go | `logs` |
| `--fb DEVICE` | Framebuffer | `/dev/fb0` |

## Watching from the pits

Run Mosquitto on the laptop. It only accepts local connections by default, so give it a config file containing:

```
listener 1883
allow_anonymous true
```

This lets anyone on the network connect, so use your own team Wi-Fi.

```bash
mosquitto -c pits.conf -v
mosquitto_sub -t sensor/speeduino_data     # in a second terminal
./build/dashboard --mqtt --broker <laptop IP>   # on the Pi
```

## CAN messages

All values are big-endian. IDs are in `src/data.hpp` and must match the ECU.

| ID | Signal | Bytes | Unit |
|---|---|---|---|
| 0x100 | Throttle | 2 | % |
| 0x101 | Lambda (shown as AFR) | 2 | value x 100 |
| 0x102 | RPM | 2 | rpm |
| 0x103 | Gear | 1 | 0 = neutral |
| 0x104 | Coolant | 2 | °C |
| 0x105 | Exhaust (**placeholder ID**) | 2 | °C |
| 0x106 | Fuel (**placeholder ID**) | 2 | % |

A value that stops arriving turns into dashes (after 1 s, or 3 s for temperatures and fuel) instead of freezing on screen.

## Changing the look

Layout and colours are in `src/ui.cpp`; `TACH_MAX`, `REDLINE_SEG` and `LOW_FUEL` are at the top. After replacing `assets/LOGO.jpeg`, run `python3 tools/make_logo.py`.
