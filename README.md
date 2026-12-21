<div align="center">

# 🚗💥 Intelligent Vehicle Crash Detection System

**Detect a crash in milliseconds. Send the location in seconds. Save the golden hour.**

![ESP32-S3](https://img.shields.io/badge/MCU-ESP32--S3-E7352C?logo=espressif&logoColor=white)
![MPU-6050](https://img.shields.io/badge/IMU-MPU--6050-4B8BBE)
![GPS](https://img.shields.io/badge/GPS-NEO--6M-2E8B57)
![Arduino](https://img.shields.io/badge/Framework-Arduino-00979D?logo=arduino&logoColor=white)
![Telegram](https://img.shields.io/badge/Alerts-Telegram-26A5E4?logo=telegram&logoColor=white)
![WhatsApp](https://img.shields.io/badge/Alerts-WhatsApp%20(Twilio)-25D366?logo=whatsapp&logoColor=white)
![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)

*Final Year Project · Academy of Technology · 2027*

</div>

---

## 📖 Why this project exists

In the minutes after a serious collision, survival depends on how fast help arrives. Emergency medicine calls the first 60 minutes after a traumatic injury the **golden hour**: care delivered inside that window dramatically improves the odds of survival.

The weakest link is often the very first one. A victim may be unconscious, the vehicle may be out of sight on a rural road, and nobody calls for help. The chain looks like this:

```
Crash  ➜  Victim incapacitated  ➜  No one calls for help  ➜  Delayed response  ➜  Higher mortality
```

An **Automatic Crash Notification (ACN)** system breaks that chain. It detects the impact on its own and immediately sends an alert with the vehicle's exact GPS location, so the emergency response starts at the moment of impact.

---

## ✨ Features

| | Feature | Details |
|---|---|---|
| ⚡ | **Real-time impact detection** | MPU-6050 sampled at **100 Hz**, using acceleration magnitude, jerk and angular velocity |
| 🔄 | **Rollover / tumble detection** | Gyroscope magnitude catches flips and spins |
| 📍 | **GPS location in every alert** | NEO-6M fix sent as a tap-to-open Google Maps link |
| 📲 | **Dual-channel alerts with fallback** | Telegram and WhatsApp (Twilio). Pick the primary channel; the other is tried automatically if it fails |
| 🎯 | **Auto-calibration at boot** | Measures resting gravity and gyro bias, so mounting angle doesn't matter |
| 🛡️ | **False-alarm guards** | Startup arm delay, consecutive-sample confirmation, cooldown, and rejection of corrupted I2C reads |
| 📶 | **Resilient Wi-Fi** | Boots even without Wi-Fi and keeps reconnecting in the background |
| 🔐 | **No secrets in code** | Credentials live in a git-ignored `secrets.h` |

---

## 🧭 System architecture

![Block diagram](docs/block-diagram.png)

The system has three stages:

1. **Data acquisition**: accelerometer and gyroscope (MPU-6050), GPS (NEO-6M), plus vibration/shock sensors in the full design.
2. **Data processing**: sensor data is fused and classified as *crash*, *rough driving*, *pothole* or *no event*.
3. **Notification**: on a confirmed crash, the location and crash intensity are sent as an alert.

### How the current firmware (v2) decides it's a crash

```mermaid
flowchart LR
    A[MPU-6050<br/>100 Hz] --> B[Accel magnitude<br/>2-sample smoothing]
    A --> C[Gyro magnitude<br/>bias-corrected]
    B --> D{"|a| − g_rest<br/>above threshold?"}
    B --> E{"Jerk<br/>above threshold?"}
    C --> F{"Rotation<br/>above threshold?"}
    D -- required --> G{Sample<br/>triggered}
    E -- or --> G
    F -- or --> G
    G -->|N consecutive samples| H[🚨 CRASH]
    H --> I[Read GPS fix]
    I --> J[Primary channel<br/>Telegram / WhatsApp]
    J -- fails --> K[Fallback channel]
```

A sample counts as a hit only when the acceleration magnitude is genuinely elevated **and** there is either a sharp jerk spike or fast rotation. A crash is declared after several consecutive hits, which filters out single-sample noise.

### Telling a crash apart from everyday events

| Event | Signature |
|---|---|
| 💥 **Crash** | Very high resultant acceleration with a short but sustained pulse, often with strong rotation. Vehicle is stationary or erratic afterwards. |
| 🕳️ **Pothole** | Sharp, very brief spike, mostly on the vertical (Z) axis. Little rotation and no change in speed. |
| 🛑 **Emergency braking** | Lower deceleration (usually under 1.5 g), almost all on the longitudinal (X) axis, longer duration, no rotation. |

---

## 🔧 Hardware

| Component | Role | Used in v2 firmware |
|---|---|:---:|
| **ESP32-S3** | Main controller with Wi-Fi | ✅ |
| **MPU-6050** | 6-axis IMU (3-axis accelerometer + 3-axis gyroscope) | ✅ |
| **NEO-6M** | GPS: latitude, longitude, speed, time | ✅ |
| **Status LED** | Blinks on crash detection | ✅ |
| 801S / SW-18010P | Vibration / shock sensor (secondary trigger) | 🔜 |
| HC-SR04 | Ultrasonic sensor for impact direction and proximity | 🔜 |
| SIM800L | GSM module for SMS alerts without Wi-Fi | 🔜 |
| Raspberry Pi 4/5 | Edge compute for the ML model | 🔜 |

### Wiring (ESP32-S3)

| Module | Module pin | ESP32-S3 pin |
|---|---|---|
| MPU-6050 | SDA | GPIO 11 |
| MPU-6050 | SCL | GPIO 12 |
| MPU-6050 | VCC / GND | 3.3 V / GND |
| NEO-6M | TX | GPIO 16 (ESP32 RX) |
| NEO-6M | RX | GPIO 17 (ESP32 TX) |
| NEO-6M | VCC / GND | 3.3–5 V / GND |
| LED | Anode (via resistor) | GPIO 2 |

---

## 🚀 Getting started

### 1. Install the tools

- [Arduino IDE](https://www.arduino.cc/en/software) with the **ESP32 board package** (Espressif)
- Libraries from the Library Manager:
  - **TinyGPSPlus**
  - **Base64** by Densaugeo

### 2. Add your credentials

```bash
cd crash_detection_v2
cp secrets.example.h secrets.h
```

Then fill in `secrets.h`:

| Setting | Where to get it |
|---|---|
| `WIFI_SSID`, `WIFI_PASSWORD` | Your Wi-Fi network or phone hotspot |
| `TELEGRAM_BOT_TOKEN` | Create a bot with [@BotFather](https://t.me/BotFather) |
| `TELEGRAM_CHAT_ID` | Send your bot a message, then open `https://api.telegram.org/bot<TOKEN>/getUpdates` |
| `TWILIO_ACCOUNT_SID`, `TWILIO_AUTH_TOKEN` | [Twilio Console](https://console.twilio.com/) |
| `TWILIO_WHATSAPP_FROM`, `TWILIO_WHATSAPP_TO` | Twilio WhatsApp sandbox number, and your number in `whatsapp:+<country><number>` form |

> ⚠️ `secrets.h` is listed in `.gitignore`. **Never commit it.** If a token is ever exposed, revoke it right away (BotFather `/revoke`, Twilio Console → rotate auth token).

> ℹ️ With the Twilio **sandbox**, the recipient must have sent the sandbox `join` code within the last 72 hours to receive messages.

### 3. Choose the primary alert channel

In `crash_detection_v2.ino`:

```cpp
#define ACTIVE_ALERT_CHANNEL ALERT_CHANNEL_TELEGRAM   // testing
// #define ACTIVE_ALERT_CHANNEL ALERT_CHANNEL_WHATSAPP // demo day
```

### 4. Flash and run

1. Open `crash_detection_v2/crash_detection_v2.ino`, select your ESP32-S3 board and port, and upload.
2. Open the Serial Monitor at **115200 baud**.
3. **Keep the vehicle still** during calibration (about 2 s).
4. You then have an **8 s arm delay** to mount or position the vehicle.
5. When you see `*** DETECTION ARMED ***`, the system is live.

Example serial output (values are illustrative):

```
ARMED | ACC=9.79 | JERK=3.2 | GYRO=0.02 | J:NO A:NO G:NO | Confirm=0/2
*** CRASH DETECTED ***
ACC=31.40 JERK=1840.55 GYRO=4.12
Primary channel: Telegram
Telegram alert sent.
```

And the alert you receive:

> 🚨 **CRASH DETECTED! Location:** https://maps.google.com/?q=22.572600,88.363900

---

## 🎚️ Detection thresholds

All tuning values are at the top of `crash_detection_v2.ino`:

| Constant | Meaning |
|---|---|
| `ACCEL_DELTA_THRESH` | How far acceleration must move from resting gravity (m/s²) |
| `JERK_THRESH` | Rate of change of acceleration (m/s³), the main impact signal |
| `GYRO_MAG_THRESH` | Angular velocity (rad/s) for flips and tumbles |
| `CONFIRM_SAMPLES` | Consecutive triggered samples needed to declare a crash |
| `ARM_DELAY_MS` | Time after calibration before detection is armed |
| `CRASH_COOLDOWN_MS` | Quiet period after a detection |

> 🧪 **The current values are starting points.** They will be tuned against real data collected during field testing. Use the `DEBUG_PRINT` serial output to log ACC, JERK and GYRO during normal driving, bumps, braking and controlled impacts, then set thresholds between the "normal" and "crash" ranges.

---

## 🗂️ Repository structure

```
.
├── crash0.ino                     # Phase 1: MPU-6050 → Firebase data logger
├── crash_detection_v2/
│   ├── crash_detection_v2.ino     # Phase 2: threshold crash detector + GPS + alerts
│   └── secrets.example.h          # Template for your credentials (copy to secrets.h)
├── docs/
│   ├── block-diagram.png
│   └── project-timeline.png
├── .gitignore
├── LICENSE
└── README.md
```

---

## 🗺️ Roadmap

![Project timeline](docs/project-timeline.png)

- [x] Literature survey and hardware setup
- [x] Sensor testing and live data logging (`crash0.ino`)
- [x] Threshold-based crash detection with GPS and Telegram/WhatsApp alerts (v2)
- [ ] Field testing and threshold tuning with real data
- [ ] Labelled dataset: crash, pothole, sudden stop, normal driving
- [ ] Feature engineering: peak g, delta-V, jerk, std-dev, angular displacement, event duration, GPS speed before and after
- [ ] ML classifier (Random Forest / SVM, then 1D-CNN / LSTM) running on a Raspberry Pi
- [ ] GSM (SIM800L) SMS alerts for areas without Wi-Fi
- [ ] Ultrasonic sensing for impact direction
- [ ] Richer alert based on eCall's Minimum Set of Data: timestamp, location, crash severity, heading
- [ ] Cancel window so the driver can abort a false alarm

---

## 👥 Team

| | |
|---|---|
| **Mentor** | Prof. Sukanta Bose |
| **Members** | Vineet Kumar Mishra · Sneha Roy · Srija Banik · Shreya Mukherjee · Utsav Kumar Gupta · Sumit Chatterjee |

<div align="center">

*Academy of Technology · Final Year Project 2027*

</div>

---

## 📄 License

Released under the [MIT License](LICENSE).
