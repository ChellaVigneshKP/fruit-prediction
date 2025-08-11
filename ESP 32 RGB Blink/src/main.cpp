#include <Arduino.h>

// ====== CONFIGURATION ======
const int ADC_PIN = 4;         // GPIO4 = ADC1_CH3 (safe ADC pin on ESP32-S3)
const float ADC_REF = 3.3;     // ADC reference voltage (V)
const int ADC_MAX = 4095;      // 12-bit ADC max value
const float VC = 5.0;          // Sensor supply voltage (V)
const float RL = 10000.0;      // Load resistor in ohms

// If you use a voltage divider between sensor Vout and ADC:
// Vadc = Vout * (Rbot / (Rtop + Rbot))
// Set your divider resistor values here. If no divider, set Rtop=0, Rbot=1.
const float Rtop = 0.0;        // Top resistor (sensor Vout to ADC pin)
const float Rbot = 1.0;        // Bottom resistor (ADC pin to GND)

// ====== SETUP ======
void setup() {
  Serial.begin(115200);
  analogReadResolution(12); // Set ADC resolution to 12 bits (0-4095)
  analogSetPinAttenuation(ADC_PIN, ADC_11db); // Allow full ~3.3V range
  delay(1000);
  Serial.println("timestamp_ms,raw,v_adc,v_sensor,Rs_ohms");
}

// ====== MAIN LOOP ======
void loop() {
  // Discard first few readings after switching pins
  analogRead(ADC_PIN);
  analogRead(ADC_PIN);

  // Average multiple samples to reduce noise
  const int N = 8;
  long sum = 0;
  for (int i = 0; i < N; ++i) {
    sum += analogRead(ADC_PIN);
    delay(5);
  }
  float raw = sum / (float)N;

  // Voltage at ADC pin
  float v_adc = raw * (ADC_REF / ADC_MAX);

  // Undo voltage divider scaling to get actual sensor output voltage
  float v_sensor = v_adc * ((Rtop + Rbot) / Rbot);

  // Calculate sensor resistance (Rs) using voltage divider formula
  float Rs = -1; // Default if invalid
  if (v_sensor > 0.001) {
    Rs = (VC * RL / v_sensor) - RL;
  }

  // Print data in CSV format
  unsigned long t = millis();
  Serial.printf("%lu,%.0f,%.3f,%.3f,%.0f\n", t, raw, v_adc, v_sensor, Rs);

  delay(1000); // 1 reading per second
}
