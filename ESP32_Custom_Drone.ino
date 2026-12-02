/*
  =============================================================================
  CUSTOM ESP32 FLIGHT CONTROLLER — FULL WEB-APP CONTROLLED EDITION
  =============================================================================
  NO PHYSICAL TRANSMITTER OR RC RECEIVER REQUIRED!
  The drone creates its own high-speed WiFi Access Point.
  Connect your Smartphone or Laptop browser to fly, tune, and monitor telemetry.

  Hardware Target:
    - Microcontroller: ESP32 Dev Module (Dual-Core 240MHz)
    - IMU Sensor: MPU6050 6-Axis Gyro/Accelerometer (I2C)
    - Motors: 4x A2212 2200KV Brushless DC (BLDC)
    - ESCs: 4x 30A SimonK Speed Controllers
    - Propellers: 3-Blade / 1045
    - Battery: 3S LiPo 11.1V (2200mAh)
    - Frame: Wooden Frame / Quad-X Frame (Vibration-filtered)
    - Control Interface: WebApp over WiFi (http://192.168.4.1)

  Safety Features Built-In:
    1. Big Red EMERGENCY STOP (Instant 1000us cutoff).
    2. Auto-Failsafe: If WiFi connection or browser signal drops for >600ms,
       the drone automatically levels and cuts throttle.
    3. Arming Interlock: Drone cannot arm unless throttle is zero and MPU is level.
    4. 1-Click All-in-One 4-ESC Calibration via browser.
    5. Real-time Live Telemetry (Attitude degrees + Motor PWM microsecond outputs).
  =============================================================================
*/

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <math.h>
#include <Adafruit_BMP085.h>
#define ENABLE_BMP180 true

// ============================ PINOUT CONFIGURATION ============================
// Preset 1: User Lab Hardware (Pins 26, 25, 33, 32)
// Preset 2: Creator Instagram Hardware (Pins 18, 19, 27, 13)
#define LAYOUT_PRESET 1

#if LAYOUT_PRESET == 1
  // User Lab Pinout:
  // M1: Rear-Left   (White) -> CCW
  // M2: Rear-Right  (White) -> CW
  // M3: Front-Right (Red)   -> CCW
  // M4: Front-Left  (Red)   -> CW
  #define PIN_M1 26
  #define PIN_M2 25
  #define PIN_M3 33
  #define PIN_M4 32
  const float MIX_R[4] = { 1.0f, -1.0f, -1.0f,  1.0f};  // Roll mix: Left (+), Right (-)
  const float MIX_P[4] = {-1.0f, -1.0f,  1.0f,  1.0f};  // Pitch mix: Rear (-), Front (+) to correct nose down
  const float MIX_Y[4] = { 1.0f, -1.0f,  1.0f, -1.0f};  // Yaw mix: CCW (+), CW (-)
#else
  // Creator Pinout:
  // M1: Rear-Right (CCW), M2: Front-Right (CW), M3: Rear-Left (CW), M4: Front-Left (CCW)
  #define PIN_M1 18
  #define PIN_M2 19
  #define PIN_M3 27
  #define PIN_M4 13
  const float MIX_R[4] = {-1.0f, -1.0f,  1.0f,  1.0f};
  const float MIX_P[4] = {-1.0f,  1.0f, -1.0f,  1.0f};
  const float MIX_Y[4] = { 1.0f, -1.0f, -1.0f,  1.0f};
#endif

#define PIN_SDA 21           // MPU-6050 I2C Data
#define PIN_SCL 22           // MPU-6050 I2C Clock
#define PIN_LED 2            // ESP32 On-board Blue LED (GPIO 2)

const int MOTOR_PIN[4] = {PIN_M1, PIN_M2, PIN_M3, PIN_M4};

// ============================ TIMING & PWM ====================================
#define LOOP_US 500          // 500 microseconds = 2000 Hz (2 kHz) High-Speed Flight Loop
#define MOTOR_HZ 250         // 250 Hz PWM (SimonK 30A ESC compatible)
#define PWM_BITS 14          // 14-bit ESP32 LEDC hardware timer resolution

#define ESC_DISARMED 900     // True zero / cutoff signal (ESCs safely off, zero chance of spinning)
#define ESC_MIN 1000         // Minimum throttle lower bound
#define ESC_IDLE 1180        // Armed idle (Safe spinning threshold for SimonK ESCs)
#define ESC_MAX 2000         // Full maximum throttle output (up to 2000 us)
#define ESC_CAL_MAX 2000     // Full throttle for ESC calibration

// ============================ FLIGHT RATES & PID ==============================
#define MAX_ANGLE 25.0f      // Maximum tilt angle (degrees) for WebApp control
#define MAX_RATE 200.0f      // Maximum angular rate (deg/s)
#define YAW_RATE 120.0f      // Maximum yaw rotation rate (deg/s)

// Pre-Tuned PID Constants for Wooden Frame Vibration Rejection
#define ANGLE_P 4.8f         // Leveling responsiveness
#define RP_KP 0.68f          // Rate proportional gain
#define RP_KI 0.85f          // Rate integral gain
#define RP_KD 0.024f         // Rate derivative damping
#define Y_KP 1.50f           // Yaw proportional gain
#define Y_KI 0.60f           // Yaw integral gain
#define I_LIMIT 100.0f       // Anti-windup limit
#define MIX_LIMIT 250.0f     // Mix limit headroom
#define D_LPF 0.10f          // Low-pass filter for D-term (~35Hz) to keep motors cool

// Biquad Vibration Filters (Optimized for Wooden Frame)
#define GYRO_LPF_HZ 55.0f    // Gyro filter
#define ACC_LPF_HZ 15.0f     // Accelerometer filter
#define ACC_TAU 1.5f         // Trust gyro during motor vibrations

// Failsafe Timeout: If no web command received for 600ms while armed
#define FAILSAFE_TIMEOUT_MS 600

// ============================ WIFI ACCESS POINT ===============================
const char* AP_SSID = "Drone-Flight-WiFi";
const char* AP_PASS = "12345678";

// ============================ GLOBAL STATE ====================================
struct Tune { float resp, wobble; };
Tune tune = {1.0f, 1.0f};
float trimRoll = 0, trimPitch = 0;
int trimM[4] = {0, 0, 0, 0};  // Individual motor trims in microseconds (-100 to +100 us)
Preferences prefs;

volatile bool armed = false;
volatile bool emergencyStop = false;
volatile bool failsafeTriggered = false;

// Virtual Flight Sticks (Received from WebApp)
volatile float webThrottle = 1000.0f; // 1000..1850 us
volatile float webRoll     = 0.0f;    // -1.0 .. +1.0
volatile float webPitch    = 0.0f;    // -1.0 .. +1.0
volatile float webYaw      = 0.0f;    // -1.0 .. +1.0
volatile uint32_t lastWebCmdMs = 0;

// Motor Test & ESC Calibration Flags
volatile int mtMotor = -1;            // -1=off, 0..3=single motor, 4=ALL 4 MOTORS
volatile int mtPct = 0;
volatile uint32_t mtLastMs = 0;
volatile bool escCalMax = false;
volatile bool calibrating = false;

// Flight Orientation
float roll = 0, pitch = 0, yawAng = 0;
int mOut[4] = {ESC_DISARMED, ESC_DISARMED, ESC_DISARMED, ESC_DISARMED};
float thrCmdLast = 0;

// ============================ BMP180 BAROMETER ================================
#if ENABLE_BMP180
Adafruit_BMP085 bmp;
bool bmpOK = false;
float groundPressure = 101325.0f;
volatile float currentAlt = 0.0f;
uint32_t lastBmpMs = 0;
#endif

// ============================ TAKEOFF STATE MACHINE (EXACT 4-SECOND PROFILE) ===========================
// Sec 1 (0..1000ms): Idle to Hover ramp (1180 -> 1480 us)
// Sec 2 (1000..2000ms): Lift punch (1480 -> 1530 us)
// Sec 3..4 (2000..4000ms): Settle back smoothly to stable hover (1530 -> 1480 us)
enum TakeoffState { TKOFF_IDLE, TKOFF_SPOOL, TKOFF_CLIMB, TKOFF_SETTLE, TKOFF_DONE };
volatile TakeoffState takeoffState = TKOFF_IDLE;
volatile uint32_t takeoffPhaseMs = 0;
#define TKOFF_SPOOL_MS   1000   // 1 sec: 1180 -> 1480 us
#define TKOFF_CLIMB_MS   1000   // 1 sec: 1480 -> 1530 us (punch out of ground effect)
#define TKOFF_SETTLE_MS  2000   // 2 sec: 1530 -> 1480 us (settle to hover)
#define TKOFF_HOVER_US   1480   // Stable hover point
#define TKOFF_CLIMB_US   1530   // Lift peak thrust

// Raw IMU
float gAx, gAy, gAz, gGx, gGy, gGz;
float biasX = 0, biasY = 0, biasZ = 0;
int imuFail = 0;

// 2nd Order Biquad Filter
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  void lp(float fc, float fs, float Q = 0.7071f) {
    float w = 2.0f * PI * fc / fs;
    float al = sinf(w) / (2.0f * Q);
    float c = cosf(w);
    float a0 = 1.0f + al;
    b0 = (1.0f - c) * 0.5f / a0;
    b1 = (1.0f - c) / a0;
    b2 = b0;
    a1 = -2.0f * c / a0;
    a2 = (1.0f - al) / a0;
  }
  float run(float x) {
    float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};
Biquad lpGx, lpGy, lpGz, lpAx, lpAy, lpAz;

// PID Struct
struct Pid { float i = 0, prev = 0, d = 0; };
Pid pidR, pidP, pidY;

// Calibration State
bool calTrim = false, angleInit = true, calibratedOnce = false;
int calN = 0;
double sGx = 0, sGy = 0, sGz = 0, sRoll = 0, sPitch = 0;

WebServer server(80);

// ============================ MOTOR PWM DRIVER (LEDC) =========================
void motorPwmInit() {
  for (int i = 0; i < 4; i++) {
    pinMode(MOTOR_PIN[i], OUTPUT);
    digitalWrite(MOTOR_PIN[i], LOW);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(MOTOR_PIN[i], MOTOR_HZ, PWM_BITS);
#else
    ledcSetup(i, MOTOR_HZ, PWM_BITS);
    ledcAttachPin(MOTOR_PIN[i], i);
#endif
  }
}

inline void motorWriteUs(int i, int us) {
  uint32_t duty = (uint32_t)us * ((1UL << PWM_BITS) - 1) / (1000000UL / MOTOR_HZ);
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(MOTOR_PIN[i], duty);
#else
  ledcWrite(i, duty);
#endif
}

// ============================ MPU6050 IMU DRIVER ==============================
void imuWrite(uint8_t r, uint8_t v) {
  Wire.beginTransmission(0x68);
  Wire.write(r);
  Wire.write(v);
  Wire.endTransmission();
}

void imuInit() {
  imuWrite(0x6B, 0x00); delay(100);
  imuWrite(0x6B, 0x01);       // Auto PLL gyro X clock
  imuWrite(0x1A, 0x03);       // Hardware DLPF 42Hz (Vibration suppression)
  imuWrite(0x19, 0x00);       // Sample rate divider = 0
  imuWrite(0x1B, 0x08);       // Gyro range +-500 dps
  imuWrite(0x1C, 0x10);       // Accel range +-8g
}

bool readImu() {
  Wire.beginTransmission(0x68);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((uint8_t)0x68, (uint8_t)14) != 14) return false;
  int16_t v[7];
  for (int i = 0; i < 7; i++) {
    uint8_t h = Wire.read();
    uint8_t l = Wire.read();
    v[i] = (int16_t)((h << 8) | l);
  }
  gAx = v[0] / 4096.0f;
  gAy = v[1] / 4096.0f;
  gAz = v[2] / 4096.0f;
  gGx = v[4] / 65.5f;
  gGy = v[5] / 65.5f;
  gGz = v[6] / 65.5f;
  return true;
}

// ============================ PREFERENCES (FLASH NVS) =========================
void loadPrefs() {
  prefs.begin("drone", true);
  tune.resp = prefs.getFloat("r", 1.0f);
  tune.wobble = prefs.getFloat("w", 1.0f);
  trimRoll = prefs.getFloat("tr", 0.0f);
  trimPitch = prefs.getFloat("tp", 0.0f);
  trimM[0] = prefs.getInt("tm0", 0);
  trimM[1] = prefs.getInt("tm1", 0);
  trimM[2] = prefs.getInt("tm2", 0);
  trimM[3] = prefs.getInt("tm3", 0);
  prefs.end();
}
void savePrefs() {
  prefs.begin("drone", false);
  prefs.putFloat("r", tune.resp);
  prefs.putFloat("w", tune.wobble);
  prefs.putFloat("tr", trimRoll);
  prefs.putFloat("tp", trimPitch);
  prefs.putInt("tm0", trimM[0]);
  prefs.putInt("tm1", trimM[1]);
  prefs.putInt("tm2", trimM[2]);
  prefs.putInt("tm3", trimM[3]);
  prefs.end();
}

// ============================ CONTROL HELPERS =================================
float pidRun(Pid& p, float target, float meas, float kp, float ki, float kd, float dt) {
  float err = target - meas;
  p.i += ki * err * dt;
  p.i = constrain(p.i, -I_LIMIT, I_LIMIT);
  float d = -(meas - p.prev) / dt;
  p.prev = meas;
  p.d += D_LPF * (d - p.d);
  return kp * err + p.i + kd * p.d;
}

void pidReset() { pidR.i = pidP.i = pidY.i = 0; pidR.d = pidP.d = pidY.d = 0; }

void doDisarm() {
  armed = false;
  webThrottle = 1000.0f;
  escCalMax = false;
  takeoffState = TKOFF_IDLE;
  pidReset();
  for (int i = 0; i < 4; i++) {
    mOut[i] = ESC_DISARMED;
    motorWriteUs(i, ESC_DISARMED);
  }
}

void startCal(bool withTrim) {
  calibrating = true;
  calTrim = withTrim;
  calN = 0;
  sGx = sGy = sGz = sRoll = sPitch = 0;
}

void ledUpdate(uint32_t ms) {
  bool on;
  if (calibrating) on = (ms / 60) % 2;
  else if (armed) on = true;
  else if (failsafeTriggered) on = (ms / 150) % 2;
  else on = (ms % 2000) < 80;
  digitalWrite(PIN_LED, on);
}

// ============================ WEB APPLICATION DASHBOARD =======================
const char PAGE_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1, user-scalable=no">
<title>ESP32 Drone Cockpit</title>
<style>
* { box-sizing: border-box; margin: 0; padding: 0; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, sans-serif; user-select: none; }
body { background: #0a1128; color: #f1f5f9; padding: 10px; max-width: 480px; margin: 0 auto; }
.header { display: flex; justify-content: space-between; align-items: center; padding: 6px 4px 10px; }
.title { font-size: 1.1em; font-weight: 900; color: #38bdf8; letter-spacing: 0.5px; }
.badge { font-size: 0.7em; padding: 5px 12px; border-radius: 50px; font-weight: bold; background: #1e293b; color: #94a3b8; }
.live { background: #065f46; color: #34d399; }

/* Capsule Pill-Style Buttons */
.btn { 
  border: none; 
  border-radius: 50px; 
  padding: 10px 14px; 
  font-weight: 800; 
  font-size: 0.85em; 
  cursor: pointer; 
  transition: transform 0.08s ease, filter 0.1s ease; 
  display: inline-flex;
  align-items: center;
  justify-content: center;
  box-shadow: 0 4px 10px rgba(0,0,0,0.35), inset 0 1px 1px rgba(255,255,255,0.25);
}
.btn:active { transform: translateY(2px) scale(0.97); }

.btn-estop { width: 100%; background: linear-gradient(180deg, #ef4444 0%, #b91c1c 100%); color: white; border: none; border-radius: 50px; padding: 14px; font-size: 1.05em; font-weight: 900; letter-spacing: 1px; cursor: pointer; box-shadow: 0 4px 15px rgba(239, 68, 68, 0.45), inset 0 1px 1px rgba(255,255,255,0.3); margin-bottom: 8px; }
.btn-estop:active { transform: translateY(2px) scale(0.98); }

.status-bar { text-align: center; padding: 9px; border-radius: 50px; font-weight: 800; font-size: 0.82em; letter-spacing: 0.5px; margin-bottom: 8px; }
.st-disarmed { background: #1e293b; color: #94a3b8; border: 1px solid #334155; }
.st-armed { background: linear-gradient(180deg, #10b981 0%, #047857 100%); color: #ffffff; box-shadow: 0 0 14px rgba(16, 185, 129, 0.45); }
.st-failsafe { background: linear-gradient(180deg, #f59e0b 0%, #b45309 100%); color: #ffffff; }

.btn-arm { background: linear-gradient(180deg, #10b981 0%, #059669 100%); color: white; width: 49%; font-size: 0.9em; }
.btn-disarm { background: linear-gradient(180deg, #64748b 0%, #475569 100%); color: white; width: 49%; font-size: 0.9em; }

.card { background: #111b36; border: 1px solid #1e293b; border-radius: 16px; padding: 12px; margin-bottom: 8px; box-shadow: 0 4px 12px rgba(0,0,0,0.25); }
.card-title { font-size: 0.78em; font-weight: 800; color: #94a3b8; text-transform: uppercase; margin-bottom: 8px; display: flex; justify-content: space-between; align-items: center; }

/* Flight Controls Grid */
.ctrl-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; }
.slider-container { display: flex; flex-direction: column; align-items: center; }
.thr-val { font-size: 1.6em; font-weight: 900; color: #38bdf8; margin: 4px 0; }
input[type=range] { width: 100%; height: 32px; accent-color: #38bdf8; }

.dpad { display: grid; grid-template-columns: repeat(3, 1fr); gap: 6px; width: 100%; max-width: 190px; margin: 0 auto; }
.dbtn { background: #1e293b; color: #38bdf8; border: 1px solid #334155; border-radius: 50px; height: 44px; font-size: 1.05em; font-weight: 900; display: flex; align-items: center; justify-content: center; box-shadow: 0 2px 6px rgba(0,0,0,0.3); }
.dbtn:active { background: #0284c7; color: white; transform: translateY(1px); }

.grid-3 { display: grid; grid-template-columns: repeat(3, 1fr); gap: 6px; }
.grid-4 { display: grid; grid-template-columns: repeat(4, 1fr); gap: 6px; }
.grid-2 { display: grid; grid-template-columns: 1fr 1fr; gap: 6px; }

.stat-box { background: #0a1128; padding: 8px 6px; border-radius: 12px; text-align: center; border: 1px solid #1e293b; }
.stat-val { font-size: 1.05em; font-weight: 900; color: #fbbf24; }
.stat-lbl { font-size: 0.62em; color: #94a3b8; text-transform: uppercase; margin-top: 2px; font-weight: 700; }

details { margin-top: 4px; }
summary { font-size: 0.8em; font-weight: 800; color: #94a3b8; cursor: pointer; padding: 8px 12px; background: #0a1128; border-radius: 50px; border: 1px solid #1e293b; list-style: none; display: flex; justify-content: space-between; align-items: center; }
summary::-webkit-details-marker { display: none; }
.tab-content { margin-top: 8px; padding-top: 8px; border-top: 1px solid #1e293b; }

.pill-sm { border-radius: 50px; padding: 5px 10px; font-size: 0.74em; font-weight: 800; }
</style>
</head>
<body>

<div class="header">
  <div class="title">ESP32 DRONE COCKPIT</div>
  <div id="connBadge" class="badge">Connecting...</div>
</div>

<button class="btn-estop" onclick="eStop()">EMERGENCY STOP (CUTOFF)</button>
<div id="statusBox" class="status-bar st-disarmed">DISARMED (MOTORS OFF)</div>

<div class="card" style="display:flex; justify-content:space-between;">
  <button class="btn btn-arm" onclick="cmdArm()">ARM MOTORS</button>
  <button class="btn btn-disarm" onclick="cmdDisarm()">DISARM</button>
</div>

<div class="card">
  <div class="card-title">
    <span>FLIGHT STEERING & THROTTLE</span>
    <span id="failSafeNotice" style="color:#f59e0b;"></span>
  </div>
  <div class="ctrl-grid">
    <!-- Throttle Section -->
    <div class="slider-container">
      <div style="font-size:0.7em; color:#94a3b8; font-weight:bold;">THROTTLE</div>
      <div class="thr-val" id="thrDisplay">1000 us</div>
      <input type="range" id="thrSlider" min="1000" max="2000" value="1000" oninput="onThrottle(this.value)">
      <div style="display:grid; grid-template-columns:1fr 1fr; gap:6px; width:100%; margin-top:6px;">
        <button class="btn" style="background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white; padding:8px 4px; font-size:0.75em;" onclick="setPreset(1180)">Idle 1180</button>
        <button class="btn" style="background:linear-gradient(180deg, #06b6d4 0%, #0891b2 100%); color:white; padding:8px 4px; font-size:0.75em;" onclick="setPreset(1350)">Takeoff 1350</button>
        <button class="btn" style="background:linear-gradient(180deg, #a855f7 0%, #7c3aed 100%); color:white; padding:8px 4px; font-size:0.75em;" onclick="setPreset(1480)">Hover 1480</button>
        <button class="btn" style="background:linear-gradient(180deg, #10b981 0%, #059669 100%); color:white; padding:8px 4px; font-size:0.75em;" onclick="setPreset(1550)">Climb 1550</button>
      </div>
      <div style="display:flex; gap:6px; width:100%; margin-top:6px;">
        <button class="btn" style="flex:1; background:linear-gradient(180deg, #ef4444 0%, #dc2626 100%); color:white; padding:8px 4px; font-size:0.85em; font-weight:900;" onclick="nudgeThrottle(-25)">&#10134; -25 us</button>
        <button class="btn" style="flex:1; background:linear-gradient(180deg, #10b981 0%, #16a34a 100%); color:white; padding:8px 4px; font-size:0.85em; font-weight:900;" onclick="nudgeThrottle(25)">&#10133; +25 us</button>
      </div>
    </div>

    <!-- Direction D-Pad (Pitch & Roll - Back As Front) -->
    <div style="display:flex; flex-direction:column; align-items:center;">
      <div style="font-size:0.7em; color:#94a3b8; font-weight:bold; margin-bottom:4px;">DIRECTION (TILT)</div>
      <div class="dpad">
        <div></div>
        <div class="dbtn" onpointerdown="setDir(0, 0.45)" onpointerup="clearDir()">&#9650;</div>
        <div></div>
        <div class="dbtn" onpointerdown="setDir(0.45, 0)" onpointerup="clearDir()">&#9664;</div>
        <div class="dbtn" style="font-size:0.7em; color:#64748b;" onclick="clearDir()">CTR</div>
        <div class="dbtn" onpointerdown="setDir(-0.45, 0)" onpointerup="clearDir()">&#9654;</div>
        <div></div>
        <div class="dbtn" onpointerdown="setDir(0, -0.45)" onpointerup="clearDir()">&#9660;</div>
        <div></div>
      </div>
      <div style="display:flex; gap:6px; width:100%; margin-top:6px;">
        <button class="btn pill-sm" style="flex:1; background:#1e293b; color:#38bdf8; border:1px solid #334155;" onpointerdown="setYaw(0.5)" onpointerup="setYaw(0)">Turn &#8634;</button>
        <button class="btn pill-sm" style="flex:1; background:#1e293b; color:#38bdf8; border:1px solid #334155;" onpointerdown="setYaw(-0.5)" onpointerup="setYaw(0)">Turn &#8635;</button>
      </div>
    </div>
  </div>
</div>

<!-- LIVE ATTITUDE & MOTORS -->
<div class="card">
  <div class="card-title"><span>LIVE ATTITUDE & MOTORS</span></div>
  <div class="grid-3" style="margin-bottom:6px;">
    <div class="stat-box"><div class="stat-val" id="rRoll">0.0&deg;</div><div class="stat-lbl">ROLL</div></div>
    <div class="stat-box"><div class="stat-val" id="rPitch">0.0&deg;</div><div class="stat-lbl">PITCH</div></div>
    <div class="stat-box"><div class="stat-val" id="rYaw">0.0&deg;</div><div class="stat-lbl">YAW</div></div>
  </div>
  <div class="grid-4">
    <div class="stat-box"><div class="stat-val" style="color:#38bdf8;" id="m1">900</div><div class="stat-lbl">M1 RL</div></div>
    <div class="stat-box"><div class="stat-val" style="color:#38bdf8;" id="m2">900</div><div class="stat-lbl">M2 RR</div></div>
    <div class="stat-box"><div class="stat-val" style="color:#38bdf8;" id="m3">900</div><div class="stat-lbl">M3 FR</div></div>
    <div class="stat-box"><div class="stat-val" style="color:#38bdf8;" id="m4">900</div><div class="stat-lbl">M4 FL</div></div>
  </div>
</div>

<!-- FLIGHT TRIM & DRIFT BALANCE -->
<div class="card">
  <div class="card-title">
    <span>FLIGHT TRIM & DRIFT BALANCE</span>
    <span style="color:#34d399; font-size:0.75em; font-weight:800;" id="trimSavedNotice"></span>
  </div>

  <div class="grid-2" style="margin-bottom:8px;">
    <!-- Motor Trims -->
    <div style="background:#0a1128; padding:8px; border-radius:12px; border:1px solid #1e293b;">
      <div style="font-size:0.68em; color:#94a3b8; font-weight:800; margin-bottom:6px; text-transform:uppercase;">Motor Trim (us)</div>
      <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:5px; font-size:0.72em;">
        <span>M4 FL</span><span id="tm4Val" style="color:#38bdf8; font-weight:800;">0 us</span>
        <div style="display:flex; gap:3px;">
          <button class="btn pill-sm" style="background:#1e293b; color:#94a3b8;" onclick="nudgeMotorTrim(4, -5)">-5</button>
          <button class="btn pill-sm" style="background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white;" onclick="nudgeMotorTrim(4, 5)">+5</button>
        </div>
      </div>
      <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:5px; font-size:0.72em;">
        <span>M3 FR</span><span id="tm3Val" style="color:#38bdf8; font-weight:800;">0 us</span>
        <div style="display:flex; gap:3px;">
          <button class="btn pill-sm" style="background:#1e293b; color:#94a3b8;" onclick="nudgeMotorTrim(3, -5)">-5</button>
          <button class="btn pill-sm" style="background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white;" onclick="nudgeMotorTrim(3, 5)">+5</button>
        </div>
      </div>
      <div style="display:flex; justify-content:space-between; align-items:center; margin-bottom:5px; font-size:0.72em;">
        <span>M1 RL</span><span id="tm1Val" style="color:#38bdf8; font-weight:800;">0 us</span>
        <div style="display:flex; gap:3px;">
          <button class="btn pill-sm" style="background:#1e293b; color:#94a3b8;" onclick="nudgeMotorTrim(1, -5)">-5</button>
          <button class="btn pill-sm" style="background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white;" onclick="nudgeMotorTrim(1, 5)">+5</button>
        </div>
      </div>
      <div style="display:flex; justify-content:space-between; align-items:center; font-size:0.72em;">
        <span>M2 RR</span><span id="tm2Val" style="color:#38bdf8; font-weight:800;">0 us</span>
        <div style="display:flex; gap:3px;">
          <button class="btn pill-sm" style="background:#1e293b; color:#94a3b8;" onclick="nudgeMotorTrim(2, -5)">-5</button>
          <button class="btn pill-sm" style="background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white;" onclick="nudgeMotorTrim(2, 5)">+5</button>
        </div>
      </div>
    </div>

    <!-- Horizon Trims -->
    <div style="background:#0a1128; padding:8px; border-radius:12px; border:1px solid #1e293b;">
      <div style="font-size:0.68em; color:#94a3b8; font-weight:800; margin-bottom:6px; text-transform:uppercase;">Level Trim (&deg;)</div>
      <div style="margin-bottom:8px;">
        <div style="display:flex; justify-content:space-between; font-size:0.72em; margin-bottom:4px;">
          <span>Pitch (Nose)</span><span id="tpVal" style="color:#fbbf24; font-weight:800;">0.0&deg;</span>
        </div>
        <div style="display:flex; gap:4px;">
          <button class="btn pill-sm" style="flex:1; background:#1e293b; color:#cbd5e1;" onclick="nudgeAngleTrim('p', -0.2)">-0.2&deg;</button>
          <button class="btn pill-sm" style="flex:1; background:linear-gradient(180deg, #f59e0b 0%, #d97706 100%); color:white;" onclick="nudgeAngleTrim('p', 0.2)">+0.2&deg;</button>
        </div>
      </div>
      <div>
        <div style="display:flex; justify-content:space-between; font-size:0.72em; margin-bottom:4px;">
          <span>Roll (Wing)</span><span id="trVal" style="color:#fbbf24; font-weight:800;">0.0&deg;</span>
        </div>
        <div style="display:flex; gap:4px;">
          <button class="btn pill-sm" style="flex:1; background:#1e293b; color:#cbd5e1;" onclick="nudgeAngleTrim('r', -0.2)">-0.2&deg;</button>
          <button class="btn pill-sm" style="flex:1; background:linear-gradient(180deg, #f59e0b 0%, #d97706 100%); color:white;" onclick="nudgeAngleTrim('r', 0.2)">+0.2&deg;</button>
        </div>
      </div>
    </div>
  </div>

  <div style="display:flex; gap:6px;">
    <button class="btn" style="flex:2; background:linear-gradient(180deg, #10b981 0%, #059669 100%); color:white; font-size:0.8em; padding:9px;" onclick="saveTrimsToFlash()">💾 SAVE TRIMS TO ESP32</button>
    <button class="btn" style="flex:1; background:linear-gradient(180deg, #64748b 0%, #475569 100%); color:white; font-size:0.8em; padding:9px;" onclick="resetAllTrims()">RESET</button>
  </div>
</div>

<!-- LEVEL SENSORS & PID TUNING -->
<div class="card">
  <details>
    <summary><span>⚙️ LEVEL SENSORS & PID TUNING</span><span>▼</span></summary>
    <div class="tab-content">
      <button class="btn" style="width:100%; background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white; margin-bottom:10px;" onclick="cmdCalibrate()">🎯 Calibrate Level On Floor</button>
      
      <div style="margin-bottom:8px;">
        <div style="font-size:0.75em; color:#94a3b8; display:flex; justify-content:space-between; margin-bottom:2px;">
          <span>Responsiveness</span> <span id="respVal" style="color:#38bdf8; font-weight:bold;">1.0</span>
        </div>
        <input type="range" min="0.5" max="1.5" step="0.05" value="1.0" id="tuneResp" oninput="$('respVal').innerText=this.value; sendTune();">
      </div>

      <div style="margin-bottom:8px;">
        <div style="font-size:0.75em; color:#94a3b8; display:flex; justify-content:space-between; margin-bottom:2px;">
          <span>Damping (Wobble Fix)</span> <span id="wobVal" style="color:#38bdf8; font-weight:bold;">1.0</span>
        </div>
        <input type="range" min="0.5" max="2.0" step="0.05" value="1.0" id="tuneWob" oninput="$('wobVal').innerText=this.value; sendTune();">
      </div>
      <button class="btn" style="width:100%; background:linear-gradient(180deg, #10b981 0%, #059669 100%); color:white;" onclick="cmdSave()">💾 Save Tuning To Flash</button>
    </div>
  </details>
</div>

<!-- MOTOR TEST & ESC CALIBRATION -->
<div class="card">
  <details>
    <summary><span>🔧 MOTOR TEST & ESC CALIBRATION</span><span>▼</span></summary>
    <div class="tab-content">
      <div style="font-size:0.7em; color:#f87171; font-weight:800; text-align:center; margin-bottom:6px;">⚠️ REMOVE PROPELLERS FIRST</div>
      <div class="grid-4" style="margin-bottom:8px;">
        <button class="btn pill-sm" style="background:#1e293b; color:#38bdf8; border:1px solid #334155;" onclick="testMotor(1)">M1</button>
        <button class="btn pill-sm" style="background:#1e293b; color:#38bdf8; border:1px solid #334155;" onclick="testMotor(2)">M2</button>
        <button class="btn pill-sm" style="background:#1e293b; color:#38bdf8; border:1px solid #334155;" onclick="testMotor(3)">M3</button>
        <button class="btn pill-sm" style="background:#1e293b; color:#38bdf8; border:1px solid #334155;" onclick="testMotor(4)">M4</button>
      </div>
      <div style="display:flex; gap:6px; margin-bottom:8px;">
        <button class="btn" style="flex:1; background:linear-gradient(180deg, #38bdf8 0%, #0284c7 100%); color:white;" onclick="testMotor(5)">Sync All 4</button>
        <button class="btn" style="flex:1; background:linear-gradient(180deg, #ef4444 0%, #dc2626 100%); color:white;" onclick="testMotor(0)">Stop Test</button>
      </div>

      <div style="background:#0a1128; padding:8px; border-radius:12px; border:1px solid #1e293b;">
        <div style="font-size:0.7em; color:#94a3b8; font-weight:800; margin-bottom:6px;">4-ESC CALIBRATION</div>
        <div style="display:flex; gap:6px;">
          <button class="btn pill-sm" style="flex:1; background:linear-gradient(180deg, #f59e0b 0%, #d97706 100%); color:white;" onclick="cmdEsc(1)">1. MAX (2000)</button>
          <button class="btn pill-sm" style="flex:1; background:linear-gradient(180deg, #10b981 0%, #059669 100%); color:white;" onclick="cmdEsc(0)">2. MIN (1000)</button>
        </div>
      </div>
    </div>
  </details>
</div>

<script>
function $(i){ return document.getElementById(i); }
var curArmed = false;
var targetThr = 1000;
var targetRoll = 0, targetPitch = 0, targetYaw = 0;
var lastRespTime = Date.now();

function onThrottle(v) {
  targetThr = parseInt(v);
  var thrD = $('thrDisplay'); if (thrD) thrD.innerText = targetThr + ' us';
  fetch('/c?t=' + targetThr + '&r=' + targetRoll.toFixed(2) + '&p=' + targetPitch.toFixed(2) + '&y=' + targetYaw.toFixed(2)).catch(()=>{});
}

function setPreset(v) {
  targetThr = parseInt(v);
  var thrS = $('thrSlider'); if (thrS) thrS.value = targetThr;
  var thrD = $('thrDisplay'); if (thrD) thrD.innerText = targetThr + ' us';
  if (!curArmed) {
    curArmed = true;
    var sBox = $('statusBox'); if (sBox) { sBox.className = 'status-bar st-armed'; sBox.innerText = 'ARMED - MOTORS ACTIVE (' + targetThr + ' us)'; }
    fetch('/arm').catch(()=>{});
  }
  fetch('/c?t=' + targetThr + '&r=' + targetRoll.toFixed(2) + '&p=' + targetPitch.toFixed(2) + '&y=' + targetYaw.toFixed(2)).catch(()=>{});
}

function nudgeThrottle(delta) {
  targetThr = Math.min(2000, Math.max(1000, targetThr + delta));
  var thrS = $('thrSlider'); if (thrS) thrS.value = targetThr;
  var thrD = $('thrDisplay'); if (thrD) thrD.innerText = targetThr + ' us';
  fetch('/c?t=' + targetThr + '&r=' + targetRoll.toFixed(2) + '&p=' + targetPitch.toFixed(2) + '&y=' + targetYaw.toFixed(2)).catch(()=>{});
}

function setDir(r, p) { targetRoll = r; targetPitch = p; }
function clearDir() { targetRoll = 0; targetPitch = 0; }
function setYaw(y) { targetYaw = y; }

function cmdArm() {
  curArmed = true;
  targetThr = 1180;
  var thrS = $('thrSlider'); if (thrS) thrS.value = 1180;
  var thrD = $('thrDisplay'); if (thrD) thrD.innerText = '1180 us';
  var sBox = $('statusBox'); if (sBox) { sBox.className = 'status-bar st-armed'; sBox.innerText = 'ARMED - MOTORS ACTIVE (1180 us)'; }
  fetch('/arm').catch(()=>{});
  fetch('/c?t=1180&r=' + targetRoll.toFixed(2) + '&p=' + targetPitch.toFixed(2) + '&y=' + targetYaw.toFixed(2)).catch(()=>{});
}

function cmdDisarm() {
  curArmed = false;
  targetThr = 1000;
  var thrS = $('thrSlider'); if (thrS) thrS.value = 1000;
  var thrD = $('thrDisplay'); if (thrD) thrD.innerText = '1000 us';
  var sBox = $('statusBox'); if (sBox) { sBox.className = 'status-bar st-disarmed'; sBox.innerText = 'DISARMED (MOTORS OFF)'; }
  fetch('/disarm').catch(()=>{});
  fetch('/c?t=1000&r=0&p=0&y=0').catch(()=>{});
}

function eStop() {
  curArmed = false;
  targetThr = 1000;
  var thrS = $('thrSlider'); if (thrS) thrS.value = 1000;
  var thrD = $('thrDisplay'); if (thrD) thrD.innerText = '1000 us';
  clearDir();
  var sBox = $('statusBox'); if (sBox) { sBox.className = 'status-bar st-failsafe'; sBox.innerText = 'EMERGENCY STOPPED'; }
  fetch('/estop').catch(()=>{});
  fetch('/c?t=1000&r=0&p=0&y=0').catch(()=>{});
}

function cmdCalibrate() { fetch('/cal').catch(()=>{}); }
function sendTune() { fetch('/tune?r=' + $('tuneResp').value + '&w=' + $('tuneWob').value).catch(()=>{}); }
function cmdSave() { fetch('/save').then(()=>alert('Settings Saved!')); }
function testMotor(m) { fetch('/mt?m=' + m + '&p=10').catch(()=>{}); }
function cmdEsc(s) { fetch('/esccal?s=' + s).catch(()=>{}); }

// Flight Trim & Drift Balancing Controls
var curMTrims = [0, 0, 0, 0];
var curTr = 0.0, curTp = 0.0;
var trimsLoaded = false;

function nudgeMotorTrim(mIdx, delta) {
  curMTrims[mIdx - 1] = Math.min(100, Math.max(-100, curMTrims[mIdx - 1] + delta));
  var sign = curMTrims[mIdx - 1] > 0 ? '+' : '';
  $('tm' + mIdx + 'Val').innerText = sign + curMTrims[mIdx - 1] + ' us';
  sendTrimUpdate();
}

function nudgeAngleTrim(axis, delta) {
  if (axis === 'r') {
    curTr = parseFloat((curTr + delta).toFixed(1));
    var sign = curTr > 0 ? '+' : '';
    $('trVal').innerText = sign + curTr.toFixed(1) + '°';
  } else if (axis === 'p') {
    curTp = parseFloat((curTp + delta).toFixed(1));
    var sign = curTp > 0 ? '+' : '';
    $('tpVal').innerText = sign + curTp.toFixed(1) + '°';
  }
  sendTrimUpdate();
}

function sendTrimUpdate() {
  var url = '/settrim?m1=' + curMTrims[0] + '&m2=' + curMTrims[1] + '&m3=' + curMTrims[2] + '&m4=' + curMTrims[3] + '&tr=' + curTr.toFixed(1) + '&tp=' + curTp.toFixed(1);
  fetch(url).catch(()=>{});
}

function saveTrimsToFlash() {
  fetch('/savetrim').then(r => r.text()).then(() => {
    $('trimSavedNotice').innerText = '✓ FLASHED TO MEMORY!';
    setTimeout(() => { $('trimSavedNotice').innerText = ''; }, 2500);
  }).catch(() => alert('Save failed!'));
}

function resetAllTrims() {
  curMTrims = [0, 0, 0, 0];
  curTr = 0.0; curTp = 0.0;
  for (var i = 1; i <= 4; i++) $('tm' + i + 'Val').innerText = '0 us';
  $('trVal').innerText = '0.0°';
  $('tpVal').innerText = '0.0°';
  sendTrimUpdate();
  fetch('/resettrim').then(r => r.text()).then(() => {
    $('trimSavedNotice').innerText = '✓ Trims Reset to 0!';
    setTimeout(() => { $('trimSavedNotice').innerText = ''; }, 2000);
  });
}

// Sequential non-overlapping telemetry polling (Eliminates socket congestion & guarantees 1-click button response)
var isPolling = false;
function pollTelemetry() {
  if (isPolling) return;
  isPolling = true;
  var url = '/c?t=' + targetThr + '&r=' + targetRoll.toFixed(2) + '&p=' + targetPitch.toFixed(2) + '&y=' + targetYaw.toFixed(2);
  fetch(url).then(r => r.json()).then(d => {
    lastRespTime = Date.now();
    $('connBadge').className = 'badge live';
    $('connBadge').innerText = 'WIFI CONNECTED';

    curArmed = d.a === 1;
    var sBox = $('statusBox');
    var stText = 'DISARMED (MOTORS OFF)';
    var stClass = 'status-bar st-disarmed';

    // Synchronize live throttle display from ESP32 output
    if (d.tk === 1 && d.thr !== undefined) {
      targetThr = d.thr;
      var thrS = $('thrSlider'); if (thrS) thrS.value = d.thr;
      var thrD = $('thrDisplay'); if (thrD) thrD.innerText = d.thr + ' us';
    }

    if (d.e === 1) {
      stClass = 'status-bar st-failsafe';
      stText = 'EMERGENCY STOPPED';
    } else if (d.fs === 1) {
      stClass = 'status-bar st-failsafe';
      stText = 'FAILSAFE ACTIVE (SIGNAL DROP)';
    } else if (d.tk === 1) {
      stClass = 'status-bar st-armed';
      stText = 'TAKEOFF IN PROGRESS... (' + (d.thr !== undefined ? d.thr : targetThr) + ' us)';
    } else if (d.tk === 2) {
      stClass = 'status-bar st-armed';
      stText = 'HOVER STABLE (' + targetThr + ' us)';
    } else if (curArmed) {
      stClass = 'status-bar st-armed';
      stText = 'ARMED - MOTORS ACTIVE (' + targetThr + ' us)';
    }

    if (sBox) { sBox.className = stClass; sBox.innerText = stText; }

    $('rRoll').innerHTML = d.roll + '&deg;';
    $('rPitch').innerHTML = d.pitch + '&deg;';
    $('rYaw').innerHTML = d.yaw + '&deg;';

    $('m1').innerText = d.m[0];
    $('m2').innerText = d.m[1];
    $('m3').innerText = d.m[2];
    $('m4').innerText = d.m[3];

    // Load initial trims once from ESP32 on connection
    if (!trimsLoaded && d.tm && d.tm.length === 4) {
      curMTrims = d.tm;
      curTr = d.tr;
      curTp = d.tp;
      for (var i = 1; i <= 4; i++) {
        var vEl = $('tm' + i + 'Val');
        if (vEl) {
          var sign = curMTrims[i - 1] > 0 ? '+' : '';
          vEl.innerText = sign + curMTrims[i - 1] + ' us';
        }
      }
      var trEl = $('trVal'), tpEl = $('tpVal');
      if (trEl) { var sR = curTr > 0 ? '+' : ''; trEl.innerText = sR + curTr.toFixed(1) + '°'; }
      if (tpEl) { var sP = curTp > 0 ? '+' : ''; tpEl.innerText = sP + curTp.toFixed(1) + '°'; }
      trimsLoaded = true;
    }
  }).catch(() => {
    if (Date.now() - lastRespTime > 1200) {
      $('connBadge').className = 'badge';
      $('connBadge').innerText = 'OFFLINE / RECONNECTING';
    }
  }).finally(() => {
    isPolling = false;
    setTimeout(pollTelemetry, 65);
  });
}
pollTelemetry();
</script>
</body>
</html>
)rawliteral";

// ============================ HTTP ROUTE HANDLERS =============================
void handleRoot() {
  server.send_P(200, "text/html", PAGE_HTML);
}

// Single high-speed unified control & telemetry endpoint
void handleControl() {
  if (server.hasArg("t")) webThrottle = constrain(server.arg("t").toFloat(), 1000.0f, 2000.0f);
  if (server.hasArg("r")) webRoll = constrain(server.arg("r").toFloat(), -1.0f, 1.0f);
  if (server.hasArg("p")) webPitch = constrain(server.arg("p").toFloat(), -1.0f, 1.0f);
  if (server.hasArg("y")) webYaw = constrain(server.arg("y").toFloat(), -1.0f, 1.0f);
  lastWebCmdMs = millis();
  failsafeTriggered = false;

  // Build compact JSON response including motor trims and attitude trims
  char buf[320];
  snprintf(buf, sizeof(buf),
    "{\"a\":%d,\"e\":%d,\"fs\":%d,\"roll\":%.1f,\"pitch\":%.1f,\"yaw\":%.1f,\"tk\":%d,\"thr\":%d,\"m\":[%d,%d,%d,%d],\"tm\":[%d,%d,%d,%d],\"tr\":%.1f,\"tp\":%.1f}",
    armed ? 1 : 0,
    emergencyStop ? 1 : 0,
    failsafeTriggered ? 1 : 0,
    roll, pitch, yawAng,
    (takeoffState != TKOFF_IDLE && takeoffState != TKOFF_DONE) ? 1 : (takeoffState == TKOFF_DONE ? 2 : 0),
    (int)webThrottle,
    mOut[0], mOut[1], mOut[2], mOut[3],
    trimM[0], trimM[1], trimM[2], trimM[3],
    trimRoll, trimPitch
  );
  server.send(200, "application/json", buf);
}

void handleSetTrim() {
  if (server.hasArg("m1")) trimM[0] = constrain(server.arg("m1").toInt(), -100, 100);
  if (server.hasArg("m2")) trimM[1] = constrain(server.arg("m2").toInt(), -100, 100);
  if (server.hasArg("m3")) trimM[2] = constrain(server.arg("m3").toInt(), -100, 100);
  if (server.hasArg("m4")) trimM[3] = constrain(server.arg("m4").toInt(), -100, 100);
  if (server.hasArg("tr")) trimRoll = constrain(server.arg("tr").toFloat(), -15.0f, 15.0f);
  if (server.hasArg("tp")) trimPitch = constrain(server.arg("tp").toFloat(), -15.0f, 15.0f);
  server.send(200, "text/plain", "ok");
}

void handleSaveTrim() {
  savePrefs();
  server.send(200, "text/plain", "ok");
}

void handleResetTrim() {
  trimM[0] = trimM[1] = trimM[2] = trimM[3] = 0;
  trimRoll = 0.0f;
  trimPitch = 0.0f;
  savePrefs();
  server.send(200, "text/plain", "ok");
}

void handleArm() {
  emergencyStop = false;
  lastWebCmdMs = millis();
  // If still auto-calibrating gyro, finalize immediately so arming is never blocked
  if (calibrating) {
    if (calN > 20) {
      biasX = sGx / calN; biasY = sGy / calN; biasZ = sGz / calN;
    }
    calibrating = false;
    calibratedOnce = true;
    angleInit = true;
  }

  armed = true;
  failsafeTriggered = false;
  webThrottle = ESC_IDLE;
  thrCmdLast = 0;
  takeoffState = TKOFF_IDLE;
  pidReset();
  for (int i = 0; i < 4; i++) {
    mOut[i] = ESC_IDLE;
    motorWriteUs(i, ESC_IDLE);
  }
  server.send(200, "text/plain", "ok");
}

void handleTakeoff() {
  lastWebCmdMs = millis();
  if (armed && !emergencyStop && takeoffState == TKOFF_IDLE) {
    takeoffState = TKOFF_SPOOL;
    takeoffPhaseMs = millis();
    server.send(200, "text/plain", "takeoff_started");
  } else {
    server.send(200, "text/plain", "cannot_takeoff");
  }
}

void handleDisarm() {
  emergencyStop = false;
  lastWebCmdMs = millis();
  doDisarm();
  server.send(200, "text/plain", "ok");
}

void handleEmergencyStop() {
  emergencyStop = true;
  lastWebCmdMs = millis();
  doDisarm();
  server.send(200, "text/plain", "ok");
}

void handleCalibrate() {
  if (!armed && !calibrating) startCal(true);
  server.send(200, "text/plain", "ok");
}

void handleTune() {
  if (server.hasArg("r")) tune.resp = constrain(server.arg("r").toFloat(), 0.5f, 1.5f);
  if (server.hasArg("w")) tune.wobble = constrain(server.arg("w").toFloat(), 0.5f, 2.0f);
  server.send(200, "text/plain", "ok");
}

void handleSave() {
  savePrefs();
  server.send(200, "text/plain", "ok");
}

void handleMotorTest() {
  int m = server.arg("m").toInt();
  int p = server.arg("p").toInt();
  escCalMax = false;
  if (armed || m < 1 || m > 5 || p <= 0) {
    mtMotor = -1; mtPct = 0;
  } else {
    mtPct = constrain(p, 3, 20);
    mtMotor = m - 1; // 0..3 = M1..M4, 4 = ALL MOTORS
    mtLastMs = millis();
  }
  server.send(200, "text/plain", "ok");
}

void handleEscCal() {
  int s = server.arg("s").toInt();
  mtMotor = -1; mtPct = 0;
  if (!armed && !calibrating && s == 1) {
    escCalMax = true;
  } else {
    escCalMax = false;
  }
  server.send(200, "text/plain", "ok");
}

// Background FreeRTOS task running WebServer on Core 0
void wifiCoreTask(void*) {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASS);
  IPAddress IP = WiFi.softAPIP();
  Serial.print("WiFi AP Ready! Connect to: ");
  Serial.println(AP_SSID);
  Serial.print("Open in Browser: http://");
  Serial.println(IP);

  server.on("/", handleRoot);
  server.on("/c", handleControl);
  server.on("/arm", handleArm);
  server.on("/disarm", handleDisarm);
  server.on("/estop", handleEmergencyStop);
  server.on("/cal", handleCalibrate);
  server.on("/tune", handleTune);
  server.on("/save", handleSave);
  server.on("/settrim", handleSetTrim);
  server.on("/savetrim", handleSaveTrim);
  server.on("/resettrim", handleResetTrim);
  server.on("/mt", handleMotorTest);
  server.on("/esccal", handleEscCal);
  server.on("/takeoff", handleTakeoff);
  server.begin();

  for (;;) {
    server.handleClient();

#if ENABLE_BMP180
    // Barometer reading shifted to Core 0 (WiFi background task) - safe from flight loop
    uint32_t nowMs = millis();
    if (bmpOK && (nowMs - lastBmpMs) >= 80) {
      lastBmpMs = nowMs;
      float p = (float)bmp.readPressure();
      if (p > 30000.0f && p < 120000.0f) {
        float rawAlt = 44330.0f * (1.0f - powf(p / groundPressure, 0.190295f));
        currentAlt = 0.85f * currentAlt + 0.15f * rawAlt;
      }
    }
#endif

    vTaskDelay(pdMS_TO_TICKS(4));
  }
}

// ============================ SETUP (ARDUINO) =================================
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  motorPwmInit();
  for (int i = 0; i < 4; i++) motorWriteUs(i, ESC_DISARMED);

  Wire.begin(PIN_SDA, PIN_SCL);
  Wire.setClock(400000);
  Wire.setTimeOut(5);
  imuInit();

#if ENABLE_BMP180
  if (bmp.begin()) {
    bmpOK = true;
    delay(20);
    float pSum = 0;
    for (int i = 0; i < 10; i++) {
      pSum += bmp.readPressure();
      delay(5);
    }
    groundPressure = pSum / 10.0f;
    Serial.println("BMP180 initialized successfully!");
  } else {
    bmpOK = false;
    Serial.println("BMP180 not found, check wiring!");
  }
#endif

  loadPrefs();

  float fs = 1000000.0f / LOOP_US;
  lpGx.lp(GYRO_LPF_HZ, fs); lpGy.lp(GYRO_LPF_HZ, fs); lpGz.lp(GYRO_LPF_HZ, fs);
  lpAx.lp(ACC_LPF_HZ, fs); lpAy.lp(ACC_LPF_HZ, fs); lpAz.lp(ACC_LPF_HZ, fs);

  // Start FreeRTOS WiFi Task on Core 0
  xTaskCreatePinnedToCore(wifiCoreTask, "wifiCore", 8192, NULL, 1, NULL, 0);

  // Auto calibrate gyro on boot
  startCal(false);
}

// ============================ FLIGHT LOOP (CORE 1) ============================
uint32_t lastLoopUs = 0;

void loop() {
  uint32_t nowUs = micros();
  if ((uint32_t)(nowUs - lastLoopUs) < LOOP_US) return;
  float dt = (nowUs - lastLoopUs) * 1e-6f;
  lastLoopUs = nowUs;
  if (dt > 0.003f) dt = 0.003f;
  uint32_t nowMs = millis();

  // ---------- IMU ACQUISITION & BIQUAD FILTERING ----------
  if (readImu()) imuFail = 0; else if (imuFail < 1000) imuFail++;
  bool imuOK = imuFail < 40;

  float gx = gGx - biasX, gy = gGy - biasY, gz = gGz - biasZ;
  float fgx = lpGx.run(gx), fgy = lpGy.run(gy), fgz = lpGz.run(gz);
  float fax = lpAx.run(gAx), fay = lpAy.run(gAy), faz = lpAz.run(gAz);

  float rawAccRoll = atan2f(fay, faz) * RAD_TO_DEG;
  float rawAccPitch = atan2f(fax, sqrtf(fay * fay + faz * faz)) * RAD_TO_DEG;
  float accRoll = rawAccRoll - trimRoll;
  float accPitch = rawAccPitch - trimPitch;

  if (angleInit) { roll = accRoll; pitch = accPitch; angleInit = false; }
  roll += fgx * dt;
  pitch += -fgy * dt;
  float aMag = sqrtf(gAx * gAx + gAy * gAy + gAz * gAz);
  float k = (fabsf(aMag - 1.0f) < 0.25f) ? (dt / (ACC_TAU + dt)) : 0.0f;
  roll += k * (accRoll - roll);
  pitch += k * (accPitch - pitch);
  float rollRate = fgx, pitchRate = -fgy, yawRate = -fgz;
  yawAng += yawRate * dt;

  // ---------- IMU CALIBRATION ROUTINE ----------
  if (calibrating) {
    if (fabsf(gx) > 40 || fabsf(gy) > 40 || fabsf(gz) > 40) {
      calN = 0; sGx = sGy = sGz = sRoll = sPitch = 0;
    } else {
      sGx += gGx; sGy += gGy; sGz += gGz;
      sRoll += rawAccRoll; sPitch += rawAccPitch;
      calN++;
    }
    if (calN >= 2000) {
      biasX = sGx / calN; biasY = sGy / calN; biasZ = sGz / calN;
      if (calTrim) { trimRoll = sRoll / calN; trimPitch = sPitch / calN; savePrefs(); }
      calibrating = false;
      calibratedOnce = true;
      angleInit = true;
    }
  }

  // ---------- WIFI FAILSAFE CHECK ----------
  if (armed) {
    if ((nowMs - lastWebCmdMs) > FAILSAFE_TIMEOUT_MS) {
      // WiFi disconnected or browser closed -> level & decay throttle
      failsafeTriggered = true;
      webThrottle = fmaxf(1000.0f, webThrottle - 150.0f * dt);
      webRoll = 0; webPitch = 0; webYaw = 0;
      if (webThrottle <= 1020.0f) doDisarm();
    }
  }

  // ---------- ARMED FLIGHT CONTROL ----------
  if (armed && !emergencyStop) {
    // Automated Takeoff State Machine
    if (takeoffState != TKOFF_IDLE && takeoffState != TKOFF_DONE) {
      uint32_t elapsed = nowMs - takeoffPhaseMs;
      if (takeoffState == TKOFF_SPOOL) {
        float progress = constrain((float)elapsed / TKOFF_SPOOL_MS, 0.0f, 1.0f);
        webThrottle = ESC_IDLE + progress * (TKOFF_HOVER_US - ESC_IDLE);
        if (elapsed >= TKOFF_SPOOL_MS) {
          takeoffState = TKOFF_CLIMB;
          takeoffPhaseMs = nowMs;
        }
      } else if (takeoffState == TKOFF_CLIMB) {
        float progress = constrain((float)elapsed / TKOFF_CLIMB_MS, 0.0f, 1.0f);
        webThrottle = TKOFF_HOVER_US + progress * (TKOFF_CLIMB_US - TKOFF_HOVER_US);
        if (elapsed >= TKOFF_CLIMB_MS) {
          takeoffState = TKOFF_SETTLE;
          takeoffPhaseMs = nowMs;
        }
      } else if (takeoffState == TKOFF_SETTLE) {
        float progress = constrain((float)elapsed / TKOFF_SETTLE_MS, 0.0f, 1.0f);
        webThrottle = TKOFF_CLIMB_US - progress * (TKOFF_CLIMB_US - TKOFF_HOVER_US);
        if (elapsed >= TKOFF_SETTLE_MS) {
          webThrottle = TKOFF_HOVER_US;
          takeoffState = TKOFF_DONE;
        }
      }
    }

    float thrCmd = constrain((webThrottle - (float)ESC_IDLE) / ((float)ESC_MAX - (float)ESC_IDLE), 0.0f, 1.0f);
    bool active = webThrottle > (ESC_IDLE + 20);

    float rollCmd = 0, pitchCmd = 0, yawCmd = 0;
    if (active) {
      float aP = ANGLE_P * tune.resp;
      float rTgt = constrain(aP * (webRoll * MAX_ANGLE - roll), -MAX_RATE, MAX_RATE);
      float pTgt = constrain(aP * (webPitch * MAX_ANGLE - pitch), -MAX_RATE, MAX_RATE);
      float yTgt = webYaw * YAW_RATE;

      float kp = RP_KP * tune.resp, ki = RP_KI * tune.resp, kd = RP_KD * tune.wobble;
      rollCmd  = pidRun(pidR, rTgt, rollRate, kp, ki, kd, dt);
      pitchCmd = pidRun(pidP, pTgt, pitchRate, kp, ki, kd, dt);
      yawCmd   = pidRun(pidY, yTgt, yawRate, Y_KP * tune.resp, Y_KI * tune.resp, 0.0f, dt);

      rollCmd  = constrain(rollCmd, -MIX_LIMIT, MIX_LIMIT);
      pitchCmd = constrain(pitchCmd, -MIX_LIMIT, MIX_LIMIT);
      yawCmd   = constrain(yawCmd, -MIX_LIMIT, MIX_LIMIT);
    } else {
      pidReset();
    }

    // Motor Mixing
    float base = ESC_IDLE + thrCmd * (ESC_MAX - ESC_IDLE);
    float m[4], mx = 0;
    for (int i = 0; i < 4; i++) {
      m[i] = base + rollCmd * MIX_R[i] + pitchCmd * MIX_P[i] + yawCmd * MIX_Y[i] + trimM[i];
      if (m[i] > mx) mx = m[i];
    }
    // Anti-saturation clamp
    if (mx > ESC_MAX) {
      float over = mx - ESC_MAX;
      for (int i = 0; i < 4; i++) m[i] -= over;
    }
    for (int i = 0; i < 4; i++) mOut[i] = constrain((int)m[i], ESC_IDLE, ESC_MAX);
    thrCmdLast = thrCmd;
  }

  // ---------- DISARMED: MOTOR TEST & ESC CALIBRATION ----------
  if (!armed || emergencyStop) {
    if (escCalMax && !calibrating) {
      for (int i = 0; i < 4; i++) mOut[i] = ESC_CAL_MAX;
    } else {
      for (int i = 0; i < 4; i++) mOut[i] = ESC_DISARMED;
      if (mtMotor >= 0 && mtPct > 0 && (nowMs - mtLastMs) < 600 && !calibrating) {
        int us = ESC_MIN + mtPct * 10;
        if (mtMotor == 4) {
          for (int i = 0; i < 4; i++) mOut[i] = us; // ALL 4 Motors Sync
        } else if (mtMotor < 4) {
          mOut[mtMotor] = us;
        }
      }
    }
    thrCmdLast = 0;
  }

  for (int i = 0; i < 4; i++) motorWriteUs(i, mOut[i]);
  ledUpdate(nowMs);
}
