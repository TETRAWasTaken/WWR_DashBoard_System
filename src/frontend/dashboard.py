"""Main PySide6 dashboard view (800x480 motorsport digital cluster)."""

from typing import Any, Dict, Optional

from PySide6.QtCore import QTimer
from PySide6.QtGui import QPixmap
from PySide6.QtWidgets import QVBoxLayout, QWidget

from src.frontend.widgets import TrackClusterWidget
from src.shared.config import GEAR_LABELS, LOW_FUEL_THRESHOLD, MAX_FUEL, MAX_RPM


class Dashboard(QWidget):
    """Primary driver telemetry dashboard widget (fixed 800x480)."""

    def __init__(self, logo_path=None, auto_calibrate: bool = False):
        super().__init__()
        self.logo_path = str(logo_path) if logo_path is not None else None
        self.calibration_timer: Optional[QTimer] = None
        self.shift_flash_timer: Optional[QTimer] = None
        self._is_calibrating = False
        self._shift_flash_on = False

        self._rpm: float = 0.0
        self._fuel: float = float(MAX_FUEL)
        self._coolant: Optional[float] = None
        self._exhaust_temp: Optional[float] = None
        self._lambda_val: float = 1.0
        self._gear_display: str = "N"

        self.initUI()
        if auto_calibrate:
            self.calibrateAnimation()

    def initUI(self) -> None:
        self.setFixedSize(800, 480)

        logo_pixmap: Optional[QPixmap] = None
        if self.logo_path:
            loaded = QPixmap(self.logo_path)
            if loaded.isNull():
                print(f"Warning: Logo file not found or unreadable: {self.logo_path}")
            else:
                logo_pixmap = loaded

        layout = QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)

        self.cluster = TrackClusterWidget(logo_pixmap=logo_pixmap, parent=self)
        layout.addWidget(self.cluster)

        self.shift_flash_timer = QTimer(self)
        self.shift_flash_timer.setInterval(120)
        self.shift_flash_timer.timeout.connect(self._toggle_shift_flash)

    @property
    def is_calibrating(self) -> bool:
        return self._is_calibrating

    @property
    def rpm_value(self) -> float:
        return self._rpm

    @property
    def fuel_value(self) -> float:
        return self._fuel

    @property
    def gear_text(self) -> str:
        return self._gear_display

    @property
    def coolant_value(self) -> Optional[float]:
        return self._coolant

    @property
    def exhaust_temp_value(self) -> Optional[float]:
        return self._exhaust_temp

    @property
    def lambda_value(self) -> float:
        return self._lambda_val

    @property
    def status_text(self) -> str:
        if self._is_calibrating:
            return "Status: Calibrating"
        if self._fuel < LOW_FUEL_THRESHOLD:
            return "Status: Low Fuel"
        return "Status: Running"

    def _toggle_shift_flash(self) -> None:
        self._shift_flash_on = not self._shift_flash_on
        self.cluster.set_shift_flash(self._shift_flash_on)

    def _sync_shift_flash_timer(self) -> None:
        if self.shift_flash_timer is None:
            return
        should_flash = not self._is_calibrating and self._rpm >= TrackClusterWidget.REDLINE_RPM
        if should_flash:
            if not self.shift_flash_timer.isActive():
                self._shift_flash_on = True
                self.cluster.set_shift_flash(True)
                self.shift_flash_timer.start()
        else:
            if self.shift_flash_timer.isActive():
                self.shift_flash_timer.stop()
            if self._shift_flash_on:
                self._shift_flash_on = False
                self.cluster.set_shift_flash(False)

    def _push_cluster_state(self) -> None:
        self.cluster.set_state(
            rpm=self._rpm,
            gear=self._gear_display,
            coolant=self._coolant,
            exhaust_temp=self._exhaust_temp,
            fuel=self._fuel,
            lambda_val=self._lambda_val,
            low_fuel=(self._fuel < LOW_FUEL_THRESHOLD),
            is_calibrating=self._is_calibrating,
        )
        self._sync_shift_flash_timer()

    def calibrateAnimation(self) -> None:
        """Run a visual gauge sweep animation on startup."""
        if self.calibration_timer is not None and self.calibration_timer.isActive():
            self.calibration_timer.stop()

        self._is_calibrating = True
        self.calibration_timer = QTimer(self)
        self.calibration_timer.setInterval(20)
        calibration_phase = 0
        calibration_value = 0.0
        gear: Any = "N"
        count = 0

        def update_calibration() -> None:
            nonlocal calibration_phase, calibration_value, gear, count
            if calibration_phase == 0:
                calibration_value += 2.0
                count += 1
                if count % 9 == 0:
                    gear = min(5, int(count // 9))
                self.update_telemetry(
                    {
                        "rpm": round(calibration_value * MAX_RPM / 100.0, 1),
                        "fuel": round(calibration_value, 1),
                        "coolant": round(40.0 + calibration_value * 0.8, 1),
                        "exhaust_temp": round(calibration_value * 9.0, 1),
                        "lambda": round(0.80 + calibration_value * 0.004, 2),
                        "gear": gear,
                    }
                )
                if calibration_value >= 100.0:
                    calibration_phase = 1
            else:
                calibration_value -= 2.0
                count = max(0, count - 1)
                if count % 9 == 0:
                    gear = min(5, int(count // 9))
                self.update_telemetry(
                    {
                        "rpm": round(calibration_value * MAX_RPM / 100.0, 1),
                        "fuel": round(calibration_value, 1),
                        "coolant": round(40.0 + calibration_value * 0.8, 1),
                        "exhaust_temp": round(calibration_value * 9.0, 1),
                        "lambda": round(0.80 + calibration_value * 0.004, 2),
                        "gear": gear,
                    }
                )
                if calibration_value <= 0.0:
                    self._is_calibrating = False
                    self.reset()
                    if self.calibration_timer is not None:
                        self.calibration_timer.stop()

        self.calibration_timer.timeout.connect(update_calibration)
        self.calibration_timer.start()

    def update_telemetry(self, telemetry: Dict[str, Any]) -> None:
        """Update dashboard widgets from a telemetry payload dictionary."""
        if "rpm" in telemetry:
            rpm_raw = telemetry["rpm"]
            if isinstance(rpm_raw, (int, float)) and not isinstance(rpm_raw, bool):
                self._rpm = max(0.0, min(float(MAX_RPM), float(rpm_raw)))
        if "fuel" in telemetry:
            fuel_val = telemetry["fuel"]
            if isinstance(fuel_val, (int, float)) and not isinstance(fuel_val, bool):
                self._fuel = max(0.0, min(float(MAX_FUEL), float(fuel_val)))
        if "coolant" in telemetry:
            coolant_val = telemetry["coolant"]
            if isinstance(coolant_val, (int, float)) and not isinstance(coolant_val, bool):
                self._coolant = float(coolant_val)
        if "exhaust_temp" in telemetry:
            exhaust_val = telemetry["exhaust_temp"]
            if isinstance(exhaust_val, (int, float)) and not isinstance(exhaust_val, bool):
                self._exhaust_temp = float(exhaust_val)
        if "lambda" in telemetry:
            lambda_val = telemetry["lambda"]
            if isinstance(lambda_val, (int, float)) and not isinstance(lambda_val, bool):
                self._lambda_val = float(lambda_val)
        if "gear" in telemetry and telemetry["gear"] is not None:
            gear_raw = telemetry["gear"]
            self._gear_display = GEAR_LABELS.get(gear_raw, str(gear_raw))

        self._push_cluster_state()

    def reset(self) -> None:
        """Reset displayed telemetry to post-calibration idle defaults."""
        self._rpm = 0.0
        self._fuel = float(MAX_FUEL)
        self._coolant = None
        self._exhaust_temp = None
        self._lambda_val = 1.0
        self._gear_display = "N"
        self._push_cluster_state()
