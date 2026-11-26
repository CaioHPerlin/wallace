# WallAce ESP32 Firmware

The prototype uses a classic ESP32 DevKit, a digital infrared obstacle sensor, an LED, an active buzzer, and an optional SSD1306 OLED. The sensor reports objects within its adjustable range. The firmware uses the Arduino framework. `wallace/` is an Arduino IDE sketch folder, and PlatformIO builds the same folder.

## Wiring

| Component | Terminal | ESP32 connection |
| --- | --- | --- |
| IR obstacle sensor | VCC | 3V3 |
| IR obstacle sensor | GND | GND |
| IR obstacle sensor | OUT | GPIO 27 |
| Active buzzer | + | GPIO 25 for direct drive, subject to the buzzer rating |
| Active buzzer | − | GND for direct drive |
| Red LED | Anode | GPIO 26 through a 220 Ω resistor |
| Red LED | Cathode | GND |
| SSD1306 OLED | VCC | 3V3 |
| SSD1306 OLED | GND | GND |
| SSD1306 OLED | SDA | GPIO 21 |
| SSD1306 OLED | SCL | GPIO 22 |

Check the buzzer's voltage and current rating before connecting it directly to GPIO 25. Use GPIO 25 to control a transistor driver if the buzzer requires a separate supply or more current than the GPIO can provide. Share ground with the ESP32 and add a flyback diode for an inductive buzzer. The ESP32 input expects 3.3 V logic. [ESP32 DevKitC user guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html)

The default sensor output is `LOW` with an obstacle present. Adjust the sensor trimmer for the required detection distance. If the module is active-high, set `SensorActiveHigh` in `wallace/HardwareConfig.h`. The LED and buzzer default to active-high. If either stays on while idle and turns off for one second on a detection, it is active-low: rewire it as shown above, or set `LedActiveHigh` or `BuzzerActiveHigh` to `false` for a module that switches on a `LOW` input, such as a three-pin buzzer module with a PNP driver. The OLED defaults to 128 × 64, probes both `0x3C` and `0x3D` at startup, and can be left disconnected. Set `OledHeight` to `32` for a 128 × 32 display.

## Configure, build, and flash

Start the stack and create the local settings file from the repository root:

```sh
docker compose up --build -d
cp firmware/wallace/secrets.example.h firmware/wallace/secrets.h
```

Edit `firmware/wallace/secrets.h` with the ESP32's 2.4 GHz Wi-Fi credentials, `http://<computer-LAN-IP>:8080`, and the same `API_TOKEN` as the API. The Compose default is `dev-token`. Use the LAN address of the computer running Compose because `localhost` on the ESP32 points to the board. The local settings file is ignored by Git. A build without it runs the local alarm and leaves networking disabled.

### Arduino IDE

1. In **Boards Manager**, install **esp32 by Espressif Systems** version 2.0.17, the core version PlatformIO uses.
2. In **Library Manager**, install **Adafruit SSD1306** 2.5.15 with its dependencies and **ArduinoJson** 7.4.2.
3. Open `firmware/wallace/wallace.ino`. The other files open as tabs.
4. Select **ESP32 Dev Module** and the board's port, then upload. Hold **BOOT** if the upload stalls at `Connecting...`.
5. Open the Serial Monitor at 115200 baud.

`wallace.ino` contains no code. `setup()` and `loop()` live in `main.cpp`, which the IDE compiles as plain C++.

### PlatformIO

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). Connect the board over USB and run from the repository root:

```sh
pio run -d firmware
pio run -d firmware -t upload
pio device monitor -b 115200
```

Use `pio device list` to find the serial port if necessary. Specify it with `--upload-port` for upload or `--port` for the monitor.

The serial monitor reports the station MAC, Wi-Fi connection, detections, and request failures. The optional OLED shows sensor, connection, and actuator settings.

## Device behavior

A stable change to the active sensor level for at least 50 ms creates one detection. The sensor must return to the inactive level for at least 50 ms before it can detect another obstacle. Each enabled actuator pulses for one second. Both are enabled by default. The last valid remote settings are saved to flash when they change and restored at startup.

The ESP32 sends its factory Wi-Fi MAC as `device_id` and authenticates with a Bearer token. It sends a heartbeat on Wi-Fi connection and every 20 seconds, reads actuator settings every four seconds, and posts detections in order. See the [OpenAPI contract](../docs/api.yaml) for payloads and responses.

Local detection and alerts continue during network outages. The device keeps 32 pending detections in RAM and retries transient failures. It records time using the elapsed time at detection and a clock synchronized with SNTP or the API's HTTP `Date` header. This keeps the detection time through retries and allows clock synchronization on a LAN without internet access. When the queue fills, new detections are dropped and logged. Restarting clears the queue. A lost response after the API records a detection can cause a duplicate during retry.

## Verify locally

Run the native tests with `pio test -d firmware -e native`.

1. Open the dashboard at `http://localhost:5173`. Confirm the ESP32 appears online with the MAC shown on serial.
2. Move a hand close to the sensor and hold it there for more than one second. Confirm one dashboard event, one history entry, and a short pulse from the LED and buzzer. Move away, then approach again to confirm the sensor rearms.
3. Toggle LED and buzzer independently, wait for the next poll, and repeat the detection. Check that events continue with both actuators disabled.
4. Interrupt Wi-Fi, trigger a detection, and reconnect. Confirm the configured local alerts still work and the queued event reaches the dashboard with its original detection time. Restart while offline to verify the actuator settings are restored.
5. Repeat with the OLED disconnected at startup. Verify that the sensor, actuators, and dashboard still work.
