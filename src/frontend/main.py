"""Frontend GUI entry point for the WWR Dashboard."""

from pathlib import Path
import sys
from typing import Optional

# Allow running directly via `python src/frontend/main.py` as well as `python -m src.frontend.main`.
if __package__ in (None, ""):
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from PySide6.QtCore import Qt, QTimer
from PySide6.QtWidgets import QApplication, QMainWindow, QStackedWidget

from src.frontend.dashboard import Dashboard
from src.frontend.splash_screen import SplashScreen
from src.frontend.telemetry_client import TelemetryClient

if sys.stdout is not None and hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(line_buffering=True)
if sys.stderr is not None and hasattr(sys.stderr, "reconfigure"):
    sys.stderr.reconfigure(line_buffering=True)

DEFAULT_LOGO_PATH = Path(__file__).resolve().parent / "assets" / "LOGO.jpeg"


class App(QMainWindow):
    """Main application window managing splash screen, dashboard, and live updates."""

    def __init__(self, logo_path: Path = DEFAULT_LOGO_PATH, enable_mqtt: bool = True):
        super().__init__()
        self.enable_mqtt = enable_mqtt
        self.telemetry_client: Optional[TelemetryClient] = None
        self.telemetry_timer: Optional[QTimer] = None

        try:
            self.setWindowTitle("Wrench Weilders Racing")
            self.setWindowFlag(Qt.FramelessWindowHint)
            self.setGeometry(0, 0, 800, 480)
            self.setFixedSize(800, 480)

            print("Initiating MainStack")
            self.mainStack = QStackedWidget()
            self.setCentralWidget(self.mainStack)

            print("Splash Screen Initiated")
            self.splashScreen = SplashScreen(logo_path)
            self.mainStack.addWidget(self.splashScreen)
            self.mainStack.setCurrentIndex(0)

            self.dashboard = Dashboard(logo_path, auto_calibrate=False)
            self.mainStack.addWidget(self.dashboard)

            QTimer.singleShot(2500, self._switch_to_dashboard)
        except Exception as exc:
            print(f"Error loading dashboard: {exc}")

    def _switch_to_dashboard(self) -> None:
        print("Dashboard Initiated")
        self.mainStack.setCurrentIndex(1)
        self.splashScreen.close()
        print("Running Calibration Animation")
        self.dashboard.calibrateAnimation()
        print("Waiting For Sensory Input...")
        if self.enable_mqtt:
            self._start_telemetry_polling()

    def _start_telemetry_polling(self) -> None:
        self.telemetry_client = TelemetryClient("DashBoard")
        self.telemetry_client.start()
        self.telemetry_timer = QTimer(self)
        self.telemetry_timer.setInterval(50)
        self.telemetry_timer.timeout.connect(self._poll_telemetry)
        self.telemetry_timer.start()

    def _poll_telemetry(self) -> None:
        if self.telemetry_client is None or self.dashboard.is_calibrating:
            return
        latest = self.telemetry_client.get_latest_message()
        if latest is not None:
            self.dashboard.update_telemetry(latest)

    def closeEvent(self, event) -> None:
        if self.telemetry_timer is not None:
            self.telemetry_timer.stop()
        if self.telemetry_client is not None:
            self.telemetry_client.stop()
        super().closeEvent(event)


def main() -> int:
    app = QApplication(sys.argv)
    app.setStyle("Fusion")
    app.setStyleSheet(
        """
        QWidget {
            background-color: black;
            color: #DAF1DE;
        }
        QLabel {
            background-color: transparent;
        }
        """
    )
    window = App(DEFAULT_LOGO_PATH)
    window.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
