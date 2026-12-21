#include <Wire.h>
#include <math.h>
#include <TinyGPSPlus.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <base64.h>   // Library Manager: "Base64" by Densaugeo

// =====================================================
// ESP32-S3 + MPU6050 + NEO-6M GPS + WiFi
// LEAN THRESHOLD-BASED CRASH DETECTOR
// WhatsApp (Twilio) is the primary alert; Telegram fires automatically
// only if the WhatsApp send fails. Nothing blocking runs inside the
// sampling section. Detection is jerk-led, not sample-count-led.
//
// NEW IN THIS VERSION:
// - STARTUP ARM DELAY: after calibration, detection stays disabled for
//   ARM_DELAY_MS. Sampling/smoothing still runs underneath so there's
//   no jump when it activates -- it just won't fire an alert. Use this
//   window to pick the car up, mount it, carry it to the start line,
//   etc. without triggering a false crash.
// - MANUAL PRIMARY CHANNEL: flip ACTIVE_ALERT_CHANNEL below to choose
//   Telegram (testing) or WhatsApp (demo day) as the channel that
//   sends FIRST. Whichever one you did NOT pick is used automatically
//   as a fallback if the primary send fails -- so you always get the
//   manual control, and you never lose the safety net.
// =====================================================

// -----------------------------------------------------
// >>> SWITCH THIS ONE LINE BETWEEN TESTING AND YOUR DEMO <<<
// 0 = Telegram sends first (use while testing)
// 1 = WhatsApp sends first (use for the interview/presentation)
// The OTHER channel is still tried automatically if this one fails.
// -----------------------------------------------------
#define ALERT_CHANNEL_TELEGRAM 0
#define ALERT_CHANNEL_WHATSAPP 1
#define ACTIVE_ALERT_CHANNEL ALERT_CHANNEL_TELEGRAM

// ---------------- Credentials ----------------
// WiFi, Twilio and Telegram credentials live in secrets.h, which is NOT
// committed. Copy secrets.example.h to secrets.h and fill in your values.
#include "secrets.h"
#define WIFI_CONNECT_TIMEOUT_MS 15000

// ---------------- I2C PINS (MPU6050) --------------
#define I2C_SDA 11
#define I2C_SCL 12
#define MPU6050_ADDR 0x68

// ---------------- UART PINS (NEO-6M GPS) -----------
#define GPS_RX 16   // ESP32 RX <- GPS TX
#define GPS_TX 17   // ESP32 TX -> GPS RX

// ---------------- STATUS LED ----------------------
#define LED_PIN 2

// =====================================================
// MPU6050 REGISTERS
// =====================================================
#define WHO_AM_I_REG    0x75
#define PWR_MGMT_1      0x6B
#define CONFIG_REG      0x1A
#define ACCEL_CONFIG    0x1C
#define GYRO_CONFIG     0x1B
#define ACCEL_XOUT_H    0x3B

const float ACCEL_SCALE = 2048.0;
const float GYRO_SCALE  = 65.5;

// =====================================================
// CRASH DETECTION THRESHOLDS
// =====================================================
float REST_GRAVITY = 9.81;   // overwritten by auto-calibration at boot

const float ACCEL_DELTA_THRESH = 10.0;   // m/s^2, deviation from REST_GRAVITY
const float JERK_THRESH        = 200;  // m/s^3 -- primary crash signal
const float GYRO_MAG_THRESH    = 3.0;    // rad/s -- catches flips/tumbles
const uint8_t CONFIRM_SAMPLES  = 2;      // 1-2 samples, not 3 -- crash impulse is brief

#define SMOOTH_WINDOW 2
float accelBuf[SMOOTH_WINDOW] = {0};
uint8_t smoothIdx = 0;
bool smoothBufferFilled = false;

// =====================================================
// STARTUP ARMING DELAY
// Detection is disabled for this long after calibration finishes, so
// picking the car up / mounting it / walking it to the start line
// doesn't fire a false alert. Increase if you need more handling time.
// =====================================================
const unsigned long ARM_DELAY_MS = 8000;   // 8 seconds
unsigned long armAtMs = 0;
bool armed = false;

// =====================================================
// TIMING
// =====================================================
const unsigned long SAMPLE_INTERVAL_MS = 10;   // 100Hz
const unsigned long PRINT_INTERVAL_MS  = 100;
const unsigned long CRASH_COOLDOWN_MS  = 5000;
const uint16_t CALIBRATION_SAMPLES = 200;
const bool DEBUG_PRINT = true;

// =====================================================
// STATE
// =====================================================
TinyGPSPlus gps;
HardwareSerial GPS(1);

float previousAccelMagSmoothed = 0;
float gyroBiasX = 0, gyroBiasY = 0, gyroBiasZ = 0;

unsigned long previousSampleTime = 0;
unsigned long lastPrintTime = 0;
unsigned long crashTime = 0;

uint8_t confirmCounter = 0;
bool crashCooldown = false;

bool alertPending = false;
float pendingLat = 0, pendingLng = 0;
bool pendingFixValid = false;

unsigned long lastWifiRetry = 0;

// =====================================================
// I2C WRITE / READ
// =====================================================
void writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

uint8_t readRegister(uint8_t reg) {
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU6050_ADDR, (uint8_t)1);
  if (Wire.available()) return Wire.read();
  return 0xFF;
}

// Returns false on any I2C failure (NACK, or fewer bytes than expected
// came back) instead of silently leaving `buffer` full of uninitialized
// stack garbage. This matters a lot at 100Hz next to an active WiFi
// radio -- an occasional glitched transaction is normal, and reading
// garbage as if it were a real sample is what caused "crash detected
// at rest": one corrupted sample produces a huge jerk on the way in
// AND a huge jerk on the way back out on the very next sample, which
// alone satisfies CONFIRM_SAMPLES=2 with nothing physical happening.
bool readRegisters(uint8_t reg, uint8_t *buffer, uint8_t length) {
  Wire.beginTransmission(MPU6050_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  uint8_t received = Wire.requestFrom(MPU6050_ADDR, length);
  if (received != length) return false;
  for (uint8_t i = 0; i < length; i++) {
    buffer[i] = Wire.read();
  }
  return true;
}

// =====================================================
// INITIALIZE MPU6050
// =====================================================
void initializeMPU6050() {
  uint8_t whoAmI = readRegister(WHO_AM_I_REG);
  Serial.print("WHO_AM_I = 0x");
  Serial.println(whoAmI, HEX);

  writeRegister(PWR_MGMT_1, 0x00);
  delay(100);
  writeRegister(ACCEL_CONFIG, 0x18);   // +-16g
  writeRegister(GYRO_CONFIG, 0x08);    // +-500dps
  writeRegister(CONFIG_REG, 0x03);     // DLPF ~44Hz
  delay(100);
  Serial.println("MPU6050 configuration complete.");
}

// =====================================================
// READ MPU6050
// =====================================================
bool readMPU6050(float &ax, float &ay, float &az, float &gx, float &gy, float &gz) {
  uint8_t data[14];
  if (!readRegisters(ACCEL_XOUT_H, data, 14)) return false;

  int16_t rawAx = ((int16_t)data[0] << 8) | data[1];
  int16_t rawAy = ((int16_t)data[2] << 8) | data[3];
  int16_t rawAz = ((int16_t)data[4] << 8) | data[5];
  int16_t rawGx = ((int16_t)data[8] << 8) | data[9];
  int16_t rawGy = ((int16_t)data[10] << 8) | data[11];
  int16_t rawGz = ((int16_t)data[12] << 8) | data[13];

  ax = (rawAx / ACCEL_SCALE) * 9.80665;
  ay = (rawAy / ACCEL_SCALE) * 9.80665;
  az = (rawAz / ACCEL_SCALE) * 9.80665;
  gx = (rawGx / GYRO_SCALE) * DEG_TO_RAD;
  gy = (rawGy / GYRO_SCALE) * DEG_TO_RAD;
  gz = (rawGz / GYRO_SCALE) * DEG_TO_RAD;
  return true;
}

// =====================================================
// LIGHT MOVING AVERAGE (2-sample)
// =====================================================
float smoothAccel(float newVal) {
  accelBuf[smoothIdx] = newVal;
  uint8_t count = smoothBufferFilled ? SMOOTH_WINDOW : (smoothIdx + 1);
  float sum = 0;
  for (uint8_t i = 0; i < count; i++) sum += accelBuf[i];
  return sum / count;
}

// =====================================================
// AUTO-CALIBRATION (blocking, but only runs once in setup())
// =====================================================
void calibrateSensor() {
  Serial.println("Calibrating... keep the car still.");
  double accelSum = 0, gxSum = 0, gySum = 0, gzSum = 0;

  uint16_t collected = 0;
  while (collected < CALIBRATION_SAMPLES) {
    float ax, ay, az, gx, gy, gz;
    if (readMPU6050(ax, ay, az, gx, gy, gz)) {
      accelSum += sqrt(ax * ax + ay * ay + az * az);
      gxSum += gx; gySum += gy; gzSum += gz;
      collected++;
    }
    delay(SAMPLE_INTERVAL_MS);
  }

  REST_GRAVITY = accelSum / CALIBRATION_SAMPLES;
  gyroBiasX = gxSum / CALIBRATION_SAMPLES;
  gyroBiasY = gySum / CALIBRATION_SAMPLES;
  gyroBiasZ = gzSum / CALIBRATION_SAMPLES;

  if (REST_GRAVITY < 7.0 || REST_GRAVITY > 13.0) {
    Serial.println("WARNING: REST_GRAVITY calibrated outside expected range. Check mounting.");
  }

  Serial.print("Calibrated REST_GRAVITY = "); Serial.print(REST_GRAVITY, 3); Serial.println(" m/s^2");
  previousAccelMagSmoothed = REST_GRAVITY;
}

// =====================================================
// WIFI
// =====================================================
bool connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - start > WIFI_CONNECT_TIMEOUT_MS) {
      Serial.println("\nWiFi connect timed out. Continuing WITHOUT WiFi.");
      return false;
    }
    delay(300);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected! IP: " + WiFi.localIP().toString());
  return true;
}

// =====================================================
// URL-ENCODE HELPER
// =====================================================
String urlEncode(const String &msg) {
  String out = msg;
  out.replace("%", "%25");   // must be first
  out.replace(" ", "%20");
  out.replace(",", "%2C");
  out.replace(":", "%3A");
  out.replace("/", "%2F");
  out.replace("?", "%3F");
  out.replace("=", "%3D");
  out.replace("+", "%2B");
  out.replace("&", "%26");
  return out;
}

// =====================================================
// BUILD THE ALERT MESSAGE (same text goes to whichever channel sends)
// =====================================================
String buildCrashMessage(float lat, float lng, bool fixValid) {
  if (fixValid) {
    return "CRASH DETECTED! Location: https://maps.google.com/?q=" +
           String(lat, 6) + "," + String(lng, 6);
  }
  return "CRASH DETECTED! GPS fix not available - last known location unavailable.";
}

// =====================================================
// TWILIO WHATSAPP ALERT -- returns true on success
// =====================================================
bool sendWhatsAppAlert(const String &msg) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WhatsApp alert skipped: WiFi not connected.");
    return false;
  }

  String url = "https://api.twilio.com/2010-04-01/Accounts/" + String(TWILIO_ACCOUNT_SID) + "/Messages.json";
  String auth = base64::encode(String(TWILIO_ACCOUNT_SID) + ":" + String(TWILIO_AUTH_TOKEN));
  String body = "To=" + urlEncode(String(TWILIO_WHATSAPP_TO)) +
                "&From=" + urlEncode(String(TWILIO_WHATSAPP_FROM)) +
                "&Body=" + urlEncode(msg);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, url);
  http.addHeader("Authorization", "Basic " + auth);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  http.setTimeout(6000);

  int code = http.POST(body);
  bool ok = (code == 200 || code == 201);
  Serial.println(ok ? "WhatsApp alert sent." : ("WhatsApp alert failed. Code: " + String(code)));
  if (!ok) Serial.println("Response: " + http.getString());
  http.end();
  return ok;
}

// =====================================================
// TELEGRAM ALERT -- returns true on success. Can be the primary
// channel (ACTIVE_ALERT_CHANNEL = ALERT_CHANNEL_TELEGRAM) or the
// automatic fallback when WhatsApp is primary and fails.
// =====================================================
bool sendTelegramAlert(const String &msg) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Telegram alert skipped: WiFi not connected.");
    return false;
  }

  String url = "https://api.telegram.org/bot" + String(TELEGRAM_BOT_TOKEN) +
               "/sendMessage?chat_id=" + String(TELEGRAM_CHAT_ID) +
               "&text=" + urlEncode(msg);

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, url);
  http.setTimeout(5000);
  int code = http.GET();
  bool ok = (code == 200);
  Serial.println(ok ? "Telegram alert sent." : ("Telegram alert failed. Code: " + String(code)));
  http.end();
  return ok;
}

// =====================================================
// UNIFIED DISPATCH: sends via ACTIVE_ALERT_CHANNEL first; if that
// send fails, automatically tries the OTHER channel as a fallback.
// Called only from the tail of loop(), never from inside the sampling
// section, so a slow network call never delays the next MPU read.
// =====================================================
void dispatchCrashAlert(float lat, float lng, bool fixValid) {
  String msg = buildCrashMessage(lat, lng, fixValid);

#if ACTIVE_ALERT_CHANNEL == ALERT_CHANNEL_WHATSAPP
  Serial.println("Primary channel: WhatsApp");
  bool primaryOk = sendWhatsAppAlert(msg);
  if (!primaryOk) {
    Serial.println("WhatsApp failed -- falling back to Telegram...");
    sendTelegramAlert(msg);
  }
#else
  Serial.println("Primary channel: Telegram");
  bool primaryOk = sendTelegramAlert(msg);
  if (!primaryOk) {
    Serial.println("Telegram failed -- falling back to WhatsApp...");
    sendWhatsAppAlert(msg);
  }
#endif
}

// =====================================================
// LED
// =====================================================
void blinkLED(uint8_t times, uint16_t onMs) {
  for (uint8_t i = 0; i < times; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(onMs);
    digitalWrite(LED_PIN, LOW);
    if (i < times - 1) delay(onMs);
  }
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Serial.println("=====================================");
  Serial.println("  ESP32-S3 CRASH DETECTION — LEAN BUILD");
  Serial.print("  Primary alert channel: ");
  Serial.println(ACTIVE_ALERT_CHANNEL == ALERT_CHANNEL_WHATSAPP ? "WhatsApp (Twilio)" : "Telegram");
  Serial.println("  (other channel used automatically as fallback if primary fails)");
  Serial.println("=====================================");

  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);   // conservative 100kHz -- more reliable than 400kHz on long/unshielded wires
  GPS.begin(9600, SERIAL_8N1, GPS_RX, GPS_TX);

  connectWiFi();
  initializeMPU6050();
  calibrateSensor();

  armAtMs = millis() + ARM_DELAY_MS;
  armed = false;
  Serial.print("Detection will ARM in ");
  Serial.print(ARM_DELAY_MS / 1000);
  Serial.println("s. Safe to pick up / mount / position the car now.");

  previousSampleTime = millis();
}

// =====================================================
// MAIN LOOP
// =====================================================
void loop() {
  while (GPS.available()) gps.encode(GPS.read());

  unsigned long now = millis();

  if (!armed && now >= armAtMs) {
    armed = true;
    confirmCounter = 0;   // start the armed period with a clean slate
    Serial.println("*** DETECTION ARMED ***");
  }

  if (crashCooldown && (now - crashTime >= CRASH_COOLDOWN_MS)) {
    crashCooldown = false;
    confirmCounter = 0;
  }

  // Fire any pending alert here, outside the sampling gate, so the
  // network call never delays the next MPU read.
  if (alertPending) {
    alertPending = false;
    dispatchCrashAlert(pendingLat, pendingLng, pendingFixValid);
  }

  if (WiFi.status() != WL_CONNECTED && now - lastWifiRetry > 10000) {
    lastWifiRetry = now;
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  // --- fixed-rate MPU sampling ---
  if (now - previousSampleTime < SAMPLE_INTERVAL_MS) return;
  float dt = (now - previousSampleTime) / 1000.0;
  previousSampleTime = now;

  float ax, ay, az, gx, gy, gz;
  if (!readMPU6050(ax, ay, az, gx, gy, gz)) {
    // Corrupted I2C transaction -- do NOT feed this into jerk/smoothing
    // math. Just wait for the next tick; previousAccelMagSmoothed and
    // the smoothing buffer are left exactly as they were, so nothing
    // downstream sees a fake spike.
    return;
  }

  gx -= gyroBiasX;
  gy -= gyroBiasY;
  gz -= gyroBiasZ;

  float accelMagRaw = sqrt(ax * ax + ay * ay + az * az);
  float gyroMag = sqrt(gx * gx + gy * gy + gz * gz);
  float accelMag = smoothAccel(accelMagRaw);

  smoothIdx = (smoothIdx + 1) % SMOOTH_WINDOW;
  if (smoothIdx == 0) smoothBufferFilled = true;

  float jerk = (dt > 0) ? (accelMag - previousAccelMagSmoothed) / dt : 0;
  previousAccelMagSmoothed = accelMag;

  bool jerkTriggered  = fabs(jerk) > JERK_THRESH;
  bool accelTriggered = fabs(accelMag - REST_GRAVITY) > ACCEL_DELTA_THRESH;
  bool gyroTriggered  = gyroMag > GYRO_MAG_THRESH;

  // IMPORTANT: accelTriggered is now a required gate, not optional.
  // A real crash always shows BOTH a jerk spike AND an actually-elevated
  // accel magnitude at the same instant. Sensor noise or a stray I2C
  // hiccup can produce a jerk spike without the accel magnitude itself
  // being genuinely elevated -- gating on accelTriggered rejects that
  // case while still catching real impacts, since those trip both at once.
  bool sampleTriggered = accelTriggered && (jerkTriggered || gyroTriggered);

  // Detection logic only acts once armed. Sampling/smoothing above
  // still runs during the arm delay so there's no discontinuity when
  // it switches on.
  if (armed && !crashCooldown) {
    confirmCounter = sampleTriggered ? confirmCounter + 1 : 0;

    if (confirmCounter >= CONFIRM_SAMPLES) {
      crashCooldown = true;
      crashTime = now;
      confirmCounter = 0;

      Serial.println("*** CRASH DETECTED ***");
      Serial.print("ACC="); Serial.print(accelMag, 2);
      Serial.print(" JERK="); Serial.print(jerk, 2);
      Serial.print(" GYRO="); Serial.println(gyroMag, 2);

      pendingLat = gps.location.lat();
      pendingLng = gps.location.lng();
      pendingFixValid = gps.location.isValid();
      alertPending = true;

      blinkLED(5, 100);
    }
  }

  if (DEBUG_PRINT && now - lastPrintTime >= PRINT_INTERVAL_MS) {
    lastPrintTime = now;
    Serial.print(armed ? "ARMED " : "ARMING ");
    Serial.print("| ACC="); Serial.print(accelMag, 2);
    Serial.print(" | JERK="); Serial.print(jerk, 1);
    Serial.print(" | GYRO="); Serial.print(gyroMag, 2);
    Serial.print(" | J:"); Serial.print(jerkTriggered ? "YES" : "NO");
    Serial.print(" A:"); Serial.print(accelTriggered ? "YES" : "NO");
    Serial.print(" G:"); Serial.print(gyroTriggered ? "YES" : "NO");
    Serial.print(" | Confirm="); Serial.print(confirmCounter); Serial.print("/"); Serial.print(CONFIRM_SAMPLES);
    Serial.println(crashCooldown ? " | COOLDOWN" : "");
  }
}
