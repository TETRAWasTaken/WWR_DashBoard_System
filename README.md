# WWR Dashboard

A unified driver telemetry application for a Raspberry Pi 3-based vehicle (FY 2025-26 / 2027 car). It combines a **C++17** SocketCAN + `libmosquitto` backend and a **Python (PySide6)** dashboard GUI under a single `wwr-dashboard` launcher, packaged as a `.deb` (with `systemd` service) for Linux/Raspberry Pi and as an installable Python package (`pyproject.toml`) for Windows/WSL and Linux.

## Repository Layout

```text
CMakeLists.txt                     # Top-level CMake + CPack (.deb) packaging
pyproject.toml                     # Unified Python launcher packaging (`wwr-dashboard`)
packaging/linux/
├── wwr-dashboard                  # /usr/bin/wwr-dashboard wrapper script
├── wwr-dashboard.service          # systemd service unit
├── wwr-dashboard.desktop          # Desktop application entry
├── postinst / prerm               # Debian maintainer scripts
src/
├── app.py                         # Unified launcher (starts wwr_backend + PySide6 GUI)
├── shared/
│   └── config.py                  # Shared MQTT config & canonical telemetry schema
├── backend/                       # C++17 ECU acquisition & MQTT publisher (Linux/Pi)
│   ├── CMakeLists.txt
│   ├── include/wwr/               # Config, telemetry, CAN decoder, SocketCAN, MQTT
│   ├── src/
│   └── tests/backend_tests.cpp
└── frontend/                      # Python PySide6 GUI & telemetry consumer
    ├── assets/LOGO.jpeg
    ├── widgets.py
    ├── splash_screen.py
    ├── dashboard.py
    ├── telemetry_client.py
    ├── main.py
    └── requirements.txt
```

## Unified Application Packaging

### 1. Debian / Raspberry Pi `.deb` Package (`apt` + `systemd`)

System build dependencies on Debian / Raspberry Pi OS (or WSL Linux):
`cmake`, `g++`, `pkg-config`, `libmosquitto-dev`

Runtime dependencies declared in the `.deb`:
`python3`, `python3-pyside6.qtwidgets` (Debian 13+/Ubuntu 24.10+; on older Bookworm/Ubuntu 24.04 installs use a Python venv with `pip install PySide6 paho-mqtt`), `python3-paho-mqtt`, `mosquitto`, `libmosquitto1`

```bash
# Build backend + generate wwr-dashboard_<ver>_<arch>.deb
cmake -S . -B build/pkg
cmake --build build/pkg
ctest --test-dir build/pkg --output-on-failure
cpack --config build/pkg/CPackConfig.cmake -G DEB

# Install on Raspberry Pi / Debian / Ubuntu
sudo apt install ./build/pkg/wwr-dashboard_*.deb

# Enable/start systemd service (expects mosquitto + can0 up)
sudo systemctl enable --now wwr-dashboard.service
```

### 2. Unified Python Launcher (Linux & Windows + WSL)

Install the unified launcher into your Python environment:

```bash
pip install --no-build-isolation -e .
```

Run the packaged application:

```bash
# Launch both wwr_backend (auto-detected or via WSL on Windows) and PySide6 GUI
wwr-dashboard

# Example: Windows GUI + WSL vcan0 backend on custom port
wwr-dashboard --wsl --can-interface vcan0 --mqtt-port 11883

# Frontend-only (e.g. connecting to a remote Raspberry Pi running Mosquitto)
wwr-dashboard --frontend-only --mqtt-broker 192.168.1.50
```

You can also invoke it without installing via `python -m src.app`.

### Environment Variables

- `CAN_INTERFACE` (default: `can0`)
- `CAN_COMMAND_INTERVAL_SEC` (default: `0`, disabled; set e.g. `5` to enable periodic `0x200` diagnostic frames)
- `WWR_BACKEND_BIN` (optional explicit path to `wwr_backend`)
- `MQTT_BROKER` (default: `localhost`)
- `MQTT_PORT` (default: `1883`)
- `MQTT_TOPIC` (default: `sensor/speeduino_data`)
- `MQTT_USERNAME` / `MQTT_PASSWORD` (optional)
- `AMBIENT_TEMP_C` (default: `20.0`)
- `BAROMETRIC_PRESSURE_PA` (default: `101325.0`)
