# dog-robot

ESP32-WROVER-E quadruped robot with MCP server and ESP-NOW RC control.

## Hardware

- ESP32-WROVER-E (4MB flash, 8MB PSRAM rev 1.0)
- Adafruit PCA9685 PWM servo driver
- 4 leg servos + slider + rotation servo
- OV2640 camera

## Setup

### 1. Create `include/secrets.h`

```cpp
#pragma once

#define WIFI_SSID     "your-wifi-ssid"
#define WIFI_PASSWORD "your-wifi-password"
#define DOG_NAME      "dog-robot"   // mDNS hostname: dog-robot.local
```

### 2. Build and upload

```bash
# USB serial
pio run -e esp32-wrover-e --target upload

# OTA (after first upload)
pio run -e esp32-wrover-e-ota --target upload
```

## Control

### CLI (`dog.py`)

```bash
python3 dog.py F3        # walk forward 3 steps
python3 dog.py B2 R1     # walk backward 2, turn right 1
python3 dog.py P         # take picture
python3 dog.py RC+       # enable ESP-NOW RC joystick control
python3 dog.py RC-       # disable ESP-NOW RC joystick control
```

### MCP tools

| Tool | Description |
|------|-------------|
| `walk` | Walk in a direction (`forward`, `backward`, `left`, `right`) |
| `set_servos` | Set individual servo positions (0–100) |
| `take_picture` | Capture JPEG from front camera |
| `set_espnow_rc` | Enable/disable ESP-NOW RC link joystick control |

### ESP-NOW RC

Pair an [espnow-rclink](https://github.com/rtlopez/espnow-rclink) transmitter (separate ESP32).
Channel mapping (Mode 2): CH3 = throttle (forward/back), CH4 = yaw (left/right).
