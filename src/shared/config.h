#ifndef CONFIG_H
#define CONFIG_H

/* Shared configuration constants (matches src/shared/config.py at ef44704) */
#define MAX_RPM            9000
#define REDLINE_RPM        7500
#define SHIFT_RPM          8000
#define MAX_FUEL           100
#define LOW_FUEL_THRESHOLD 20.0

#define MQTT_DEFAULT_BROKER "localhost"
#define MQTT_DEFAULT_PORT   1883
#define MQTT_DEFAULT_TOPIC  "sensor/speeduino_data"

#endif /* CONFIG_H */
