# WallAce ESP32 Firmware

WallAce has one hardware build: a classic ESP32 DevKit, an HC-SR501 PIR motion sensor, a red LED, a passive buzzer, and an optional SSD1306 OLED. The firmware uses the Arduino framework. `wallace/` is an Arduino IDE sketch folder, and PlatformIO builds the same folder with its single `esp32dev` environment.

## Wiring

| Component | Terminal | ESP32 connection |
| --- | --- | --- |
| PIR HC-SR501 | VCC | 5V (`VIN`) |
| PIR HC-SR501 | GND | GND |
| PIR HC-SR501 | OUT | GPIO 27 |
| Red LED | Anode (long leg) | GPIO 26 through a 220 Ω resistor |
| Red LED | Cathode | GND |
| Passive buzzer | + | GPIO 25 through a 100–220 Ω resistor |
| Passive buzzer | − | GND |
| SSD1306 OLED | VCC | 3V3 |
| SSD1306 OLED | GND | GND |
| SSD1306 OLED | SDA | GPIO 21 |
| SSD1306 OLED | SCL | GPIO 22 |

The PIR's `OUT` pin stays at 3.3 V, so it connects directly to GPIO 27. Set its hold-time trimpot to the minimum and its jumper to repeat trigger (H). A passive buzzer has no oscillator, so the firmware drives GPIO 25 with a PWM tone; the series resistor keeps the coil current within the GPIO rating. [ESP32 DevKitC user guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html)

### Sensor timing

The firmware filters PIR false triggers. Detections are ignored for the first 60 seconds after boot while the sensor settles, and the serial monitor prints `Sensor ready` when it ends. The output must stay `HIGH` for 400 ms before it counts, which rejects short spikes such as those caused by Wi-Fi transmissions. After a detection, another one is accepted only after the output returns to `LOW` and at least 3 seconds have passed.

These are the board defaults in `SensorFiltering` in `wallace/HardwareConfig.h`. The dashboard's sensor settings override them without reflashing and can restore them. The dashboard can also arm the sensor after a countdown, for example 15 s to leave the room, or at once to end the boot warm-up. The device reports the remaining countdown in each heartbeat so the dashboard can show it.

### Sound presets

Choose the buzzer sound on the dashboard: `classic` (an alarm-bell trill), `beep`, `siren`, `alarm_clock`, or `space_cat`, an original 8-bit loop. The patterns stay between 2 and 3.5 kHz, near the buzzer's resonance, where it is loudest. Each pattern repeats every one or two seconds and plays for one second in Normal mode and until disarmed in Continuous detection.

The OLED defaults to 128 × 64, probes both `0x3C` and `0x3D` at startup, and can be left disconnected. Set `OledHeight` to `32` for a 128 × 32 display.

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

### Setup portal

The board can move to another network without USB. Hold **BOOT** for 3 seconds and the board opens an access point named `WallAce-Setup-XXXX` while the LED blinks slowly. Join it from a phone; the setup page opens automatically, or browse to `http://192.168.4.1`. Enter the 2.4 GHz network, its password, the computer's address as `make up` prints it (`http://` and `:8080` are added when omitted), and the API token, then save. The board restarts and connects.

Portal settings override `secrets.h` until the board is flashed with different `secrets.h` values. Without a save, the portal closes after five minutes and the board retries the saved network. The portal opens on its own only when the board has no Wi-Fi settings at all; otherwise the board keeps retrying the saved network.

### PlatformIO

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). Connect the board over USB and run from the repository root:

```sh
pio run -d firmware
pio run -d firmware -t upload
pio device monitor -b 115200
```

From the repository root, `make wifi` writes `secrets.h` and `make esp` builds, uploads, and opens the monitor in one step. Use `pio device list` to find the serial port if necessary. Specify it with `--upload-port` for upload or `--port` for the monitor.

The serial monitor reports the station MAC, Wi-Fi connection, detections, and request failures. The optional OLED shows sensor, connection, and actuator settings.

## Device behavior

A stable change to the active sensor level for at least 50 ms creates one detection. The sensor must return to the inactive level for at least 50 ms before it can detect another obstacle. Each detection starts a one-second alert for the enabled actuators. The firmware keeps sampling during the alert. A new detection restarts the timer. Both actuators are enabled by default. The last valid remote settings are saved to flash when they change and restored at startup.

Continuous detection mode arms silently. After the first new detection, the buzzer plays the chosen sound and the LED stays lit, each if enabled. The ESP32 sends an `alarm_active` update every five seconds while connected. Reconnects resume the interval without replaying missed updates. The alarm continues until the device is disarmed or switched to Normal. A disarmed device ignores motion; arming again, at once or after a countdown, restores detection.

Rearming stops the alarm and waits for a clear sensor before accepting another approach. A restart restores the saved mode and starts silently. The ESP32 reports changes in alarm state and applied configuration revision immediately on the heartbeat endpoint. Use the dashboard's per-device clear button to remove history independently of the live alarm.

The ESP32 sends its factory Wi-Fi MAC as `device_id` and authenticates with a Bearer token. It sends a heartbeat on Wi-Fi connection and every 20 seconds, reads actuator settings every four seconds, and posts detections in order. See the [OpenAPI contract](../docs/api.yaml) for payloads and responses.

Local detection and alerts continue during network outages. The device keeps 32 pending detections in RAM and retries transient failures. It records time using the elapsed time at detection and a clock synchronized with SNTP or the API's HTTP `Date` header. This keeps the detection time through retries and allows clock synchronization on a LAN without internet access. When the queue fills, new detections are dropped and logged. Restarting clears the queue. A lost response after the API records a detection can cause a duplicate during retry.

## Verify locally

Run the native tests with `make fw-test`.

1. Open the dashboard at `http://localhost:5173`. Confirm the ESP32 appears online with the MAC shown on serial.
2. Move a hand close to the sensor and hold it there for more than one second. Confirm one dashboard event, one history entry, and a one-second alert from the LED and buzzer. Move away, then approach again to confirm a second detection.
3. Toggle LED and buzzer independently, wait for the next poll, and repeat the detection. Check that events continue with both actuators disabled.
4. Interrupt Wi-Fi, trigger a detection, and reconnect. Confirm the configured local alerts still work and the queued event reaches the dashboard with its original detection time. Restart while offline to verify the actuator settings are restored.
5. Repeat with the OLED disconnected at startup. Verify that the sensor, actuators, and dashboard still work.
6. Select **Detecção constante**. Verify a quiet armed state, then trigger an alarm and remove the obstacle. Confirm the pulsed buzzer and five-second updates. Click **Desarmar** and confirm the alarm goes quiet, then arm again and approach. Check the buzzer's current rating before an extended bench test.
