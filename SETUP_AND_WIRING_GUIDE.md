# ESP32 Drone — Full Web-App Flight Control Guide

> **100% Smartphone / Laptop Browser Controlled — No Physical Transmitter or RC Receiver Needed!**

---

## 1. System Overview

Aapka drone apna **High-Speed WiFi Access Point** banata hai. Aap kisi bhi mobile phone ya laptop se iske WiFi ke sath connect ho kar browser mein flight cockpit open kar sakte hain.

* **WiFi Network Name (SSID):** `Drone-Flight-WiFi`
* **WiFi Password:** `12345678`
* **Browser Cockpit URL:** `http://192.168.4.1`

---

## 2. Hardware Wiring Diagram

### A. Motors & ESCs Connections
Humne code mein aapke lab hardware ke pins ko **Preset 1 (Default)** set kar diya hai:

```
                  FRONT (Red Arms)
           [M4] FL (CW)       [M3] FR (CCW)
             GPIO 32            GPIO 33
                 \             /
                  \    [X]    /
                  /           \
                 /             \
             GPIO 26            GPIO 25
           [M1] RL (CCW)      [M2] RR (CW)
                  REAR (White Arms)
```

| Motor | Position & Frame Arm | Rotation | Propeller | ESP32 Signal Pin |
| :--- | :--- | :--- | :--- | :--- |
| **M1** | Rear-Left (Peeche Bayen, White) | **CCW (↺)** | Normal / Reverse Prop | **GPIO 26** |
| **M2** | Rear-Right (Peeche Dain, White) | **CW (↻)** | Normal / Standard Prop | **GPIO 25** |
| **M3** | Front-Right (Aage Dain, Red) | **CCW (↺)** | Normal / Reverse Prop | **GPIO 33** |
| **M4** | Front-Left (Aage Bayen, Red) | **CW (↻)** | Normal / Standard Prop | **GPIO 32** |

> *(Agar aap creator ke pins 18, 19, 27, 13 use karna chahein, toh code ke shuru mein `#define LAYOUT_PRESET 2` kar sakte hain).*

### B. MPU-6050 Connections
| MPU-6050 Pin | ESP32 Pin |
| :--- | :--- |
| **VCC** | **3.3V** ya **VIN (5V)** |
| **GND** | **GND** (Common Ground with all ESCs) |
| **SDA** | **GPIO 21** |
| **SCL** | **GPIO 22** |

> **Receiver:** Kisi receiver (FlySky/iBUS) ki zaroorat nahi hai. GPIO 32 ab Motor 4 ko chala raha hai!

---

## 3. Web-App Cockpit Features

Browser mein `192.168.4.1` open karne par aapko yeh features milenge:

1. **EMERGENCY STOP (Big Red Button):**
   * Screen ke top par sab se ahem button. Dabate hi charon motors foran **1000us (Cutoff)** par aa jati hain aur drone disarm ho jata hai.
2. **ARM / DISARM Buttons:**
   * **ARM MOTORS:** Motors ko safe 1180us idle speed par start karta hai. (Safety check: Throttle 1000us hona chahiye aur drone flat hona chahiye).
   * **DISARM:** Motors ko safe stop karta hai.
3. **Smooth Throttle Control:**
   * Vertical Slider (1000us se 1850us).
   * **Quick Presets:** `Idle (1180us)`, `Takeoff (1350us)`, `Hover (1480us)`.
4. **Direction Steering (Virtual D-Pad):**
   * **▲ (Forward):** Nose down karke drone aage barhega.
   * **▼ (Backward):** Drone peeche aayega.
   * **◀ (Left):** Drone bayen roll hoga.
   * **▶ (Right):** Drone dain roll hoga.
   * **Turn ↺ / Turn ↻:** Drone ko apni jagah par rotate (Yaw) karne ke liye.
   * **Auto-Centering:** Jaise hi aap button se ungli uthayenge, drone foran khud ko **0° dead-level** par auto-stabilize kar lega!
5. **Live Telemetry & Motor Monitoring:**
   * Live Roll, Pitch aur Yaw degrees.
   * Charon motors ke real-time PWM microseconds (`M1`, `M2`, `M3`, `M4`).
6. **Built-in Auto-Failsafe Protection:**
   * Agar phone ki screen lock ho jaye, browser band ho jaye, ya WiFi 600ms (0.6 sec) ke liye disconnect ho:
   * Drone **foran failsafe trigger karega**, khud ko level karega aur throttle ko ahista ahista zero karke motors cutoff kar dega. Drone kabhi udta hua gum nahi hoga!

---

## 4. Step-by-Step Kaam Shuru Karne ka Tareeqa

### Step 1: Code Flash Karein
1. Arduino IDE mein [`ESP32_Custom_Drone.ino`](file:///c:/Users/PMYLS/Desktop/Drone%20Project/ESP32_Custom_Drone/ESP32_Custom_Drone.ino) open karein.
2. Board: **ESP32 Dev Module** select karein.
3. Code upload karein.

### Step 2: WiFi Connect Karein
1. ESP32 ko power dein (USB ya 5V regulator se).
2. Apne mobile phone mein WiFi search karein:
   * **WiFi Name:** `Drone-Flight-WiFi`
   * **Password:** `12345678`
3. Mobile browser (Chrome/Safari) mein jayein aur type karein:
   `http://192.168.4.1`
4. Screen par green badge dikhega: `WIFI CONNECTED`.

### Step 3: All-in-One 4-ESC Calibration (PROPELLERS STRICTLY REMOVED!)
1. WebApp par niche **Motor Test & 4-ESC Calibration** tab kholein.
2. LiPo battery **disconnected** rakhein.
3. Orange button **1. SET MAX (2000)** dabayein.
4. Ab LiPo battery plug karein (ESCs do beeps dengi).
5. Turant Green button **2. SET MIN (1000)** dabayein.
6. Long beep ke baad charon ESCs ek sath calibrate ho jayengi!

### Step 4: Motor Direction Check (PROPELLERS STRICTLY REMOVED!)
1. Usi tab mein **Test M1**, **Test M2**, **Test M3**, **Test M4** dabayein.
2. Har motor 10% speed par ghoomega:
   * **M1 (Rear-Left):** CCW (↺)
   * **M2 (Rear-Right):** CW (↻)
   * **M3 (Front-Right):** CCW (↺)
   * **M4 (Front-Left):** CW (↻)
3. Agar koi motor ulti ghoome, toh us motor ki 3 taaron mein se koi si do taarein aapas mein badal dein.

### Step 5: Flat Level Calibration (Zero Offset)
1. Drone ko zameen ya table par bilkul seedha rakhein.
2. WebApp par **Zero Level Now (Keep Drone Flat On Floor)** dabayein.
3. Roll aur Pitch degrees 0.0° par lock ho jayengi aur ESP32 ki Flash memory mein save ho jayengi.

### Step 6: Ready for Flight
1. Propellers lagayein (M1 & M3 par CCW/Reverse props, M2 & M4 par CW/Standard props).
2. WebApp par **ARM MOTORS** dabayein -> Charon motors 1180us par smooth ghoomengi.
3. Slider ko dheere dheere **1350us (Takeoff)** aur **1480us (Hover)** par le jayein!

### Step 7: In-Flight Drift Trimming (Micro-Fine Tuning)
1. **Pehle Reset Karein:**
   * WebApp par **Reset Trims** button dabayein taake tamam purani values (jaise +4.1° ya +15us) foran 0 ho kar Flash memory mein save ho jayein.
2. **Agar Drone kisi side drift kare:**
   * **Method A (Level Horizon - Recommended):** Chhote `±0.1°` steps use karein (maslan agar drone peeche jaye toh `Pitch: -0.1° Down` dabayein).
   * **Method B (Motor Trim):** `±1 us` ya `±5 us` ke buttons se kamzor motor ko fine boost dein.
3. Button dabayein: **💾 FLASH / SAVE TRIMS TO ESP32** taake yeh settings ESP32 ki permanent memory mein save ho jayein.
