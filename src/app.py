"""Unified application launcher for the WWR Dashboard (backend + frontend)."""

import argparse
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import threading
import time
from typing import Dict, List, Optional, Sequence

if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

REPO_ROOT = Path(__file__).resolve().parents[1]

BACKEND_ENV_KEYS = (
    "CAN_INTERFACE",
    "MQTT_BROKER",
    "MQTT_PORT",
    "MQTT_TOPIC",
    "MQTT_USERNAME",
    "MQTT_PASSWORD",
    "AMBIENT_TEMP_C",
    "BAROMETRIC_PRESSURE_PA",
)


def windows_path_to_wsl(path: Path) -> str:
    """Convert a Windows drive path (e.g. D:\\foo) to a WSL /mnt/d/foo path."""
    resolved = path.resolve()
    drive = resolved.drive.rstrip(":").lower()
    if not drive:
        return resolved.as_posix()
    tail = resolved.as_posix()[len(resolved.drive):].lstrip("/")
    return f"/mnt/{drive}/{tail}"


def resolve_backend_command(
    backend_bin: Optional[str] = None,
    use_wsl: bool = False,
    env: Optional[Dict[str, str]] = None,
) -> Optional[List[str]]:
    """Locate the C++ backend binary and return the command list to launch it."""
    run_env = env or os.environ
    explicit = backend_bin or run_env.get("WWR_BACKEND_BIN")

    if os.name != "nt":
        candidates: List[Path] = []
        if explicit:
            candidates.append(Path(explicit))
        candidates.append(REPO_ROOT / "build" / "backend" / "wwr_backend")
        which_bin = shutil.which("wwr_backend")
        if which_bin:
            candidates.append(Path(which_bin))
        candidates.append(Path("/usr/bin/wwr_backend"))

        for candidate in candidates:
            if candidate.is_file() and os.access(candidate, os.X_OK):
                return [str(candidate)]
        return None

    # On Windows, run the Linux C++ backend via WSL if available.
    wsl_exe = shutil.which("wsl")
    if wsl_exe is None:
        return None

    if explicit:
        wsl_target = explicit if explicit.startswith("/") else windows_path_to_wsl(Path(explicit))
    else:
        local_wsl_bin = REPO_ROOT / "build" / "backend" / "wwr_backend"
        if not local_wsl_bin.is_file() and not use_wsl:
            return None
        wsl_target = windows_path_to_wsl(local_wsl_bin)

    cmd: List[str] = [wsl_exe, "-e", "env"]
    for key in BACKEND_ENV_KEYS:
        if key in run_env and run_env[key] != "":
            cmd.append(f"{key}={run_env[key]}")
    cmd.append(wsl_target)
    return cmd


def stop_process(proc: Optional[subprocess.Popen], timeout_s: float = 3.0) -> None:
    """Gracefully terminate a managed subprocess."""
    if proc is None or proc.poll() is not None:
        return
    try:
        proc.terminate()
        proc.wait(timeout=timeout_s)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait(timeout=timeout_s)
    except Exception:
        pass


def parse_args(argv: Optional[Sequence[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        prog="wwr-dashboard",
        description="Unified WWR Dashboard launcher (C++ SocketCAN/MQTT backend + PySide6 GUI).",
    )
    mode_group = parser.add_mutually_exclusive_group()
    mode_group.add_argument(
        "--frontend-only",
        "--no-backend",
        action="store_true",
        help="Launch only the PySide6 frontend GUI (e.g. when backend runs on a remote Pi).",
    )
    mode_group.add_argument(
        "--backend-only",
        action="store_true",
        help="Launch only the C++ backend subprocess without starting the GUI.",
    )
    parser.add_argument(
        "--backend-bin",
        help="Path to the wwr_backend executable (overrides WWR_BACKEND_BIN).",
    )
    parser.add_argument(
        "--wsl",
        action="store_true",
        help="On Windows, force launching the Linux backend binary via WSL.",
    )
    parser.add_argument(
        "--require-backend",
        action="store_true",
        help="Abort startup if the backend binary is missing or exits immediately.",
    )
    parser.add_argument("--can-interface", help="Override CAN_INTERFACE (default: can0).")
    parser.add_argument("--mqtt-broker", help="Override MQTT_BROKER (default: localhost).")
    parser.add_argument("--mqtt-port", type=int, help="Override MQTT_PORT (default: 1883).")
    parser.add_argument("--mqtt-topic", help="Override MQTT_TOPIC (default: sensor/speeduino_data).")
    return parser.parse_args(argv)


def apply_env_overrides(args: argparse.Namespace) -> None:
    if args.can_interface:
        os.environ["CAN_INTERFACE"] = args.can_interface
    if args.mqtt_broker:
        os.environ["MQTT_BROKER"] = args.mqtt_broker
    if args.mqtt_port is not None:
        os.environ["MQTT_PORT"] = str(args.mqtt_port)
    if args.mqtt_topic:
        os.environ["MQTT_TOPIC"] = args.mqtt_topic


def _request_qt_quit() -> None:
    """Ask any active Qt application to quit cleanly from any thread."""
    qt_widgets = sys.modules.get("PySide6.QtWidgets")
    qt_core = sys.modules.get("PySide6.QtCore")
    if qt_widgets is not None:
        app = qt_widgets.QApplication.instance()
        if app is not None:
            if qt_core is not None:
                qt_core.QMetaObject.invokeMethod(
                    app, "quit", qt_core.Qt.QueuedConnection
                )
            else:
                app.quit()


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = parse_args(argv)
    apply_env_overrides(args)

    backend_proc: Optional[subprocess.Popen] = None
    shutting_down = threading.Event()
    backend_failure_rc: List[int] = []

    def handle_signal(_signum, _frame) -> None:
        shutting_down.set()
        stop_process(backend_proc)
        _request_qt_quit()

    signal.signal(signal.SIGINT, handle_signal)
    if hasattr(signal, "SIGTERM"):
        signal.signal(signal.SIGTERM, handle_signal)

    if not args.frontend_only:
        backend_cmd = resolve_backend_command(
            backend_bin=args.backend_bin,
            use_wsl=args.wsl,
        )
        if backend_cmd is None:
            msg = "wwr_backend binary not found; starting frontend only."
            if args.require_backend or args.backend_only:
                print(f"ERROR: {msg}", file=sys.stderr)
                return 1
            print(f"WARNING: {msg}")
        else:
            print(f"Starting backend: {' '.join(backend_cmd)}")
            backend_proc = subprocess.Popen(backend_cmd)
            time.sleep(0.25)
            rc = backend_proc.poll()
            if rc is not None:
                msg = f"wwr_backend exited early with code {rc}."
                if args.require_backend or args.backend_only:
                    print(f"ERROR: {msg}", file=sys.stderr)
                    return rc or 1
                print(f"WARNING: {msg} Continuing with frontend only.")
                backend_proc = None

    if args.backend_only:
        if backend_proc is None:
            return 1
        try:
            return backend_proc.wait()
        finally:
            shutting_down.set()
            stop_process(backend_proc)

    if backend_proc is not None and args.require_backend:
        def monitor_backend() -> None:
            rc = backend_proc.wait()
            if shutting_down.is_set():
                return
            if rc == 0:
                shutting_down.set()
                _request_qt_quit()
                return
            print(f"ERROR: wwr_backend exited unexpectedly with code {rc}.", file=sys.stderr)
            backend_failure_rc.append(rc)
            _request_qt_quit()

        threading.Thread(target=monitor_backend, daemon=True).start()

    try:
        from src.frontend.main import main as frontend_main

        gui_rc = frontend_main()
        if backend_failure_rc:
            return backend_failure_rc[0]
        return gui_rc
    finally:
        shutting_down.set()
        stop_process(backend_proc)


if __name__ == "__main__":
    raise SystemExit(main())
