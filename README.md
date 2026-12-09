# Audi LED Lamps

![Audi LED Lamps](img/pic.jpeg)

**Demo — flowing turn signal:**


https://github.com/user-attachments/assets/1e7a01db-1319-4ee9-a303-01ac504b640a

**Goal:** replace the factory indicator light bar in an Audi A5 with a **WS2814 RGBW 12 V LED strip** driven by **two Seeed XIAO ESP32-C6** boards — white daytime running light by default and a flowing amber turn-signal animation triggered by the car's indicator signal.

## What's here

- **Firmware** — `audi_led_lamps/` (ESP-IDF 5.5, target `esp32c6`): WS2814 driver over RMT, turn-signal animation, settings in NVS, Wi-Fi SoftAP + HTTP JSON API, OTA with rollback.
- **Android app** — `android/` (Kotlin + Jetpack Compose): discovers both controllers, edits settings, flashes firmware over Wi-Fi (OTA), and can simulate the turn signal.
- **Enclosure** — `enclosure/` (Fusion 360): housing for the controllers — STEP models for the ESP32-C6, EL357N optocoupler, and screw terminals.

## How it works

From the app you connect to each lamp and can either **update the firmware** (OTA) or **change its parameters** — color, turn-signal style, speed, and more.

## Hardware

![Controller](img/IMG_20261209_202626439.jpg)

![Enclosure — Fusion 360 render](img/render.png)

![LED strip](img/IMG_20261209_195638305.jpg)

![Installation](img/IMG_20261209_205545150.jpg)

## Screenshots

![App — device](img/Screenshot_20261209-202539.png)

![App — settings](img/Screenshot_20261209-202814.png)
