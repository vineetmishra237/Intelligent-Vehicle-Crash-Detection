#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <WiFi.h>
#include <Firebase_ESP_Client.h>

/* ========== WIFI CREDENTIALS ========== */
#define WIFI_SSID "moto g85"
#define WIFI_PASSWORD "12345678"

/* ========== FIREBASE CONFIG ========== */
/* IMPORTANT: Do NOT include "https://" or ".json" for this library */
#define DATABASE_URL "crash-detection-v0-default-rtdb.firebaseio.com"

/* ========== OBJECTS ========== */
Adafruit_MPU6050 mpu; 
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;
FirebaseJson json;

void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  /* Setup Built-in LED */
  pinMode(2, OUTPUT);
  digitalWrite(2, LOW); 

  /* Initialize I2C (SDA=21, SCL=22) */
  Wire.begin(21,22);   

  /* Initialize MPU6050 */
  if (!mpu.begin()) {
    Serial.println("MPU6050 not found! Check wiring.");
    while (1);
  }
  mpu.setAccelerometerRange(MPU6050_RANGE_16_G); // Set to 16G for higher crash impact detection
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  /* Connect WiFi */
  connectWiFi();

  /* Configure Firebase */
  config.database_url = DATABASE_URL;
  config.signer.test_mode = true; // Bypasses authentication (assumes your DB rules are public)
  
  // Optimize for speed
  fbdo.setBSSLBufferSize(1024, 512); // Adjust SSL buffer size

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  Serial.println("System Ready! Streaming data at high speed...");
}

void loop() {
  /* Read MPU6050 */
  sensors_event_t acc, gyro, temp;
  mpu.getEvent(&acc, &gyro, &temp);

  /* Clear the JSON object before adding new data */
  json.clear();
  
  /* Build the JSON object efficiently */
  json.set("accel/x", acc.acceleration.x);
  json.set("accel/y", acc.acceleration.y);
  json.set("accel/z", acc.acceleration.z);
  json.set("gyro/x", gyro.gyro.x);
  json.set("gyro/y", gyro.gyro.y);
  json.set("gyro/z", gyro.gyro.z);

  /* --- HIGH SPEED ASYNC UPLOAD --- */
  // Pushes to the "sensor_data" node in Firebase
  if (Firebase.RTDB.setJSONAsync(&fbdo, "/sensor_data", &json)) {
    // Toggle the LED so it flickers rapidly while streaming successfully
    digitalWrite(2, !digitalRead(2)); 
  } else {
    Serial.println("Upload Error: " + fbdo.errorReason());
    digitalWrite(2, LOW); // Turn off LED on error
  }

  // A tiny 10ms delay keeps the ESP32's background WiFi tasks from crashing
  delay(10); 
}