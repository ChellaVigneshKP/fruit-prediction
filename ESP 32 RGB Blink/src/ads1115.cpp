#include <Arduino.h>
#include <Wire.h>
#include <ADS1X15.h>

// ====== CONFIGURATION ======
ADS1115 ads(0x48);  // ADS1115 default I2C address
const int SENSOR_CHANNEL = 0;  // Connect your sensor to A0
const float VC = 5.0;          // Sensor supply voltage (V)
const float RL = 10000.0;      // Load resistor in ohms

// Voltage divider resistors (if used)
const float Rtop = 0.0;
const float Rbot = 1.0;

// ADS1115 configuration
const float ADS_MAX = 32767.0;  // 16-bit ADC
const float ADS_VREF = 4.096;   // ±4.096V (default gain 1)

// ====== SETUP ======
void setup() {
  Serial.begin(115200);
  Wire.begin(47, 48); // SDA=47, SCL=48 for ESP32-S3

  if (!ads.begin()) {
    Serial.println("Failed to initialize ADS1115!");
    while (1);
  }

  Serial.println("ADS1115 Initialized");
  Serial.println("timestamp_ms,raw,v_adc,v_sensor,Rs_ohms");
}

// ====== MAIN LOOP ======
void loop() {
  // Discard first reading to stabilize
  ads.readADC(SENSOR_CHANNEL);

  // Average multiple samples to reduce noise
  const int N = 8;
  long sum = 0;
  for (int i = 0; i < N; ++i) {
    sum += ads.readADC(SENSOR_CHANNEL);
    delay(5);
  }

  float raw = sum / (float)N;

  // Voltage at ADC pin
  float v_adc = raw * (ADS_VREF / ADS_MAX);

  // Undo voltage divider scaling to get actual sensor voltage
  float v_sensor = v_adc * ((Rtop + Rbot) / Rbot);

  // Calculate sensor resistance Rs
  float Rs = -1; // Default if invalid
  if (v_sensor > 0.001) {
    Rs = (VC * RL / v_sensor) - RL;
  }

  // Print CSV
  unsigned long t = millis();
  Serial.printf("%lu,%.0f,%.3f,%.3f,%.0f\n", t, raw, v_adc, v_sensor, Rs);

  delay(1000);
}
