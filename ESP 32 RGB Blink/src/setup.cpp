#include <Arduino.h>

const int sensorPin = 1; // GPIO1 is ADC1_CH0 on ESP32-S3

void setup() {
  Serial.begin(115200);
  analogReadResolution(12); // 12-bit ADC: 0-4095
}

void loop() {
  int rawValue = analogRead(sensorPin);
  float voltage = rawValue * (3.3 / 4095.0); // Convert to voltage
  Serial.print("ADC Raw: ");
  Serial.print(rawValue);
  Serial.print("  Voltage: ");
  Serial.println(voltage, 3);
  delay(1000);
}
