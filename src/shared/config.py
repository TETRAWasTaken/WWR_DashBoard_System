"""Shared configuration and canonical telemetry schema.

This module intentionally has zero third-party dependencies (no PySide6,
python-can, or paho-mqtt) so frontend and backend processes stay decoupled
and can be deployed or tested independently.
"""

from dataclasses import dataclass, field
import os
from typing import Any, Dict, Optional


MAX_RPM = 9000
REDLINE_RPM = 7500
SHIFT_RPM = 8000
MAX_FUEL = 100
LOW_FUEL_THRESHOLD = 20

GEAR_LABELS: Dict[int, str] = {
    0: "N",
    1: "1",
    2: "2",
    3: "3",
    4: "4",
    5: "5",
}

DEFAULT_TELEMETRY: Dict[str, Any] = {
    "throttle": 0,       # 0-100 %
    "lambda": 0.0,       # 0.80-1.20 AFR
    "rpm": 0,            # 0-9000 RPM
    "gear": 0,           # 0 (Neutral) to 5
    "coolant": 0,        # °C
    "exhaust_temp": 0,   # °C
    "fuel": MAX_FUEL,    # 0-100 %
    "oil_level": 0,      # 0-100 %
}


@dataclass(frozen=True)
class MQTTConfig:
    """MQTT broker connection settings shared by publisher and subscriber."""

    broker: str = field(default_factory=lambda: os.getenv("MQTT_BROKER", "localhost"))
    port: int = field(default_factory=lambda: int(os.getenv("MQTT_PORT", "1883")))
    topic: str = field(default_factory=lambda: os.getenv("MQTT_TOPIC", "sensor/speeduino_data"))
    username: Optional[str] = field(default_factory=lambda: os.getenv("MQTT_USERNAME") or None)
    password: Optional[str] = field(default_factory=lambda: os.getenv("MQTT_PASSWORD") or None)
