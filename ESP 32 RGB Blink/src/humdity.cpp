#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// Create sensor object
Adafruit_BME280 bme;

// Sea level pressure for altitude calculations (adjust to your location)
#define SEALEVELPRESSURE_HPA (1013.25)

void setup() {
  Serial.begin(115200);
  while (!Serial);

  // Initialize I2C with custom pins for ESP32-S3
  Wire.begin(47, 48);  // SDA=47, SCL=48

  if (!bme.begin(0x77, &Wire)) {  // BME280 default addr: 0x76 or 0x77
    Serial.println("Could not find BME280 sensor!");
    while (1);
  }

  Serial.println("BME280 detected successfully!");
}

void loop() {
  float temp = bme.readTemperature();             // °C
  float hum = bme.readHumidity();                 // %
  float pres_hPa = bme.readPressure() / 100.0F;   // hPa
  float alt = bme.readAltitude(SEALEVELPRESSURE_HPA); // meters

  Serial.printf("Temp: %.2f °C | Hum: %.2f %% | Pressure: %.2f hPa | Alt: %.2f m\n",
                temp, hum, pres_hPa, alt);

  delay(2000);
}
