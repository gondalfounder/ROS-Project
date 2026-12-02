# PROJECT PROPOSAL

## Autonomous GPS-Denied Quadcopter Drone with ROS 2 Companion Computer Architecture, Precision Landing, and Payload Delivery Mechanism

---

### Project Metadata
* **Course / Subject:** Robot Operating System (ROS) / Autonomous Robotics
* **Degree Program:** BS Robotics & Intelligent Systems / Artificial Intelligence
* **Target Platform:** ROS 2 (Humble Hawksbill) on Ubuntu 22.04 LTS
* **Primary High-Level Controller (Companion Computer):** Raspberry Pi 4 / 5
* **Low-Level Microcontroller (Flight Controller):** ESP32 Dev Module (Dual-Core 240MHz)
* **Key Actuators & Interfaces:** 4x Brushless DC Motors, 1x Micro Servo Motor (SG90), 1x USB Joystick / Gamepad
* **Key Sensors:** MPU-6050 (6-DOF IMU), BMP-180 (Digital Barometer), Downward-Facing Optical Camera
* **Submission Date:** November 2026

---

## 1. Executive Summary

This project proposes the design, integration, and deployment of a fully functional autonomous quadcopter drone operating in GPS-denied environments. Addressing modern academic and industrial robotics standards, the system employs a two-tier **Companion Computer Architecture**: a Raspberry Pi running the Robot Operating System 2 (ROS 2 Humble) serves as the high-level autonomy and mission controller, while a high-speed ESP32 microcontroller handles real-time attitude estimation, closed-loop PID flight stabilization (250 Hz), and motor PWM generation.

The project directly satisfies all specified course requirements:
1. **Controller:** Raspberry Pi executing ROS 2 nodes.
2. **Microcontroller:** ESP32 executing low-level sensor sampling and ESC actuation.
3. **Actuator:** A dedicated micro-servo mechanism for autonomous payload delivery.
4. **Human Interface:** A physical USB joystick for teleoperation, emergency override, and manual takeoff/land triggers.
5. **Acceptance Scenario:** End-to-end **Autonomous Takeoff**, stable hover at a designated altitude setpoint, **Autonomous Payload Release**, and soft **Autonomous Precision Landing** without human manual stick input.

---

## 2. Motivation & Background

Autonomous unmanned aerial vehicles (UAVs) are indispensable in modern applications such as indoor search-and-rescue, warehouse inventory, and medical parcel delivery. However, conventional drones heavily depend on external Global Positioning System (GPS) signals. In indoor environments, urban canyons, or tunnels, GPS signals are degraded or completely absent (multipath reflections).

Inspired by recent breakthroughs in GPS-denied drone competitions (such as the ISRO IROC Autonomous Challenge and open-source autonomous companion systems like Project Hawk), this project utilizes onboard sensory feedback (barometric altimetry and computer vision) alongside deterministic finite state machines in ROS 2 to achieve robust autonomy without satellite assistance.

---

## 3. Project Objectives

1. **Companion-Flight Controller Bridge:** Establish a robust, high-frequency, bidirectional USB-Serial protocol between the Raspberry Pi (ROS 2) and ESP32.
2. **Attitude & Altitude Closed-Loop Control:** Achieve stable flight dynamics utilizing MPU-6050 (gyroscope + accelerometer) filtered through a complementary filter on the ESP32, paired with real-time barometric altitude estimation from the BMP-180 sensor.
3. **Autonomous Mission State Machine:** Develop a ROS 2 node executing an automated flight sequence:
   * System Pre-arm checks & ground baseline calibration.
   * Autonomous Takeoff with slew-rate limited throttle ramp to 1.0 m height.
   * Altitude hold and station keeping.
   * Actuation of the servo-driven payload release latch.
   * Controlled vertical descent and ground contact detection.
   * Automatic motor cutoff and disarm.
4. **Safety & Override System:** Implement a failsafe "Override Latch" where human joystick commands instantly disengage autonomous routines and return control to the pilot, supplemented by an immediate hardware kill switch.

---

## 4. Hardware Architecture & Specifications

### 4.1 Bill of Materials (BOM)

| Component | Specification / Model | Function in System |
| :--- | :--- | :--- |
| **Airframe** | F450 Quad-X Frame (Glass Fiber / Polyamide) | Structural base and motor mounting |
| **High-Level Controller** | Raspberry Pi 4 Model B (4GB RAM) / Pi 5 | Runs Ubuntu 22.04 LTS & ROS 2 Humble |
| **Low-Level Controller** | ESP32 WROOM-32 DevKit | Runs real-time 250Hz PID flight stabilization loop |
| **Propulsion Motors** | 4x A2212 2200KV Brushless DC Motors | Lift generation (2x CW, 2x CCW) |
| **Speed Controllers** | 4x 30A SimonK ESCs | Fast PWM motor speed modulation |
| **Propellers** | 1045 Standard (CW) & 1045R Reverse (CCW) | Matched thrust output |
| **IMU Sensor** | MPU-6050 (6-Axis Gyroscope + Accelerometer) | Attitude tracking (Roll, Pitch, Yaw) via I2C |
| **Altitude Sensor** | BMP-180 Digital Barometric Pressure Sensor | Relative altitude tracking ($0.0 - 5.0\text{ m}$) via I2C |
| **Vision Sensor** | Raspberry Pi Camera Module / USB Webcam | Downward-facing camera for ArUco landing target detection |
| **Payload Actuator** | TowerPro SG90 Micro Servo (9g) | 0° to 90° mechanical latch release |
| **Pilot Interface** | USB Dual-Analog Joystick / Gamepad | Pilot override, manual steering, emergency kill switch |
| **Power Management** | 3S 11.1V 2200mAh LiPo Battery + 5V 3A UBEC | System propulsion & regulated 5V power for Raspberry Pi |

### 4.2 Pinout & Interfacing Diagram

* **ESP32 to ESCs:**
  * Motor 1 (Rear-Left, CCW): **GPIO 26**
  * Motor 2 (Rear-Right, CW): **GPIO 25**
  * Motor 3 (Front-Right, CCW): **GPIO 33**
  * Motor 4 (Front-Left, CW): **GPIO 32**
* **ESP32 to I2C Bus:**
  * SDA: **GPIO 21**
  * SCL: **GPIO 22**
* **ESP32 to Servo Motor:**
  * PWM Signal: **GPIO 18**
  * Power: **5V BEC** (from ESC)
  * Ground: **Common GND**
* **Raspberry Pi to ESP32:**
  * High-speed USB serial connection (`/dev/ttyUSB0`) operating at 115200 / 921600 baud.
* **Raspberry Pi to Joystick:**
  * Direct USB connection mapped via ROS 2 standard `joy_node`.

---

## 5. Software Architecture (ROS 2 Humble Stack)

The software architecture is modularized under the ROS 2 Humble package `drone_autonomous_ros`:

```
                       [ USB Joystick ]
                              │
                              ▼
                        [ joy_node ]
                              │ (/joy)
                              ▼
                     [ joy_teleop_node ] ───► (Manual Override & Kill Switch)
                              │
                              ▼
              [ autonomous_mission_node ] ◄─── [ vision_landing_node ]
                              │                 (ArUco Target Detection)
                              ▼ (/drone/cmd)
                  [ esp32_bridge_node ]
                              │
                     (Serial UART Stream)
                              ▼
                     [ ESP32 Firmware ]
```

### 5.1 ROS 2 Node Breakdown

1. **`esp32_bridge_node.py`:**
   * Manages serial communication with ESP32.
   * Publishes telemetry (`/drone/telemetry`: Roll, Pitch, Yaw, Altitude, Armed State).
   * Subscribes to commands (`/drone/cmd_vel`, `/drone/servo`, `/drone/arm_state`) and packages them into delimited serial frames.
2. **`joy_teleop_node.py`:**
   * Reads raw joystick inputs from `/joy`.
   * Maps buttons:
     * **Button A:** Trigger Autonomous Takeoff.
     * **Button B:** Trigger Autonomous Precision Landing.
     * **Button X:** Manual Payload Drop.
     * **Right Trigger / Bumper:** Emergency Kill Switch (Instant Cutoff).
   * Monitors analog sticks: Any intentional stick displacement immediately engages the **Manual Override Latch**.
3. **`vision_landing_node.py`:**
   * Processes downward video frames using OpenCV.
   * Detects ArUco marker printed on the landing dock.
   * Computes position offsets ($\Delta X, \Delta Y$) to maintain optical lock above the target pad.
4. **`autonomous_mission_node.py`:**
   * Master Finite State Machine coordinating the required academic flight scenario.

### 5.2 Serial Packet Protocol

* **Raspberry Pi $\rightarrow$ ESP32 Command Packet (50 Hz):**
  ```text
  <CMD,roll,pitch,yaw,throttle,servo_angle,flight_mode>
  ```
* **ESP32 $\rightarrow$ Raspberry Pi Telemetry Packet (50 Hz):**
  ```text
  <TELE,roll,pitch,yaw,altitude,armed_status,error_code>
  ```

---

## 6. Autonomous Mission Scenario Workflow

```
[ STATE 0: PRE-FLIGHT CHECK ]
   ├── Ensure drone is stationary on flat ground.
   ├── Calibrate BMP-180 ground pressure (Set Relative Altitude = 0.0 m).
   └── Arm system (Motors spin at 1180 µs idle).
          │
          ▼
[ STATE 1: AUTONOMOUS TAKEOFF ]
   ├── Ramp throttle with slew-rate limiter (1180 µs -> 1460 µs).
   ├── Monitor BMP-180 barometric feedback.
   └── Level off once target altitude (1.0 m) is achieved.
          │
          ▼
[ STATE 2: STATION KEEPING & TARGET LOCK ]
   ├── Maintain 1.0 m altitude via closed-loop barometer feedback.
   └── Acquire visual lock on ground landing pad using downward camera.
          │
          ▼
[ STATE 3: AUTONOMOUS PAYLOAD DELIVERY ]
   ├── Trigger servo actuator to rotate from 0° (locked) to 90° (open).
   ├── Release delivery package onto designated coordinates.
   └── Dwell for 2.0 seconds to verify payload release.
          │
          ▼
[ STATE 4: AUTONOMOUS PRECISION LANDING ]
   ├── Maintain 0.0° dead-level attitude to avoid lateral drift.
   ├── Linearly decay throttle from hover to descent value (1460 µs -> 1240 µs).
   └── Detect touchdown via BMP-180 threshold (Altitude <= 0.15 m).
          │
          ▼
[ STATE 5: SHUTDOWN & DISARM ]
   ├── Cutoff all 4 motor ESC outputs to 1000 µs immediately.
   └── Disarm system and enter safe idle state.
```

---

## 7. Safety & Risk Mitigation

* **Throttle Runaway Prevention:** A hardware-level slew-rate limiter is implemented in the ESP32 firmware. Throttle commands cannot increase faster than $+20\mu\text{s}$ per 50 ms cycle, preventing accidental full-throttle crashes.
* **Transmitter Override Priority:** In accordance with standard aerospace protocols, human pilot input always outranks autonomous software. Touching any manual joystick stick immediately breaks the autonomous state machine and hands manual throttle and attitude control to the operator.
* **Watchdog & Communication Failsafe:** If the USB serial link between the Raspberry Pi and ESP32 drops for $>500\text{ ms}$, the ESP32 automatically levels the quadcopter and executes a controlled descent followed by motor cutoff.

---

## 8. Project Implementation Plan & Milestones

| Milestone | Phase / Task Description | Deliverables |
| :--- | :--- | :--- |
| **Milestone 1** | **Firmware Adaptation & Serial Bridge** | Updated ESP32 firmware with BMP-180, SG90 servo, and bidirectional serial packet parser |
| **Milestone 2** | **Hardware Mounting & Electrical Integration** | Raspberry Pi mounted with UBEC 5V power, downward camera secured, servo drop latch installed |
| **Milestone 3** | **ROS 2 Humble Workspace Setup** | Development of `esp32_bridge`, `joy_teleop`, and `mission_node` packages |
| **Milestone 4** | **Bench Testing (Props OFF)** | Verification of serial telemetry, joystick override, takeoff ramp, and servo actuation on test bench |
| **Milestone 5** | **Tethered Flight & Sensor Tuning** | Altitude PID tuning and vertical climb validation on physical safety tether |
| **Milestone 6** | **Full Mission Autonomous Demo** | Final untethered autonomous takeoff, payload drop, precision landing, and project viva presentation |

---

## 9. Expected Outcomes & Deliverables

1. **Fully Integrated UAV Prototype:** A physical quadcopter capable of autonomous indoor flight without GPS.
2. **Open-Source ROS 2 Package:** Well-documented, clean ROS 2 Humble workspace ready for evaluation.
3. **Comprehensive Project Report & Video Demonstration:** High-definition video showing the complete autonomous mission sequence and live telemetry monitoring.

---
*Submitted for evaluation and course project approval.*
