# Percobaan Ngajar — Servo Animation Controller (ESP32)

Tutorial project: an ESP32 drives 3 servos through a timed, interpolated animation. Animations are stored as hardcoded JSON payloads and selected over Serial.

## 1. Hardware & Servo Basics

A servo is a position-controlled motor. It receives a PWM signal (period ~20 ms / 50 Hz) and moves to an angle based on pulse width (typically 0.5–2.4 ms = 0°–180°).

- `servo1.setPeriodHertz(50)` sets PWM frequency to 50 Hz.
- `servo1.attach(pin, 500, 2400)` maps pulse widths 500–2400 µs to 0°–180°.
- `servo1.write(angle)` commands a target angle.

We use 3 servos on GPIO 18, 19, 21.

## 2. JSON Animation Format

Each animation is one JSON object:

```json
{"id":1,"total_frame":7,"time":[593,1296,...],"frame":[[0,0,0],[15,15,30],...]}
```

- `total_frame`: number of keyframes.
- `time[i]`: timestamp (ms) when keyframe i should be reached.
- `frame[i]`: `[servo1, servo2, servo3]` angles (0–180).

ArduinoJson parses it in `loadAnimationFromJSON()`.

## 3. Interpolation (Smooth Motion)

Instead of jumping between keyframes, we linearly interpolate between the previous and next keyframe based on elapsed time:

```
progress = (elapsed - start_t) / (end_t - start_t)
angle    = prev + (target - prev) * progress
```

This produces smooth servo motion. `handleAnimation()` runs every loop, computes elapsed time, advances `current_target_frame`, and writes blended angles.

## 4. SPIFFS (Background)

SPIFFS is the ESP32 flash filesystem used to store files (like `1.json`). It requires a partition in the partition table. Mounting fails with "partition could not be found" if the table lacks a `spiffs` entry or the image isn't flashed. For Wokwi simplicity, this project embeds the JSON directly in code instead.

## 5. Serial Control

Send one character over Serial (115200 baud):

- `W` → animation 1
- `A` → animation 2
- `S` → animation 3
- `D` → animation 4

`handleSerial()` reads input and calls `loadAnimationFromJSON()` + `playAnimation()`.

## 6. Build & Run

- PlatformIO: `pio run` (env `esp32doit-devkit-v1`).
- Wokwi: firmware path in `wokwi.toml` points to `.pio/build/.../firmware.bin`.

## 7. Key Functions

| Function | Role |
|---|---|
| `setup()` | init servos, load default animation, start playback |
| `loop()` | call `handleAnimation()` and `handleSerial()` |
| `playAnimation()` | arm timeline (`playing = true`) |
| `handleAnimation()` | per-frame interpolation + servo writes |
| `handleSerial()` | map keys W/A/S/D to payloads |
| `loadAnimationFromJSON()` | parse JSON into frame arrays |
