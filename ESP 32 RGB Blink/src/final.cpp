#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <ADS1X15.h>
#include <BH1750.h>
#include <time.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME280.h>

// ====== SENSOR CONFIG ======
const int ADC_PIN = 4;
const float ADS_VREF = 4.096;
const float ADS_MAX = 32767.0;
const float VC = 5.0;
const float RL = 10000.0;
const float Rtop = 0.0;
const float Rbot = 1.0;
ADS1115 ads(0x48);
BH1750 lightMeter;

// ====== BME280 CONFIG ======
Adafruit_BME280 bme;
#define SEALEVELPRESSURE_HPA (1013.25)  // Adjust to your local pressure
float tempValue = 0;
float humValue = 0;
float presValue = 0;
float altValue = 0;

// ====== WIFI CONFIG ======
#define WIFI_SSID       "Chella_Wave_2.4"
#define WIFI_PASS       "Yellow_house1&2"

// ====== NTP CONFIG ======
const char* ntpServer = "time.google.com";
const long  gmtOffset_sec = 19800;  // +5:30 for IST
const int   daylightOffset_sec = 0;

// ====== BACKEND CONFIG ======
String serverUrl = "https://fruit-prediction.onrender.com/sensor";

// ====== WEB SERVER ======
WebServer server(80);
String currentLabel = "clean_air"; 
bool isPaused = false; 
String logs[20]; // Circular buffer for last 20 logs
int logIndex = 0;
bool newLogAvailable = false;
bool darkMode = false;

// ====== SENSOR DATA ======
float rawValue = 0;
float v_adcValue = 0;
float v_sensorValue = 0;
float rsValue = 0;
float luxValue = 0;
unsigned long startTime = 0;

// ====== FUNCTION DECLARATIONS ======
void addLog(String type, String message);
String htmlPage();
void handleRoot();
void handleSetLabel();
void handlePause();
void handleStatus();
void handleWifiStatus();
void handleSensorData();
void handleGetLogs();
void handleToggleDarkMode();
void readSensor(float &raw, float &v_adc, float &v_sensor, float &Rs, float &lux, float &temp, float &hum, float &pres, float &alt);
String formatUptime();
String getLocalTime();

// ====== LOGGING FUNCTIONS ======
void addLog(String type, String message) {
  String logClass = "log-" + type;
  String timestamp = String(millis() / 1000) + "s";
  String icon = "";
  
  if (type == "success") icon = "✓";
  else if (type == "error") icon = "✗";
  else if (type == "warning") icon = "⚠";
  else if (type == "info") icon = "ℹ";
  
  String logEntry = "<div class='log-entry " + logClass + "'><span class='log-timestamp'>[" + timestamp + "]</span> <span class='log-icon'>" + icon + "</span> <span class='log-message'>" + message + "</span></div>";
  
  logs[logIndex] = logEntry;
  logIndex = (logIndex + 1) % 20;
  newLogAvailable = true;
  
  Serial.println("[" + timestamp + "] " + message);
}

// ====== TIME FUNCTIONS ======
String formatUptime() {
  unsigned long seconds = millis() / 1000;
  unsigned long minutes = seconds / 60;
  unsigned long hours = minutes / 60;
  
  seconds %= 60;
  minutes %= 60;
  
  if (hours > 0) {
    return String(hours) + "h " + String(minutes) + "m " + String(seconds) + "s";
  } else if (minutes > 0) {
    return String(minutes) + "m " + String(seconds) + "s";
  } else {
    return String(seconds) + "s";
  }
}

String getLocalTime() {
  struct tm timeinfo;
  if(!getLocalTime(&timeinfo)){
    return "N/A";
  }
  
  char timeString[20];
  strftime(timeString, sizeof(timeString), "%H:%M:%S", &timeinfo);
  return String(timeString);
}

// ====== SERVER HANDLERS ======
void handleRoot() {
  server.send(200, "text/html", htmlPage());
}

void handleSetLabel() {
  if (server.hasArg("label")) {
    currentLabel = server.arg("label");
    addLog("info", "Label changed to: " + currentLabel);
  }
  server.send(200, "application/json", "{\"success\":true}");
}

void handlePause() {
  isPaused = !isPaused;
  addLog("info", isPaused ? "Data sending paused" : "Data sending resumed");
  server.send(200, "application/json", "{\"success\":true}");
}

void handleStatus() {
  String json = "{";
  json += "\"label\":\"" + currentLabel + "\",";
  json += "\"isPaused\":" + String(isPaused ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void handleWifiStatus() {
  String json = "{";
  json += "\"connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void handleSensorData() {
  String json = "{";
  json += "\"raw\":" + String(rawValue, 0) + ",";
  json += "\"v_adc\":" + String(v_adcValue, 3) + ",";
  json += "\"v_sensor\":" + String(v_sensorValue, 3) + ",";
  json += "\"rs\":" + String(rsValue, 0) + ",";
  json += "\"lux\":" + String(luxValue, 2) + ",";
  json += "\"temperature\":" + String(tempValue, 2) + ",";
  json += "\"humidity\":" + String(humValue, 2) + ",";
  json += "\"pressure\":" + String(presValue, 2) + ",";
  json += "\"altitude\":" + String(altValue, 2) + ",";
  json += "\"uptime\":\"" + formatUptime() + "\",";
  json += "\"localtime\":\"" + getLocalTime() + "\"";
  json += "}";
  server.send(200, "application/json", json);
}

void handleGetLogs() {
  String logHtml;
  // Return logs in chronological order (newest at bottom)
  for (int i = 0; i < 20; i++) {
    int idx = (logIndex + i) % 20;
    if (!logs[idx].isEmpty()) {
      logHtml += logs[idx];
    }
  }
  server.send(200, "text/html", logHtml);
}

void handleToggleDarkMode() {
  darkMode = !darkMode;
  server.send(200, "application/json", "{\"success\":true}");
}

// ====== SENSOR READ ======
void readSensor(float &raw, float &v_adc, float &v_sensor, float &Rs, float &lux, float &temp, float &hum, float &pres, float &alt) {
  // Read BH1750 light sensor
  lux = lightMeter.readLightLevel();
  
  // Read ADS1115 sensor
  ads.readADC(0);

  const int N = 8;
  long sum = 0;
  for (int i = 0; i < N; i++) {
    sum += ads.readADC(0);
    delay(5);
  }
  raw = sum / (float)N;
  v_adc = raw * (ADS_VREF / ADS_MAX);
  v_sensor = v_adc * ((Rtop + Rbot) / Rbot);
  Rs = (v_sensor > 0.001) ? (VC * RL / v_sensor) - RL : -1;
  
  // Read BME280 sensor
  temp = bme.readTemperature();             // °C
  hum = bme.readHumidity();                 // %
  pres = bme.readPressure() / 100.0F;       // hPa
  alt = bme.readAltitude(SEALEVELPRESSURE_HPA); // meters
}

String htmlPage() {
  String pauseButtonText = isPaused ? "Resume" : "Pause";
  String selectedClean = currentLabel == "clean_air" ? "selected" : "";
  String selectedRaw = currentLabel == "raw_fruit" ? "selected" : "";
  String selectedRipe = currentLabel == "ripe_fruit" ? "selected" : "";
  String darkModeClass = darkMode ? "dark-mode" : "";
  String darkModeIcon = darkMode ? "light_mode" : "dark_mode";

  String page = R"rawliteral(
    <!DOCTYPE html>
    <html class=")rawliteral" + darkModeClass + R"rawliteral(">
    <head>
      <title>IoT Sensor Dashboard</title>
      <meta name="viewport" content="width=device-width, initial-scale=1">
      <link href="https://fonts.googleapis.com/css2?family=Poppins:wght@300;400;500;600&display=swap" rel="stylesheet">
      <link href="https://fonts.googleapis.com/icon?family=Material+Icons+Outlined" rel="stylesheet">
      <style>
        :root {
          /* Primary color palette */
          --primary: #5e72e4;
          --primary-dark: #4a5ec9;
          --primary-light: #7e8ef1;
          --accent: #11cdef;
          
          /* Neutral colors */
          --background: #f8fafc;
          --surface: #ffffff;
          --on-primary: #ffffff;
          --on-surface: #2d3748;
          --on-surface-light: #718096;
          --border: #e2e8f0;
          
          /* Status colors */
          --success: #2dce89;
          --error: #f5365c;
          --warning: #fb6340;
          --info: #5e72e4;
          
          /* Dark mode colors */
          --dark-background: #1a202c;
          --dark-surface: #2d3748;
          --dark-on-surface: #f7fafc;
          --dark-on-surface-light: #cbd5e0;
          --dark-border: #4a5568;
        }
        
        * {
          box-sizing: border-box;
          margin: 0;
          padding: 0;
        }
        
        html, body {
          height: 100%;
        }
        
        body {
          font-family: 'Poppins', sans-serif;
          background-color: var(--background);
          color: var(--on-surface);
          line-height: 1.6;
          transition: all 0.3s ease;
          display: flex;
          flex-direction: column;
          min-height: 100vh;
        }
        
        body.dark-mode {
          background-color: var(--dark-background);
          color: var(--dark-on-surface);
        }
        
        .container {
          max-width: 1200px;
          margin: 0 auto;
          padding: 20px;
          flex: 1;
        }
        
        .header {
          display: flex;
          justify-content: space-between;
          align-items: center;
          margin-bottom: 24px;
          position: relative;
        }
        
        h1 {
          color: var(--primary);
          margin: 0;
          font-size: 28px;
          font-weight: 600;
          letter-spacing: 0.5px;
          display: flex;
          align-items: center;
          gap: 10px;
        }
        
        .dark-mode-toggle {
          position: absolute;
          top: 0;
          right: 0;
          width: 40px;
          height: 40px;
          border-radius: 50%;
          background: var(--primary);
          color: var(--on-primary);
          border: none;
          cursor: pointer;
          display: flex;
          align-items: center;
          justify-content: center;
          transition: all 0.3s ease;
          box-shadow: 0 2px 4px rgba(0,0,0,0.1);
        }
        
        .dark-mode-toggle:hover {
          background: var(--primary-dark);
          transform: scale(1.1);
        }
        
        .card {
          background-color: var(--surface);
          border-radius: 12px;
          padding: 24px;
          margin-bottom: 24px;
          box-shadow: 0 4px 6px rgba(0,0,0,0.05);
          border: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .dark-mode .card {
          background-color: var(--dark-surface);
          border-color: var(--dark-border);
          box-shadow: 0 4px 6px rgba(0,0,0,0.1);
        }
        
        .card-title {
          font-size: 20px;
          margin-top: 0;
          margin-bottom: 20px;
          color: var(--primary);
          display: flex;
          align-items: center;
          gap: 10px;
          font-weight: 500;
          letter-spacing: 0.3px;
        }
        
        .dark-mode .card-title {
          color: var(--primary-light);
        }
        
        .form-group {
          margin-bottom: 16px;
        }
        
        label {
          display: block;
          margin-bottom: 8px;
          font-weight: 500;
          color: var(--on-surface);
        }
        
        .dark-mode label {
          color: var(--dark-on-surface);
        }
        
        select, button {
          width: 100%;
          padding: 12px 16px;
          border-radius: 8px;
          font-size: 16px;
          transition: all 0.2s;
          font-family: 'Poppins', sans-serif;
        }
        
        select {
          background-color: var(--surface);
          color: var(--on-surface);
          border: 1px solid var(--border);
          appearance: none;
          background-image: url("data:image/svg+xml;charset=UTF-8,%3csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3e%3cpolyline points='6 9 12 15 18 9'%3e%3c/polyline%3e%3c/svg%3e");
          background-repeat: no-repeat;
          background-position: right 12px center;
          background-size: 16px;
        }
        
        .dark-mode select {
          background-color: var(--dark-surface);
          color: var(--dark-on-surface);
          border-color: var(--dark-border);
        }
        
        select:focus {
          outline: none;
          border-color: var(--primary);
          box-shadow: 0 0 0 3px rgba(94, 114, 228, 0.2);
        }
        
        button {
          background-color: var(--primary);
          color: var(--on-primary);
          border: none;
          cursor: pointer;
          font-weight: 500;
          display: flex;
          align-items: center;
          justify-content: center;
          gap: 8px;
        }
        
        button:hover {
          background-color: var(--primary-dark);
          transform: translateY(-1px);
          box-shadow: 0 4px 6px rgba(0,0,0,0.1);
        }
        
        button:active {
          transform: translateY(0);
        }
        
        .btn-pause {
          background-color: var(--primary);
        }
        
        .btn-pause.paused {
          background-color: var(--success);
        }
        
        .status-bar {
          display: grid;
          grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
          gap: 16px;
          margin-bottom: 24px;
        }
        
        .status-item {
          background-color: var(--surface);
          border-radius: 10px;
          padding: 20px;
          text-align: center;
          box-shadow: 0 2px 4px rgba(0,0,0,0.05);
          border: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .dark-mode .status-item {
          background-color: var(--dark-surface);
          border-color: var(--dark-border);
        }
        
        .status-label {
          font-size: 14px;
          color: var(--on-surface-light);
          margin-bottom: 8px;
          display: flex;
          align-items: center;
          justify-content: center;
          gap: 6px;
          font-weight: 500;
        }
        
        .dark-mode .status-label {
          color: var(--dark-on-surface-light);
        }
        
        .status-value {
          font-size: 18px;
          font-weight: 600;
          transition: color 0.3s;
          color: var(--on-surface);
        }
        
        .dark-mode .status-value {
          color: var(--dark-on-surface);
        }
        
        .wifi-connected {
          color: var(--success);
        }
        
        .wifi-disconnected {
          color: var(--error);
          animation: pulse 2s infinite;
        }
        
        .sending-active {
          color: var(--success);
        }
        
        .sending-paused {
          color: var(--error);
        }
        
        @keyframes pulse {
          0% { opacity: 1; }
          50% { opacity: 0.5; }
          100% { opacity: 1; }
        }
        
        /* Sensor Cards */
        .sensor-grid {
          display: grid;
          grid-template-columns: repeat(auto-fit, minmax(300px, 1fr));
          gap: 20px;
          margin-bottom: 24px;
        }
        
        .sensor-card {
          background-color: var(--surface);
          border-radius: 12px;
          padding: 20px;
          box-shadow: 0 4px 6px rgba(0,0,0,0.05);
          border: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .dark-mode .sensor-card {
          background-color: var(--dark-surface);
          border-color: var(--dark-border);
        }
        
        .sensor-header {
          display: flex;
          align-items: center;
          margin-bottom: 16px;
          color: var(--primary);
        }
        
        .dark-mode .sensor-header {
          color: var(--primary-light);
        }
        
        .sensor-icon {
          margin-right: 12px;
          font-size: 24px;
        }
        
        .sensor-title {
          font-size: 18px;
          font-weight: 500;
        }
        
        .sensor-value {
          font-size: 24px;
          font-weight: 600;
          margin-bottom: 8px;
          color: var(--on-surface);
        }
        
        .dark-mode .sensor-value {
          color: var(--dark-on-surface);
        }
        
        .sensor-unit {
          font-size: 14px;
          color: var(--on-surface-light);
          margin-left: 4px;
          font-weight: 400;
        }
        
        .dark-mode .sensor-unit {
          color: var(--dark-on-surface-light);
        }
        
        .sensor-details {
          display: grid;
          grid-template-columns: 1fr 1fr;
          gap: 10px;
          margin-top: 12px;
        }
        
        .sensor-detail {
          font-size: 14px;
          color: var(--on-surface-light);
        }
        
        .dark-mode .sensor-detail {
          color: var(--dark-on-surface-light);
        }
        
        .detail-value {
          font-weight: 500;
          color: var(--on-surface);
        }
        
        .dark-mode .detail-value {
          color: var(--dark-on-surface);
        }
        
        .logs-container {
          margin-top: 16px;
        }
        
        .log-controls {
          display: flex;
          gap: 10px;
          margin-bottom: 12px;
        }
        
        .log-filter {
          padding: 8px 12px;
          background: var(--surface);
          border: 1px solid var(--border);
          border-radius: 6px;
          color: var(--on-surface);
          font-family: 'Poppins', sans-serif;
          cursor: pointer;
        }
        
        .dark-mode .log-filter {
          background: var(--dark-surface);
          border-color: var(--dark-border);
          color: var(--dark-on-surface);
        }
        
        .logs {
          height: 350px;
          overflow-y: auto;
          background-color: #1a1e24;
          border-radius: 8px;
          padding: 16px;
          font-family: 'Poppins', monospace;
          font-size: 14px;
          scroll-behavior: smooth;
          scroll-snap-type: y proximity;
        }
        
        .logs::-webkit-scrollbar {
          width: 8px;
        }
        
        .logs::-webkit-scrollbar-track {
          background: #2d3748;
          border-radius: 4px;
        }
        
        .logs::-webkit-scrollbar-thumb {
          background: #4a5568;
          border-radius: 4px;
        }
        
        .logs::-webkit-scrollbar-thumb:hover {
          background: #718096;
        }
        
        .log-entry {
          margin-bottom: 12px;
          padding: 10px 12px;
          border-radius: 6px;
          display: flex;
          align-items: flex-start;
          line-height: 1.5;
          scroll-snap-align: end;
          transition: all 0.2s;
        }
        
        .log-entry:last-child {
          margin-bottom: 0;
        }
        
        .log-timestamp {
          color: #a0aec0;
          margin-right: 12px;
          flex-shrink: 0;
          font-size: 13px;
        }
        
        .log-icon {
          margin-right: 10px;
          font-weight: bold;
          flex-shrink: 0;
          width: 18px;
          text-align: center;
          font-size: 15px;
        }
        
        .log-message {
          flex-grow: 1;
          word-break: break-word;
          color: #e2e8f0;
        }
        
        .log-success {
          background-color: rgba(45, 206, 137, 0.1);
          border-left: 3px solid var(--success);
        }
        
        .log-error {
          background-color: rgba(245, 54, 92, 0.1);
          border-left: 3px solid var(--error);
        }
        
        .log-info {
          background-color: rgba(94, 114, 228, 0.1);
          border-left: 3px solid var(--info);
        }
        
        .log-warning {
          background-color: rgba(251, 99, 64, 0.1);
          border-left: 3px solid var(--warning);
        }
        
        .log-success .log-icon {
          color: var(--success);
        }
        
        .log-error .log-icon {
          color: var(--error);
        }
        
        .log-info .log-icon {
          color: var(--info);
        }
        
        .log-warning .log-icon {
          color: var(--warning);
        }
        
        .grid {
          display: grid;
          grid-template-columns: 1fr 1fr;
          gap: 24px;
        }
        
        .panel {
          background-color: var(--surface);
          border-radius: 8px;
          padding: 16px;
          margin-bottom: 16px;
          border: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .dark-mode .panel {
          background-color: var(--dark-surface);
          border-color: var(--dark-border);
        }
        
        .panel-header {
          display: flex;
          justify-content: space-between;
          align-items: center;
          margin-bottom: 12px;
          cursor: pointer;
        }
        
        .panel-title {
          font-weight: 500;
          color: var(--primary);
          display: flex;
          align-items: center;
          gap: 8px;
        }
        
        .panel-content {
          display: none;
        }
        
        .panel.active .panel-content {
          display: block;
        }
        
        .footer {
          background-color: var(--surface);
          color: var(--on-surface-light);
          padding: 16px;
          text-align: center;
          font-size: 14px;
          border-top: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .dark-mode .footer {
          background-color: var(--dark-surface);
          color: var(--dark-on-surface-light);
          border-top-color: var(--dark-border);
        }
        
        @media (max-width: 768px) {
          .grid {
            grid-template-columns: 1fr;
          }
          
          .status-bar {
            grid-template-columns: 1fr;
          }
          
          .header {
            flex-direction: column;
            align-items: flex-start;
            gap: 12px;
          }
          
          .dark-mode-toggle {
            position: static;
            margin-top: 10px;
          }
          
          .card {
            padding: 20px;
          }
        }
      </style>
    </head>
    <body>
      <div class="container">
        <div class="header">
          <h1><span class="material-icons-outlined">monitor</span> IoT Sensor Dashboard</h1>
          <button class="dark-mode-toggle" onclick="toggleDarkMode()" title="Toggle Dark Mode">
            <span class="material-icons-outlined">)rawliteral" + darkModeIcon + R"rawliteral(</span>
          </button>
        </div>
        
        <div class="status-bar">
          <div class="status-item">
            <div class="status-label"><span class="material-icons-outlined">wifi</span>WiFi Status</div>
            <div class="status-value wifi-)rawliteral" + (WiFi.status() == WL_CONNECTED ? "connected" : "disconnected") + R"rawliteral(" id="wifi-status">)rawliteral" + (WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected") + R"rawliteral(</div>
          </div>
          <div class="status-item">
            <div class="status-label"><span class="material-icons-outlined">label</span>Current Label</div>
            <div class="status-value" id="current-label">)rawliteral" + currentLabel + R"rawliteral(</div>
          </div>
          <div class="status-item">
            <div class="status-label"><span class="material-icons-outlined">send</span>Sending Status</div>
            <div class="status-value )rawliteral" + (isPaused ? "sending-paused" : "sending-active") + R"rawliteral(" id="sending-status">)rawliteral" + (isPaused ? "Paused" : "Active") + R"rawliteral(</div>
          </div>
          <div class="status-item">
            <div class="status-label"><span class="material-icons-outlined">schedule</span>Uptime</div>
            <div class="status-value" id="uptime">0s</div>
          </div>
          <div class="status-item">
            <div class="status-label"><span class="material-icons-outlined">access_time</span>Local Time</div>
            <div class="status-value" id="localtime">N/A</div>
          </div>
        </div>
        
        <!-- Sensor Cards Grid -->
        <div class="sensor-grid">
          <!-- BH1750 Light Sensor Card -->
          <div class="sensor-card">
            <div class="sensor-header">
              <span class="material-icons-outlined sensor-icon">light_mode</span>
              <h3 class="sensor-title">BH1750 Light Sensor</h3>
            </div>
            <div class="sensor-value" id="lux-value">0.00<span class="sensor-unit">lux</span></div>
          </div>
          
          <!-- TGS2600 Sensor Card -->
          <div class="sensor-card">
            <div class="sensor-header">
              <span class="material-icons-outlined sensor-icon">air</span>
              <h3 class="sensor-title">TGS2600 Gas Sensor</h3>
            </div>
            <div class="sensor-value" id="rs-value">0<span class="sensor-unit">Ω</span></div>
            <div class="sensor-details">
              <div class="sensor-detail">
                Raw: <span class="detail-value" id="raw-value">0</span>
              </div>
              <div class="sensor-detail">
                V_adc: <span class="detail-value" id="v-adc-value">0.000</span>V
              </div>
              <div class="sensor-detail">
                V_sensor: <span class="detail-value" id="v-sensor-value">0.000</span>V
              </div>
              <div class="sensor-detail">
                Rs: <span class="detail-value" id="rs-detail-value">0</span>Ω
              </div>
            </div>
          </div>
          
          <!-- BME280 Environmental Sensor Card -->
          <div class="sensor-card">
            <div class="sensor-header">
              <span class="material-icons-outlined sensor-icon">thermostat</span>
              <h3 class="sensor-title">BME280 Environmental Sensor</h3>
            </div>
            <div class="sensor-details">
              <div class="sensor-detail">
                Temperature: <span class="detail-value" id="temp-value">0.00</span>°C
              </div>
              <div class="sensor-detail">
                Humidity: <span class="detail-value" id="hum-value">0.00</span>%
              </div>
              <div class="sensor-detail">
                Pressure: <span class="detail-value" id="pres-value">0.00</span>hPa
              </div>
              <div class="sensor-detail">
                Altitude: <span class="detail-value" id="alt-value">0.00</span>m
              </div>
            </div>
          </div>
        </div>
        
        <div class="grid">
          <div>
            <div class="panel">
              <div class="panel-header" onclick="togglePanel(this)">
                <h2 class="panel-title"><span class="material-icons-outlined">tune</span>Sensor Configuration</h2>
                <span class="material-icons-outlined">expand_more</span>
              </div>
              <div class="panel-content">
                <form id="label-form" onsubmit="event.preventDefault(); setLabel()">
                  <div class="form-group">
                    <label for="label">Select Label</label>
                    <select name="label" id="label">
                      <option value="clean_air" )rawliteral" + selectedClean + R"rawliteral(>Clean Air</option>
                      <option value="raw_fruit" )rawliteral" + selectedRaw + R"rawliteral(>Raw Fruit</option>
                      <option value="ripe_fruit" )rawliteral" + selectedRipe + R"rawliteral(>Ripe Fruit</option>
                    </select>
                  </div>
                  <button type="submit">
                    <span class="material-icons-outlined">update</span>
                    Update Label
                  </button>
                </form>
              </div>
            </div>
            
            <div class="panel">
              <div class="panel-header" onclick="togglePanel(this)">
                <h2 class="panel-title"><span class="material-icons-outlined">play_pause</span>Data Control</h2>
                <span class="material-icons-outlined">expand_more</span>
              </div>
              <div class="panel-content">
                <form id="pause-form" onsubmit="event.preventDefault(); togglePause()">
                  <button class="btn-pause )rawliteral" + (isPaused ? "paused" : "") + R"rawliteral(" type="submit" id="pause-button">
                    <span class="material-icons-outlined">)rawliteral" + (isPaused ? "play_arrow" : "pause") + R"rawliteral(</span>
                    )rawliteral" + pauseButtonText + R"rawliteral(
                  </button>
                </form>
              </div>
            </div>
          </div>
          
          <div class="card">
            <h2 class="card-title"><span class="material-icons-outlined">list_alt</span>Sensor Logs</h2>
            <div class="log-controls">
              <select class="log-filter" id="log-filter" onchange="filterLogs()">
                <option value="all">All Logs</option>
                <option value="info">Info</option>
                <option value="success">Success</option>
                <option value="warning">Warning</option>
                <option value="error">Error</option>
              </select>
            </div>
            <div class="logs-container">
              <div class="logs" id="logs">
  )rawliteral";
  
  // Add existing logs in chronological order (newest at bottom)
  for (int i = 0; i < 20; i++) {
    int idx = (logIndex + i) % 20;
    if (!logs[idx].isEmpty()) {
      page += logs[idx];
    }
  }
  
  page += R"rawliteral(
              </div>
            </div>
          </div>
        </div>
      </div>
      
      <footer class="footer">
        Chella Vignesh K P - M24DE3025 - MTP-2
      </footer>
      
      <script>
        // Track if user has manually scrolled up
        let userScrolledUp = false;
        const logsElement = document.getElementById('logs');
        let autoScroll = true;
        
        // Check scroll position
        logsElement.addEventListener('scroll', function() {
          const isNearBottom = logsElement.scrollHeight - logsElement.scrollTop <= logsElement.clientHeight + 50;
          userScrolledUp = !isNearBottom;
          autoScroll = isNearBottom;
        });
        
        function togglePanel(header) {
          const panel = header.parentElement;
          panel.classList.toggle('active');
          const icon = header.querySelector('.material-icons-outlined:last-child');
          if (panel.classList.contains('active')) {
            icon.textContent = 'expand_less';
          } else {
            icon.textContent = 'expand_more';
          }
        }
        
        function toggleDarkMode() {
          fetch('/toggle-dark-mode')
            .then(() => {
              document.documentElement.classList.toggle('dark-mode');
              const icon = document.querySelector('.dark-mode-toggle .material-icons-outlined');
              icon.textContent = document.documentElement.classList.contains('dark-mode') ? 'light_mode' : 'dark_mode';
            });
        }
        
        function filterLogs() {
          const filter = document.getElementById('log-filter').value;
          const logEntries = logsElement.querySelectorAll('.log-entry');
          
          logEntries.forEach(entry => {
            if (filter === 'all') {
              entry.style.display = 'flex';
            } else {
              if (entry.classList.contains('log-' + filter)) {
                entry.style.display = 'flex';
              } else {
                entry.style.display = 'none';
              }
            }
          });
          
          if (autoScroll) {
            smoothScrollToBottom();
          }
        }
        
        function smoothScrollToBottom() {
          const start = logsElement.scrollTop;
          const end = logsElement.scrollHeight - logsElement.clientHeight;
          const duration = 300;
          const startTime = performance.now();
          
          function scrollStep(timestamp) {
            const elapsed = timestamp - startTime;
            const progress = Math.min(elapsed / duration, 1);
            logsElement.scrollTop = start + (end - start) * progress;
            
            if (progress < 1) {
              window.requestAnimationFrame(scrollStep);
            }
          }
          
          window.requestAnimationFrame(scrollStep);
        }
        
        function setLabel() {
          const label = document.getElementById('label').value;
          fetch('/set?label=' + encodeURIComponent(label))
            .then(() => {
              updateStatus();
              fetchLogs();
            });
        }
        
        function togglePause() {
          fetch('/pause')
            .then(() => {
              updateStatus();
              fetchLogs();
            });
        }
        
        function updateStatus() {
          fetch('/status')
            .then(response => response.json())
            .then(data => {
              // Update current label
              document.getElementById('current-label').textContent = data.label;
              
              // Update sending status
              const sendingStatus = document.getElementById('sending-status');
              sendingStatus.textContent = data.isPaused ? 'Paused' : 'Active';
              sendingStatus.className = data.isPaused ? 
                'status-value sending-paused' : 'status-value sending-active';
              
              // Update pause button
              const pauseButton = document.getElementById('pause-button');
              pauseButton.textContent = data.isPaused ? 'Resume' : 'Pause';
              pauseButton.className = data.isPaused ? 'btn-pause paused' : 'btn-pause';
              pauseButton.querySelector('.material-icons-outlined').textContent = data.isPaused ? 'play_arrow' : 'pause';
              
              // Update WiFi status
              fetch('/wifi-status')
                .then(response => response.json())
                .then(wifiData => {
                  const wifiStatus = document.getElementById('wifi-status');
                  wifiStatus.textContent = wifiData.connected ? 'Connected' : 'Disconnected';
                  wifiStatus.className = wifiData.connected ? 
                    'status-value wifi-connected' : 'status-value wifi-disconnected';
                });
            });
        }
        
        function updateSensorData() {
          fetch('/sensor-data')
            .then(response => response.json())
            .then(data => {
              // Update light sensor
              document.getElementById('lux-value').innerHTML = data.lux.toFixed(2) + '<span class="sensor-unit">lux</span>';
              
              // Update gas sensor
              document.getElementById('rs-value').innerHTML = Math.round(data.rs) + '<span class="sensor-unit">Ω</span>';
              document.getElementById('raw-value').textContent = Math.round(data.raw);
              document.getElementById('v-adc-value').textContent = data.v_adc.toFixed(3);
              document.getElementById('v-sensor-value').textContent = data.v_sensor.toFixed(3);
              document.getElementById('rs-detail-value').textContent = Math.round(data.rs);
              
              // Update BME280 sensor
              document.getElementById('temp-value').textContent = data.temperature.toFixed(2);
              document.getElementById('hum-value').textContent = data.humidity.toFixed(2);
              document.getElementById('pres-value').textContent = data.pressure.toFixed(2);
              document.getElementById('alt-value').textContent = data.altitude.toFixed(2);
              
              // Update time and uptime
              document.getElementById('uptime').textContent = data.uptime;
              document.getElementById('localtime').textContent = data.localtime;
            })
            .catch(error => console.error('Error fetching sensor data:', error));
        }
        
        function fetchLogs() {
          fetch('/getlogs')
            .then(response => response.text())
            .then(data => {
              // Only update if content changed
              if (logsElement.innerHTML !== data) {
                const currentFilter = document.getElementById('log-filter').value;
                logsElement.innerHTML = data;
                
                // Reapply filter
                if (currentFilter !== 'all') {
                  filterLogs();
                }
                
                // Scroll to bottom if auto-scroll is enabled
                if (autoScroll) {
                  smoothScrollToBottom();
                }
              }
            });
        }
        
        // Update logs every second
        setInterval(fetchLogs, 1000);
        // Update status every 2 seconds
        setInterval(updateStatus, 2000);
        // Update sensor data every second
        setInterval(updateSensorData, 1000);
        
        // Initial load
        document.addEventListener('DOMContentLoaded', function() {
          // Open all panels by default on desktop
          if (window.innerWidth > 768) {
            document.querySelectorAll('.panel').forEach(panel => {
              panel.classList.add('active');
              panel.querySelector('.material-icons-outlined:last-child').textContent = 'expand_less';
            });
          }
          
          updateStatus();
          updateSensorData();
          smoothScrollToBottom();
        });
      </script>
    </body>
    </html>
  )rawliteral";
  
  return page;
}

void setup() {
  Serial.begin(115200);
  startTime = millis();

  // Initialize logs array
  for (int i = 0; i < 20; i++) {
    logs[i] = "";
  }

  // Initialize sensors
  Wire.begin(47, 48);
  
  // Initialize BH1750
  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23)) {
    Serial.println("BH1750 initialized successfully");
    addLog("success", "BH1750 light sensor initialized");
  } else {
    Serial.println("Failed to initialize BH1750!");
    addLog("error", "Failed to initialize BH1750 light sensor");
  }
  
  // Initialize ADS1115
  if (!ads.begin()) {
    Serial.println("Failed to initialize ADS1115!");
    addLog("error", "Failed to initialize ADS1115 sensor");
    while (1);
  }
  addLog("success", "ADS1115 sensor initialized");
  
  // Initialize BME280
  if (!bme.begin(0x77, &Wire)) {  // Try 0x76 if 0x77 doesn't work
    Serial.println("Failed to initialize BME280!");
    addLog("error", "Failed to initialize BME280 sensor");
  } else {
    Serial.println("BME280 initialized successfully");
    addLog("success", "BME280 sensor initialized");
  }
  
  // Connect to WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting to WiFi");
  addLog("info", "Connecting to WiFi...");
  
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }
  
  addLog("success", "Connected to WiFi!");
  addLog("info", "IP Address: " + WiFi.localIP().toString());
  
  // Initialize time
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  addLog("info", "Time service initialized");

  // Set up server routes
  server.on("/", handleRoot);
  server.on("/set", handleSetLabel);
  server.on("/pause", handlePause);
  server.on("/status", handleStatus);
  server.on("/wifi-status", handleWifiStatus);
  server.on("/sensor-data", handleSensorData);
  server.on("/getlogs", handleGetLogs);
  server.on("/toggle-dark-mode", handleToggleDarkMode);
  server.begin();
  addLog("info", "Web server started");
}

unsigned long lastSend = 0;
unsigned long lastSensorUpdate = 0;

void loop() {
  server.handleClient();

  // Update sensor readings every second
  if (millis() - lastSensorUpdate >= 1000) {
    lastSensorUpdate = millis();
    readSensor(rawValue, v_adcValue, v_sensorValue, rsValue, luxValue, tempValue, humValue, presValue, altValue);
  }

  // Send data to server every 2 seconds
  if (millis() - lastSend >= 2000) { 
    lastSend = millis();

    String json = "{";
    json += "\"label\":\"" + currentLabel + "\",";
    json += "\"timestamp\":" + String(millis()) + ",";
    json += "\"raw\":" + String(rawValue, 0) + ",";
    json += "\"v_adc\":" + String(v_adcValue, 3) + ",";
    json += "\"v_sensor\":" + String(v_sensorValue, 3) + ",";
    json += "\"Rs\":" + String(rsValue, 0) + ",";
    json += "\"lux\":" + String(luxValue, 2) + ",";
    json += "\"temperature\":" + String(tempValue, 2) + ",";
    json += "\"humidity\":" + String(humValue, 2) + ",";
    json += "\"pressure\":" + String(presValue, 2) + ",";
    json += "\"altitude\":" + String(altValue, 2);
    json += "}";

    if (isPaused) {
      addLog("warning", "Data not sent (paused): " + json);
    } else {
      addLog("info", "Sending: " + json);
      if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        http.begin(serverUrl);
        http.addHeader("Content-Type", "application/json");

        int httpResponseCode = http.POST(json);
        
        // Check for successful response (codes 200-299)
        if (httpResponseCode >= 200 && httpResponseCode < 300) {
          addLog("success", "POST success, code: " + String(httpResponseCode));
        } else if (httpResponseCode > 0) {
          // Server responded but with an error code
          addLog("error", "POST failed with code: " + String(httpResponseCode));
        } else {
          // No response received (connection failed)
          addLog("error", "POST failed: " + String(http.errorToString(httpResponseCode).c_str()));
        }
        http.end();
      } else {
        addLog("error", "WiFi not connected, data not sent");
      }
    }
  }
}
