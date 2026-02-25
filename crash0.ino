#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#define WIFI_SSID "moto g85"
#define WIFI_PASSWORD "12345678"

#define FIREBASE_URL "https://crash-detection-v0-default-rtdb.firebaseio.com/sensor_data.json"

Adafruit_MPU6050 mpu; 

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

  // Setup Built-in LED on GPIO 2
  pinMode(2, OUTPUT);
  digitalWrite(2, LOW); 

  /* Initialize I2C for Standard ESP32 (SDA=21, SCL=22) */
  Wire.begin();   

  connectWiFi();

  /* Initialize MPU6050 */
  if (!mpu.begin()) {
    Serial.println("MPU6050 not found! Check wiring (SDA->21, SCL->22).");
    while (1);
  }

  // Set to 16G so hard RC car crashes don't max out the sensor
  mpu.setAccelerometerRange(MPU6050_RANGE_16_G); 
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  Serial.println("MPU6050 Ready");
}

void loop() {

  /* Reconnect WiFi if the mobile hotspot drops */
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost. Reconnecting...");
    connectWiFi();
  }

  /* Read MPU6050 */
  sensors_event_t acc, gyro, temp;
  mpu.getEvent(&acc, &gyro, &temp);

  /* Create JSON string manually */
  String json = "{";
  json += "\"accel\":{\"x\":" + String(acc.acceleration.x, 3) + ",\"y\":" + String(acc.acceleration.y, 3) + ",\"z\":" + String(acc.acceleration.z, 3) + "},";
  json += "\"gyro\":{\"x\":" + String(gyro.gyro.x, 3) + ",\"y\":" + String(gyro.gyro.y, 3) + ",\"z\":" + String(gyro.gyro.z, 3) + "}";
  json += "}";

  /* --- SECURE NETWORK CONNECTION --- */
  WiFiClientSecure client;
  client.setInsecure();              // Bypasses SSL certificate verification crashes
  client.setTimeout(15000);          // 15 seconds timeout
  client.setHandshakeTimeout(15000); // 15 seconds for SSL handshake

  HTTPClient http;
  http.setTimeout(15000);            

  /* Send to Firebase */
  http.begin(client, FIREBASE_URL);
  http.addHeader("Content-Type", "application/json");

  // Send the PUT request (Overwrites the specific node)
  int httpResponseCode = http.PUT(json);

  if (httpResponseCode == 200) {
    /* --- SUCCESS: BLINK THE LED --- */
    digitalWrite(2, HIGH); 
    delay(100);            
    digitalWrite(2, LOW);

    Serial.println("Success! Data sent to Firebase.");
  } 
  else if (httpResponseCode > 0) {
    Serial.print("Firebase Error Code: ");
    Serial.println(httpResponseCode);
  } 
  else {
    Serial.print("HTTP Request Failed. Code: ");
    Serial.println(httpResponseCode); 
  }

  // Clean up to free memory
  http.end();
  client.stop();

  Serial.println("-----------------------");

  delay(250);
}