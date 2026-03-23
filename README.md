# Hiking Assistant
**Authors:** Dinesh Ranganadane, Giang Vu, Jere Suomalainen

An RTOS-powered hiking companion for the **LilyGO T-Watch 2020 V2**. This firmware tracks steps, distance, and GPS coordinates, storing them locally as JSON sessions before syncing them via Bluetooth to a remote hub.

---

## 🛠 Hardware Specifications
Based on the T-Watch 2020 V2 architecture:
* **Core:** ESP32-D0WDQ6 (Dual-core, 240MHz)
* **Display:** 1.54" LCD ST7789 (240x240)
* **GPS:** L76K GNSS Module (TX: 26, RX: 36)
* **IMU:** BMA423 (Step counter & Accelerometer)
* **PMU:** AXP202 (Power Management)
* **Storage:** 16MB Flash (using LittleFS)

---

## 🚀 Getting Started

### 1. Build Requirements
* **PlatformIO** (VS Code extension).
* **Important:** Clone the project into a short path (e.g., `C:\projects\`) to avoid Windows path length limits (`MAX_PATH`) during compilation.

### 2. Cloning the Repository
```sh
git clone https://version.aalto.fi/gitlab/vug1/esd-spring26_hiking-assistant.git
```

### 3. Installation
1. Open the `Watch_TTGo_fw` folder in PlatformIO.
2. Connect your T-Watch 2020 V2 via USB.
3. Use the **Upload** button to flash the firmware.

### 4. Usage Instructions
* **Wake/Sleep:** Press the side button (PEK) or tap the screen to toggle the display.
* **Start Hiking:** From the **IDLE** screen, tap the green "START HIKE" button.
* **Pause/Stop:** Use the on-screen buttons during an active session to manage your hike.
* **Syncing:** When in **IDLE** mode, if unsent files are detected, the watch enables Bluetooth (`HikeWatchC`). Send the character `'c'` from your hub to begin data transfer.

---

## 📂 Project Structure
The code is organized into a modular Hardware Abstraction Layer (HAL) and Task-based architecture:

* **`system.cpp/h`**: Manages AXP202 power rails, RTC synchronization, and IMU initialization.
* **`tasks.cpp/h`**: Contains all FreeRTOS task implementations (GPS, Step, Storage, and UI).
* **`Session.h`**: Handles unique session ID persistence and JSON file formatting.
* **`bluetooth_sync.cpp/h`**: Manages Bluetooth Serial communication and file streaming logic.
* **`display.cpp/h`**: Contains centered UI drawing functions using `MC_DATUM` alignment.

---

## 📖 Documentation & Links
* **Doxygen:** To view the full technical documentation, run:
  ```sh
  start Watch_TTGo_fw/doxygen-docs/html/index.html