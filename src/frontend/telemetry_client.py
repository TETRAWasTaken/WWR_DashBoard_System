"""Non-blocking MQTT telemetry subscriber for the frontend GUI."""

import json
import math
import queue
from typing import Any, Dict, Optional

import paho.mqtt.client as mqtt

from src.shared.config import MQTTConfig

_NUMERIC_FIELDS = (
    "throttle",
    "lambda",
    "rpm",
    "coolant",
    "exhaust_temp",
    "fuel",
    "oil_level",
)


def sanitize_telemetry_payload(payload: Dict[str, Any]) -> Dict[str, Any]:
    """Keep only well-typed telemetry fields so malformed payloads cannot crash the UI."""
    cleaned: Dict[str, Any] = {}
    for key in _NUMERIC_FIELDS:
        if key in payload:
            val = payload[key]
            if isinstance(val, (int, float)) and not isinstance(val, bool) and math.isfinite(val):
                cleaned[key] = val

    if "gear" in payload:
        gear_val = payload["gear"]
        if (isinstance(gear_val, int) and not isinstance(gear_val, bool)) or isinstance(gear_val, str):
            cleaned["gear"] = gear_val

    return cleaned


class TelemetryClient:
    """Subscribes to backend MQTT telemetry and buffers messages thread-safely."""

    def __init__(self, name: str = "DashBoard", config: Optional[MQTTConfig] = None):
        self.config = config or MQTTConfig()
        self.message_queue: "queue.Queue[Dict[str, Any]]" = queue.Queue()
        self.client = mqtt.Client(
            callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
            client_id=name,
        )
        self._started = False

    def start(self) -> bool:
        """Connect to the MQTT broker and start the non-blocking network thread."""
        self.client.on_connect = self.on_connect
        self.client.on_message = self.on_message
        if hasattr(self.client, "reconnect_delay_set"):
            self.client.reconnect_delay_set(min_delay=1, max_delay=10)
        if self.config.username and self.config.password:
            self.client.username_pw_set(self.config.username, self.config.password)

        try:
            self.client.connect_async(self.config.broker, self.config.port)
        except Exception as exc:
            print(f"Connection failed, Error : {exc}")
            return False

        self.client.loop_start()
        self._started = True
        return True

    def stop(self) -> None:
        """Stop the MQTT network loop and disconnect cleanly."""
        if self._started:
            try:
                self.client.loop_stop()
                self.client.disconnect()
            except Exception:
                pass
            self._started = False

    def on_connect(self, client, userdata, flags, rc, properties) -> None:
        if rc == 0:
            print("Connected to MQTT Broker")
            self.client.subscribe(self.config.topic, qos=1)
            print(f"Subscribed to {self.config.topic}")
        else:
            print(f"Failed to connect, return code {rc}")

    def on_message(self, client, userdata, msg) -> None:
        try:
            payload = json.loads(msg.payload.decode())
            if isinstance(payload, dict):
                self.message_queue.put(sanitize_telemetry_payload(payload))
            else:
                print(f"Warning: Ignoring non-object telemetry payload: {type(payload).__name__}")
        except json.JSONDecodeError:
            print(
                f"Error: Could not decode JSON from message payload: "
                f"{msg.payload.decode(errors='replace')}"
            )
        except Exception as exc:
            print(f"Error processing message: {exc}")

    def get_message(self) -> Optional[Dict[str, Any]]:
        """Pop the oldest buffered telemetry message, or None if empty."""
        try:
            return self.message_queue.get(block=False)
        except queue.Empty:
            return None

    def get_latest_message(self) -> Optional[Dict[str, Any]]:
        """Drain the queue and return only the newest telemetry message."""
        latest = None
        while True:
            msg = self.get_message()
            if msg is None:
                return latest
            latest = msg
