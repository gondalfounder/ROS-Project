# Autonomous ROS 2 Quadcopter Drone — Complete End-to-End Project Master Summary

> **Purpose of This Document:**  
> This file is a complete, self-contained **handover & master reference** documenting the entire project from Day 1 (scratch ESP32 quadcopter) up to its current state (ROS 2 Humble Autonomous GPS-Denied Delivery Drone Proposal & Architecture). Opening this single file in any new workspace, device, or AI session provides complete end-to-end context: what has been built, what exists in the repository, what was learned from reference projects, and exact next steps.

---

## 1. Quick Snapshot: Where the Project Stands Right Now

| Aspect | Current Status |
| :--- | :--- |
| **Origin / Base Project** | Built and flown a custom **ESP32 Quadcopter** from scratch using WiFi WebApp control (`Drone Project/`). |
| **Current Working Code** | [`ESP32_Custom_Drone.ino`](ESP32_Custom_Drone.ino) — 2 kHz PID loop, MPU-6050, BMP-180 altitude, WiFi WebApp, and a 4-second automated takeoff profile. |
| **Academic Upgrade Goal** | Upgrade the quadcopter into a **ROS 2 (Humble)** autonomous drone meeting all course requirements + ISRO-inspired GPS-denied architecture. |
| **Research & Design** | Completed deep analysis of the **Newton School (ISRO IROC)** drone case study and **17 Project Hawk** autonomous drone logs (Voice + Hand Gestures + Field Testing). |
| **Proposal & Approval Docs** | Completed [`PROJECT_PROPOSAL.md`](PROJECT_PROPOSAL.md) and [`PROJECT_PROPOSAL.docx`](PROJECT_PROPOSAL.docx) ready for instructor & student portal submission. |
| **Next Coding Phase** | **Pending:** Update `ESP32_Custom_Drone.ino` for USB-Serial bridge + SG90 Servo + Auto-Land, and build the `drone_autonomous_ros` ROS 2 Humble workspace on Raspberry Pi. |

---

## 2. Course Requirements & Design Alignment

The instructor's requirements for the ROS course project:
1. **High-Level Controller:** **Raspberry Pi** (running **ROS 2 Humble** on Ubuntu 22.04 LTS).
2. **Microcontroller:** **ESP32 DevKit** (real-time low-level flight controller).
3. **Additional Actuator:** **Servo Motor** $\rightarrow$ Chosen design: **Autonomous Payload Delivery Mechanism (SG90 Latch)**.
4. **Human Interface:** **USB Joystick / Gamepad** $\rightarrow$ Used for manual override, mission triggers, and emergency kill switch.
5. **Mandatory Acceptance Scenario:** **Autonomous Takeoff and Autonomous Landing** (extended with **GPS-denied hover, payload drop, and vision/barometer-assisted precision landing**).

---

## 3. Project Evolution Timeline (From Scratch to Now)

### Stage 1: Hardware Assembly & Standalone ESP32 Sub-Tests (`../Drone Project/`)
Started from scratch with individual hardware verification sketches in `c:\Users\PMYLS\Desktop\Projects\Drone Project\`:
* `motor_test/motor_test.ino` — Verified individual and synchronized motor spin & direction.
* `esc_calibration/esc_calibration.ino` — Calibrated all 4x 30A SimonK ESCs (`1000–2000 µs`).
* `mpu_calibration/mpu_calibration.ino` — Calibrated MPU-6050 accelerometer/gyroscope offsets.
* `serial_pid_test/serial_pid_test.ino` — Bench-tested PID stabilization response.
* `drone_pid_webcontrol/drone_pid_webcontrol.ino` — First WiFi WebApp PID flight controller.
* `drone_summary.md` — Recorded full hardware specs, testing phases (hand test, rod test, PID tuning), and reference notes (`pratikPhadte/ESP32-Flight-controller-`).

### Stage 2: Full WebApp Flight Controller & Initial Flights
* Created [`ESP32_Custom_Drone.ino`](ESP32_Custom_Drone.ino) and [`SETUP_AND_WIRING_GUIDE.md`](SETUP_AND_WIRING_GUIDE.md).
* Implemented a WiFi Access Point (`Drone-Flight-WiFi` / password `12345678`, UI at `http://192.168.4.1`) with:
  * 2 kHz flight loop (`LOOP_US = 500`) and 250 Hz 14-bit LEDC PWM motor outputs.
  * 2nd-order Biquad low-pass filters (`GYRO_LPF_HZ = 55.0`, `ACC_LPF_HZ = 15.0`) for wooden/F450 frame vibration rejection.
  * Cascaded Angle-P + Rate-PID stabilization and anti-saturation motor mixing.
  * Flash memory persistence (`Preferences`) for zero-level offsets and drift trims.
  * 1-click 4-ESC calibration, per-motor testing, Big Red E-Stop, and 600 ms WiFi disconnect failsafe.
* Successfully controlled and flew the drone via the WebApp.

### Stage 3: Barometer & Automated Takeoff Upgrade (Current Firmware State)
* Upgraded [`ESP32_Custom_Drone.ino`](ESP32_Custom_Drone.ino) (file timestamp: Nov 19, 2026) with:
  * **BMP-180 Barometer integration** (`#include <Adafruit_BMP085.h>`, `#define ENABLE_BMP180 true`), ground pressure baseline calibration at boot, and periodic pressure/altitude reading (`currentAlt`).
  * **4-Second Automated Takeoff State Machine** (`TakeoffState`: `TKOFF_IDLE` $\rightarrow$ `TKOFF_SPOOL` [1s: `1180->1480 µs`] $\rightarrow$ `TKOFF_CLIMB` [1s: `1480->1530 µs`] $\rightarrow$ `TKOFF_SETTLE` [2s: `1530->1480 µs`] $\rightarrow$ `TKOFF_DONE`) triggered via `/takeoff`.
* Also drafted WebApp landscape/takeoff/autoland concepts in `../Drone Project/drone files upgrade/web app changes and takeoff and aut landing implementation plan.md`.

### Stage 4: Reference Research & ROS 2 Architecture Design (This Workspace)
Added and analyzed two external reference folders inside `ROS Project/`:
1. **`Newton School Of  Technology/`** (`This Drone Surprised ISRO! – Built by First-year Students.md`):
   * Case study of 1st-year students reaching ISRO IROC semi-finals with a **GPS-denied autonomous drone**.
   * **Key Takeaways Applied to Our Project:**
     * *Companion Computer Architecture:* Offload high-level autonomy/mapping to an onboard companion computer (our Raspberry Pi) while the flight controller handles real-time stabilization (our ESP32).
     * *Throttle Runaway Warning:* Their test crashed/aborted when a bug sent 100% throttle instead of 50%. $\rightarrow$ We designed a **hard throttle ceiling & slew-rate limiter** (`+20 µs / 50 ms`).
     * *GPS-Denied Target Docking:* Using downward vision (ArUco marker) + onboard barometer/IMU to hold position and land accurately without GPS.
     * *(Optional Stage-2 Extension noted):* Concentric copper-ring landing pad + Full-Bridge Diode Rectifier (`DB107`) for omnidirectional auto-charging.
2. **`Autonoumos Drone Md Files/`** (17 Markdown guides/logs from **Project Hawk**):
   * Deep analysis of **Voice/LLM Control** (Whisper STT + fast regex grammar + Claude tool-calling + code validator) and **Hand Gesture Control** (MediaPipe 21-landmark recognizer with 5 safe gestures: Closed Fist clutch, Rock-On Takeoff/Land, Moved Fist step, V-Sign 360°, Open Palm emergency stop).
   * **Critical Field-Testing Lessons Applied to Our Project:**
     * *The Override Latch (`The day it climbed.md`):* Never let an autonomous retry loop fight human stick input. Any joystick displacement immediately latches autonomous mode OFF until disarmed.
     * *Barometer Honesty (`The barometer was honest all along.md`):* GPS altitude drifts meters near buildings due to multipath; trusting the barometer (our BMP-180) is essential indoors/near walls.
     * *Queue Latency & Deadbands (`The twelve-second takeoff.md`):* Do not stall subsequent commands chasing tiny 20–30 cm altitude residuals.

### Stage 5: Proposal Generation (Completed)
* Created [`PROJECT_PROPOSAL.md`](PROJECT_PROPOSAL.md), generator script [`generate_doc.py`](generate_doc.py), and formatted Word document [`PROJECT_PROPOSAL.docx`](PROJECT_PROPOSAL.docx) for university portal submission and supervisor presentation.

---

## 4. Complete Hardware & Wiring Reference

### 4.1 Current Drone Hardware (Already Owned & Tested)
* **Frame:** F450 Quad-X Frame (Red arms = Front, White arms = Rear)
* **Flight Microcontroller:** ESP32 Dev Module (Dual-Core 240 MHz)
* **Motors:** 4x A2212 2200KV Brushless DC (BLDC)
* **ESCs:** 4x 30A SimonK Electronic Speed Controllers
* **Propellers:** `1045` Standard (CW) & `1045R` Reverse (CCW)
* **IMU Sensor:** MPU-6050 (6-DOF Gyro + Accelerometer)
* **Barometer Sensor:** BMP-180 (Digital Pressure / Relative Altitude)
* **Power Supply:** 3S 11.1V 2200mAh LiPo Battery (or 11.1V Lab DC Supply for bench testing)

### 4.2 New Hardware Required for ROS 2 Upgrade
* **Raspberry Pi 4B (2GB/4GB) or Raspberry Pi 5** (running Ubuntu 22.04 + ROS 2 Humble)
* **5V 3A UBEC / Buck Converter** (steps down 11.1V 3S LiPo to stable 5V for Raspberry Pi)
* **Micro Servo Motor (SG90 / MG90S)** + DIY payload latch/hook (powered via 5V BEC, **not** ESP32 3.3V)
* **USB Joystick / Gamepad** (connected to Raspberry Pi USB port)
* **Short USB Data Cable** (Raspberry Pi USB $\leftrightarrow$ ESP32 UART `/dev/ttyUSB0`)
* **Downward-Facing Camera** (Pi Camera v2 or lightweight USB Webcam) + Printed ArUco Marker Landing Pad *(for precision visual landing)*

### 4.3 Exact Pinout Map (ESP32 Preset 1 — Lab Hardware)

| Component | Position / Signal | ESP32 GPIO Pin | Notes |
| :--- | :--- | :--- | :--- |
| **Motor 1 (M1)** | Rear-Left (White Arm) — **CCW** | **GPIO 26** | `1045R` Prop |
| **Motor 2 (M2)** | Rear-Right (White Arm) — **CW** | **GPIO 25** | `1045` Prop |
| **Motor 3 (M3)** | Front-Right (Red Arm) — **CCW** | **GPIO 33** | `1045R` Prop |
| **Motor 4 (M4)** | Front-Left (Red Arm) — **CW** | **GPIO 32** | `1045` Prop |
| **MPU-6050 & BMP-180** | I2C `SDA` | **GPIO 21** | Shared I2C bus |
| **MPU-6050 & BMP-180** | I2C `SCL` | **GPIO 22** | Shared I2C bus |
| **Onboard LED** | Status Indicator | **GPIO 2** | Built-in blue LED |
| **Payload Servo (SG90)** *(Planned)* | PWM Signal | **GPIO 18** | Power from 5V BEC + Common GND |

---

## 5. Planned Target System Architecture (ROS 2 Humble)

```text
                       [ USB Joystick / Gamepad ]
                                   │ (USB: /joy)
                                   ▼
   ┌───────────────────────────────────────────────────────────────┐
   │              RASPBERRY PI 4/5 (Companion Computer)            │
   │                  Ubuntu 22.04 + ROS 2 Humble                  │
   │                                                               │
   │  • joy_node ──► joy_teleop_node (Override Latch & Kill Switch)│
   │  • vision_landing_node (Downward Cam + OpenCV ArUco Tracking) │
   │  • autonomous_mission_node (Takeoff -> Hover -> Drop -> Land) │
   │  • esp32_bridge_node (Bidirectional Serial Parser @ 115200+)  │
   └───────────────────────────────┬───────────────────────────────┘
                                   │ USB Serial (/dev/ttyUSB0)
                                   ▼
   ┌───────────────────────────────────────────────────────────────┐
   │              ESP32 DEVKIT (Real-Time Flight Core)             │
   │                                                               │
   │  • 2 kHz Attitude PID Loop (MPU-6050 + Biquad LPF)            │
   │  • BMP-180 Relative Barometric Altitude Estimator             │
   │  • Throttle Slew-Rate Limiter & 500ms Serial Watchdog         │
   │  • 250 Hz Motor Mixing (GPIO 26, 25, 33, 32)                  │
   │  • Payload Drop Servo Driver (GPIO 18)                        │
   └───────┬───────────────────────┬───────────────────────┬───────┘
           │                       │                       │
           ▼                       ▼                       ▼
   [ 4x ESCs & BLDC ]      [ SG90 Servo Latch ]    [ MPU6050 + BMP180 ]
```

### Planned Serial Packet Protocol (RPi $\leftrightarrow$ ESP32)
* **Command Packet (RPi $\rightarrow$ ESP32 @ 50 Hz):**
  `<CMD,roll,pitch,yaw,throttle,servo_angle,flight_mode>`
* **Telemetry Packet (ESP32 $\rightarrow$ RPi @ 50 Hz):**
  `<TELE,roll,pitch,yaw,altitude,armed_status,error_code>`

### Autonomous Mission State Machine
1. **Pre-Flight Zeroing:** Drone flat on pad $\rightarrow$ BMP-180 ground pressure set to `0.0 m` $\rightarrow$ `ARM` (`1180 µs` idle).
2. **Autonomous Takeoff:** Smooth slew-rate limited ramp to hover thrust (`~1460–1480 µs`) $\rightarrow$ climb until BMP-180 reads `1.0 m` target $\rightarrow$ enter Altitude Hold.
3. **Target Lock & Station Keeping:** Downward camera tracks ArUco marker on pad to minimize lateral X/Y drift.
4. **Autonomous Payload Delivery:** Servo rotates `0°` $\rightarrow$ `90°` to open latch and drop payload $\rightarrow$ 2-second dwell.
5. **Autonomous Precision Landing:** Attitude locked to `0.0°` level $\rightarrow$ linear throttle decay (`1460 -> 1240 µs`) $\rightarrow$ touchdown detected at `altitude <= 0.15 m`.
6. **Cutoff & Disarm:** Motors set to cutoff (`900/1000 µs`) $\rightarrow$ system disarmed.

---

## 6. Workspace File Inventory (Current Repository Map)

### Root Folder (`c:\Users\PMYLS\Desktop\Projects\ROS Project\`)
| File / Folder | Description | Status |
| :--- | :--- | :--- |
| [`ESP32_Custom_Drone.ino`](ESP32_Custom_Drone.ino) | Current working ESP32 firmware (WiFi WebApp + MPU6050 PID + BMP180 + 4s takeoff profile) | **Implemented (Pre-ROS2)** |
| [`SETUP_AND_WIRING_GUIDE.md`](SETUP_AND_WIRING_GUIDE.md) | Pinout diagram, ESC calibration steps, and WebApp flight manual | **Complete** |
| [`PROJECT_PROPOSAL.md`](PROJECT_PROPOSAL.md) | Formal ROS 2 project proposal in Markdown | **Complete** |
| [`PROJECT_PROPOSAL.docx`](PROJECT_PROPOSAL.docx) | Formatted Word document version of proposal for portal submission | **Complete** |
| [`generate_doc.py`](generate_doc.py) | Python (`python-docx`) script used to generate `PROJECT_PROPOSAL.docx` | **Complete** |
| [`PROJECT_MASTER_SUMMARY.md`](PROJECT_MASTER_SUMMARY.md) | This end-to-end handover & status master guide | **Complete** |
| `Newton School Of  Technology/` | Transcript/summary of the ISRO IROC GPS-denied autonomous drone project | **Analyzed** |
| `Autonoumos Drone Md Files/` | 17 Markdown guides & flight logs covering Project Hawk (Voice/LLM, MediaPipe Gestures, Field Failures) | **Analyzed** |

*(Legacy & prototype sketches remain archived in `c:\Users\PMYLS\Desktop\Projects\Drone Project\`.)*

---

## 7. Implementation Checklist: Completed vs. Remaining

### Completed So Far
- [x] Quadcopter frame, 4x A2212 motors, 4x 30A SimonK ESCs assembled & tested.
- [x] ESP32 pinout (`26, 25, 33, 32`), I2C (`21, 22`), and common ground verified.
- [x] MPU-6050 calibration, Biquad filtering, and closed-loop PID stabilization tuned & flight-tested via WiFi WebApp.
- [x] BMP-180 barometer library (`Adafruit_BMP085`) and ground-zero pressure logic integrated into `ESP32_Custom_Drone.ino`.
- [x] 4-second takeoff state machine prototype added to `ESP32_Custom_Drone.ino`.
- [x] Deep analysis of ISRO/Newton School GPS-denied drone & Project Hawk (Voice + Gesture + Field safety rules).
- [x] Formal academic proposal (`PROJECT_PROPOSAL.docx` & `.md`) generated.

### Remaining Tasks (Exact Next Steps)
- [ ] **Step 1 — ESP32 Firmware ROS 2 Upgrade:**
  * Add USB Serial packet parser (`<CMD,...>`) and 50 Hz telemetry emitter (`<TELE,...>`).
  * Add SG90 Servo library & PWM driver on **GPIO 18** (`0°` locked / `90°` drop).
  * Add **Autonomous Landing** state machine (`altitude <= 0.15 m` touchdown cutoff), **Throttle Slew-Rate Limiter**, and **500 ms Serial Watchdog Failsafe**.
- [ ] **Step 2 — Hardware Additions & Mounting:**
  * Mount Raspberry Pi 4/5 + 5V 3A UBEC onto F450 top plate.
  * Mount SG90 servo + payload release latch and downward camera under frame.
  * Connect ESP32 $\leftrightarrow$ Raspberry Pi via USB cable and plug in USB Joystick.
- [ ] **Step 3 — ROS 2 Humble Workspace (`drone_autonomous_ros`):**
  * Create package with `esp32_bridge_node.py`, `joy_teleop_node.py` (with Override Latch & Kill Switch), `vision_landing_node.py` (OpenCV ArUco), `autonomous_mission_node.py`, and `drone_mission.launch.py`.
- [ ] **Step 4 — Bench & Flight Validation:**
  * **Props OFF Bench Test:** Verify telemetry, takeoff throttle ramp, servo 90° drop, landing throttle decay, and joystick override/kill switch.
  * **Tethered Flight Test:** Verify real lift-off, 1.0 m BMP-180 altitude hold, and soft landing on safety tether.
  * **Final Untethered Demo:** Record video & present autonomous takeoff $\rightarrow$ payload drop $\rightarrow$ precision landing for course evaluation.
- [ ] **Step 5 — Optional Wow-Factor Upgrades (After Core Works):**
  * Add `gesture_control_node.py` (MediaPipe 5-sign hand control) or `voice_control_node.py` (Whisper + regex grammar) feeding `/drone/*` topics.
  * Add concentric copper-ring landing pad + Full-Bridge Rectifier (`DB107`) for Newton School-style auto-charging.
