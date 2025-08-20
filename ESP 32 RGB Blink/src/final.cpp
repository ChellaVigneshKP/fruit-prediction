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
#define SEALEVELPRESSURE_HPA (1013.25) // Adjust to your local pressure
float tempValue = 0;
float humValue = 0;
float presValue = 0;
float altValue = 0;

// ====== WIFI CONFIG ======
#define WIFI_SSID "Chella_Wave_2.4"
#define WIFI_PASS "Yellow_house1&2"

// ====== NTP CONFIG ======
const char *ntpServer = "time.google.com";
const long gmtOffset_sec = 19800; // +5:30 for IST
const int daylightOffset_sec = 0;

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
void addLog(String type, String message)
{
  String logClass = "log-" + type;
  String timestamp = String(millis() / 1000) + "s";
  String icon = "";

  if (type == "success")
    icon = "✓";
  else if (type == "error")
    icon = "✗";
  else if (type == "warning")
    icon = "⚠";
  else if (type == "info")
    icon = "ℹ";

  String logEntry = "<div class='log-entry " + logClass + "'><span class='log-timestamp'>[" + timestamp + "]</span> <span class='log-icon'>" + icon + "</span> <span class='log-message'>" + message + "</span></div>";

  logs[logIndex] = logEntry;
  logIndex = (logIndex + 1) % 20;
  newLogAvailable = true;

  Serial.println("[" + timestamp + "] " + message);
}

// ====== TIME FUNCTIONS ======
String formatUptime()
{
  unsigned long seconds = millis() / 1000;
  unsigned long minutes = seconds / 60;
  unsigned long hours = minutes / 60;

  seconds %= 60;
  minutes %= 60;

  if (hours > 0)
  {
    return String(hours) + "h " + String(minutes) + "m " + String(seconds) + "s";
  }
  else if (minutes > 0)
  {
    return String(minutes) + "m " + String(seconds) + "s";
  }
  else
  {
    return String(seconds) + "s";
  }
}

String getLocalTime()
{
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo))
  {
    return "N/A";
  }

  char timeString[20];
  strftime(timeString, sizeof(timeString), "%H:%M:%S", &timeinfo);
  return String(timeString);
}

// ====== SERVER HANDLERS ======
void handleRoot()
{
  server.send(200, "text/html", htmlPage());
}

void handleSetLabel()
{
  if (server.hasArg("label"))
  {
    currentLabel = server.arg("label");
    addLog("info", "Label changed to: " + currentLabel);
  }
  server.send(200, "application/json", "{\"success\":true}");
}

void handlePause()
{
  isPaused = !isPaused;
  addLog("info", isPaused ? "Data sending paused" : "Data sending resumed");
  server.send(200, "application/json", "{\"success\":true}");
}

void handleStatus()
{
  String json = "{";
  json += "\"label\":\"" + currentLabel + "\",";
  json += "\"isPaused\":" + String(isPaused ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void handleWifiStatus()
{
  String json = "{";
  json += "\"connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false");
  json += "}";
  server.send(200, "application/json", json);
}

void handleSensorData()
{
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

void handleGetLogs()
{
  String logHtml;
  // Return logs in chronological order (newest at bottom)
  for (int i = 0; i < 20; i++)
  {
    int idx = (logIndex + i) % 20;
    if (!logs[idx].isEmpty())
    {
      logHtml += logs[idx];
    }
  }
  server.send(200, "text/html", logHtml);
}

void handleToggleDarkMode()
{
  darkMode = !darkMode;
  server.send(200, "application/json", "{\"success\":true}");
}

// ====== SENSOR READ ======
void readSensor(float &raw, float &v_adc, float &v_sensor, float &Rs, float &lux, float &temp, float &hum, float &pres, float &alt)
{
  // Read BH1750 light sensor
  lux = lightMeter.readLightLevel();

  // Read ADS1115 sensor
  ads.readADC(0);

  const int N = 8;
  long sum = 0;
  for (int i = 0; i < N; i++)
  {
    sum += ads.readADC(0);
    delay(5);
  }
  raw = sum / (float)N;
  v_adc = raw * (ADS_VREF / ADS_MAX);
  v_sensor = v_adc * ((Rtop + Rbot) / Rbot);
  Rs = (v_sensor > 0.001) ? (VC * RL / v_sensor) - RL : -1;

  // Read BME280 sensor
  temp = bme.readTemperature();                 // °C
  hum = bme.readHumidity();                     // %
  pres = bme.readPressure() / 100.0F;           // hPa
  alt = bme.readAltitude(SEALEVELPRESSURE_HPA); // meters
}

String htmlPage()
{
  String pauseButtonText = isPaused ? "Resume" : "Pause";
  String selectedClean = currentLabel == "clean_air" ? "selected" : "";
  String selectedRaw = currentLabel == "raw_fruit" ? "selected" : "";
  String selectedRipe = currentLabel == "ripe_fruit" ? "selected" : "";
  String darkModeClass = darkMode ? "dark-mode" : "";
  String darkModeIcon = darkMode ? "light_mode" : "dark_mode";
  String wifiStatusClass = WiFi.status() == WL_CONNECTED ? "connected" : "disconnected";
  String wifiStatusText = WiFi.status() == WL_CONNECTED ? "Connected" : "Disconnected";
  String sendingStatusClass = isPaused ? "sending-paused" : "sending-active";
  String sendingStatusText = isPaused ? "Paused" : "Active";

  String page = R"rawliteral(
    <!DOCTYPE html>
    <html class=")rawliteral" +
                darkModeClass + R"rawliteral(" lang="en">
    <head>
      <meta charset="UTF-8">
      <meta name="viewport" content="width=device-width, initial-scale=1.0">
      <title>FruitSense Pro | IoT Sensor Dashboard</title>
      <link href="https://fonts.googleapis.com/css2?family=Inter:wght@300;400;500;600;700&display=swap" rel="stylesheet">
      <link href="https://fonts.googleapis.com/icon?family=Material+Icons+Round" rel="stylesheet">
      <style>
        :root {
          /* Modern color palette */
          --primary: #4361ee;
          --primary-dark: #3a56d4;
          --primary-light: #627efe;
          --secondary: #7209b7;
          --accent: #06d6a0;
          
          /* Neutral colors - Light theme */
          --background: #f8fafc;
          --surface: #ffffff;
          --surface-elevated: #ffffff;
          --on-primary: #ffffff;
          --on-surface: #1e293b;
          --on-surface-light: #64748b;
          --border: #e2e8f0;
          --hover: #f1f5f9;
          
          /* Status colors */
          --success: #10b981;
          --error: #ef4444;
          --warning: #f59e0b;
          --info: #3b82f6;
          
          /* Shadows */
          --shadow-sm: 0 1px 2px 0 rgba(0, 0, 0, 0.05);
          --shadow: 0 4px 6px -1px rgba(0, 0, 0, 0.1), 0 2px 4px -1px rgba(0, 0, 0, 0.06);
          --shadow-lg: 0 10px 15px -3px rgba(0, 0, 0, 0.1), 0 4px 6px -2px rgba(0, 0, 0, 0.05);
          
          /* Dark theme variables */
          --dark-background: #0f172a;
          --dark-surface: #1e293b;
          --dark-surface-elevated: #334155;
          --dark-on-surface: #f1f5f9;
          --dark-on-surface-light: #94a3b8;
          --dark-border: #334155;
          --dark-hover: #334155;
        }
        
        .dark-mode {
          --background: var(--dark-background);
          --surface: var(--dark-surface);
          --surface-elevated: var(--dark-surface-elevated);
          --on-surface: var(--dark-on-surface);
          --on-surface-light: var(--dark-on-surface-light);
          --border: var(--dark-border);
          --hover: var(--dark-hover);
        }
        
        * {
          box-sizing: border-box;
          margin: 0;
          padding: 0;
        }
        
        html, body {
          height: 100%;
          scroll-behavior: smooth;
        }
        
        body {
          font-family: 'Inter', -apple-system, BlinkMacSystemFont, sans-serif;
          background-color: var(--background);
          color: var(--on-surface);
          line-height: 1.6;
          transition: background-color 0.3s ease, color 0.3s ease;
          display: flex;
          flex-direction: column;
          min-height: 100vh;
        }
        
        /* Layout */
        .app-container {
          display: flex;
          flex-direction: column;
          min-height: 100vh;
        }
        
        .sidebar {
          width: 100%;
          background: var(--surface);
          border-bottom: 1px solid var(--border);
          padding: 16px;
          transition: all 0.3s ease;
          position: sticky;
          top: 0;
          z-index: 100;
          box-shadow: var(--shadow-sm);
        }
        
        .sidebar-header {
          display: flex;
          align-items: center;
          justify-content: space-between;
          margin-bottom: 16px;
        }
        
        .main-content {
          flex: 1;
          padding: 16px;
          overflow-y: auto;
        }
        
        .logo {
          display: flex;
          align-items: center;
        }
        
        .logo-icon {
          background: linear-gradient(135deg, var(--primary), var(--secondary));
          color: white;
          width: 36px;
          height: 36px;
          border-radius: 10px;
          display: flex;
          align-items: center;
          justify-content: center;
          margin-right: 12px;
          font-size: 18px;
        }
        
        .logo-text {
          font-weight: 700;
          font-size: 18px;
          background: linear-gradient(135deg, var(--primary), var(--secondary));
          -webkit-background-clip: text;
          -webkit-text-fill-color: transparent;
        }
        
        .mobile-menu-toggle {
          display: none;
          background: none;
          border: none;
          color: var(--on-surface);
          font-size: 24px;
          cursor: pointer;
          width: 40px;
          height: 40px;
          border-radius: 8px;
          align-items: center;
          justify-content: center;
        }
        
        .mobile-menu-toggle:hover {
          background-color: var(--hover);
        }
        
        .nav-container {
          max-height: 0;
          overflow: hidden;
          transition: max-height 0.3s ease;
        }
        
        .nav-container.active {
          max-height: 500px;
        }
        
        .nav-section {
          margin-bottom: 16px;
        }
        
        .nav-title {
          font-size: 12px;
          text-transform: uppercase;
          letter-spacing: 0.5px;
          color: var(--on-surface-light);
          margin-bottom: 12px;
          padding: 0 12px;
          font-weight: 600;
        }
        
        .nav-items {
          display: flex;
          flex-direction: column;
          gap: 4px;
        }
        
        .nav-item {
          display: flex;
          align-items: center;
          padding: 12px;
          border-radius: 8px;
          color: var(--on-surface-light);
          text-decoration: none;
          transition: all 0.2s;
          font-weight: 500;
        }
        
        .nav-item:hover {
          background-color: var(--hover);
          color: var(--primary);
        }
        
        .nav-item.active {
          background-color: var(--primary);
          color: white;
        }
        
        .nav-icon {
          margin-right: 12px;
          font-size: 20px;
        }
        
        /* Header */
        .header {
          display: flex;
          flex-direction: column;
          gap: 16px;
          margin-bottom: 24px;
          padding: 16px;
          background: var(--surface);
          border-radius: 12px;
          box-shadow: var(--shadow-sm);
          border: 1px solid var(--border);
        }
        
        .header-content {
          display: flex;
          justify-content: space-between;
          align-items: center;
          width: 100%;
        }
        
        .header-title {
          font-size: 20px;
          font-weight: 600;
        }
        
        .header-actions {
          display: flex;
          align-items: center;
          gap: 8px;
        }
        
        /* Cards */
        .card {
          background-color: var(--surface);
          border-radius: 12px;
          padding: 20px;
          margin-bottom: 20px;
          box-shadow: var(--shadow);
          border: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .card-header {
          display: flex;
          justify-content: space-between;
          align-items: center;
          margin-bottom: 16px;
        }
        
        .card-title {
          font-size: 18px;
          font-weight: 600;
          display: flex;
          align-items: center;
          gap: 10px;
        }
        
        .card-actions {
          display: flex;
          gap: 8px;
        }
        
        /* Status Grid */
        .status-grid {
          display: grid;
          grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
          gap: 12px;
          margin-bottom: 20px;
        }
        
        .status-card {
          background: var(--surface);
          border-radius: 12px;
          padding: 16px;
          box-shadow: var(--shadow);
          border: 1px solid var(--border);
          display: flex;
          flex-direction: column;
          transition: all 0.3s ease;
        }
        
        .status-card:hover {
          transform: translateY(-2px);
          box-shadow: var(--shadow-lg);
        }
        
        .status-header {
          display: flex;
          align-items: center;
          margin-bottom: 12px;
        }
        
        .status-icon {
          width: 36px;
          height: 36px;
          border-radius: 10px;
          display: flex;
          align-items: center;
          justify-content: center;
          margin-right: 12px;
          font-size: 18px;
        }
        
        .wifi-icon {
          background-color: rgba(59, 130, 246, 0.1);
          color: var(--info);
        }
        
        .label-icon {
          background-color: rgba(139, 92, 246, 0.1);
          color: var(--secondary);
        }
        
        .send-icon {
          background-color: rgba(16, 185, 129, 0.1);
          color: var(--success);
        }
        
        .time-icon {
          background-color: rgba(245, 158, 11, 0.1);
          color: var(--warning);
        }
        
        .uptime-icon {
          background-color: rgba(99, 102, 241, 0.1);
          color: var(--primary);
        }
        
        .status-name {
          font-size: 13px;
          color: var(--on-surface-light);
          font-weight: 500;
        }
        
        .status-value {
          font-size: 18px;
          font-weight: 700;
          margin-top: 4px;
        }
        
        .wifi-connected {
          color: var(--success);
        }
        
        .wifi-disconnected {
          color: var(--error);
        }
        
        .sending-active {
          color: var(--success);
        }
        
        .sending-paused {
          color: var(--error);
        }
        
        /* Sensor Grid */
        .sensor-grid {
          display: grid;
          grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
          gap: 16px;
          margin-bottom: 20px;
        }
        
        .sensor-card {
          background: var(--surface);
          border-radius: 12px;
          padding: 20px;
          box-shadow: var(--shadow);
          border: 1px solid var(--border);
          transition: all 0.3s ease;
        }
        
        .sensor-card:hover {
          transform: translateY(-2px);
          box-shadow: var(--shadow-lg);
        }
        
        .sensor-header {
          display: flex;
          align-items: center;
          margin-bottom: 16px;
        }
        
        .sensor-icon-container {
          width: 44px;
          height: 44px;
          border-radius: 12px;
          display: flex;
          align-items: center;
          justify-content: center;
          margin-right: 16px;
          font-size: 22px;
        }
        
        .light-icon {
          background: linear-gradient(135deg, #fcd34d, #f59e0b);
          color: white;
        }
        
        .gas-icon {
          background: linear-gradient(135deg, #6366f1, #8b5cf6);
          color: white;
        }
        
        .env-icon {
          background: linear-gradient(135deg, #06d6a0, #0d9488);
          color: white;
        }
        
        .sensor-title {
          font-size: 16px;
          font-weight: 600;
        }
        
        .sensor-value {
          font-size: 24px;
          font-weight: 700;
          margin-bottom: 8px;
          display: flex;
          align-items: baseline;
        }
        
        .sensor-unit {
          font-size: 14px;
          font-weight: 500;
          color: var(--on-surface-light);
          margin-left: 6px;
        }
        
        .sensor-details {
          display: grid;
          grid-template-columns: 1fr;
          gap: 10px;
          margin-top: 16px;
        }
        
        .sensor-detail {
          display: flex;
          flex-direction: column;
        }
        
        .detail-label {
          font-size: 12px;
          color: var(--on-surface-light);
          margin-bottom: 4px;
          font-weight: 500;
        }
        
        .detail-value {
          font-size: 14px;
          font-weight: 600;
        }
        
        /* Control Panel */
        .control-panel {
          display: grid;
          grid-template-columns: 1fr;
          gap: 20px;
          margin-bottom: 20px;
        }
        
        .control-card {
          background: var(--surface);
          border-radius: 12px;
          padding: 20px;
          box-shadow: var(--shadow);
          border: 1px solid var(--border);
        }
        
        .form-group {
          margin-bottom: 16px;
        }
        
        .form-label {
          display: block;
          margin-bottom: 8px;
          font-weight: 600;
          color: var(--on-surface);
          font-size: 14px;
        }
        
        select, button {
          width: 100%;
          padding: 12px 14px;
          border-radius: 10px;
          font-size: 14px;
          transition: all 0.2s;
          font-family: 'Inter', sans-serif;
          font-weight: 500;
          border: 1px solid var(--border);
          outline: none;
        }
        
        select {
          background-color: var(--surface);
          color: var(--on-surface);
          appearance: none;
          background-image: url("data:image/svg+xml;charset=UTF-8,%3csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='currentColor' stroke-width='2' stroke-linecap='round' stroke-linejoin='round'%3e%3cpolyline points='6 9 12 15 18 9'%3e%3c/polyline%3e%3c/svg%3e");
          background-repeat: no-repeat;
          background-position: right 14px center;
          background-size: 16px;
        }
        
        select:focus {
          border-color: var(--primary);
          box-shadow: 0 0 0 3px rgba(67, 97, 238, 0.15);
        }
        
        button {
          background-color: var(--primary);
          color: var(--on-primary);
          border: none;
          cursor: pointer;
          display: flex;
          align-items: center;
          justify-content: center;
          gap: 8px;
          transition: all 0.2s;
        }
        
        button:hover {
          background-color: var(--primary-dark);
          transform: translateY(-1px);
          box-shadow: 0 4px 12px rgba(67, 97, 238, 0.25);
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
        
        .btn-pause.paused:hover {
          background-color: #0da375;
        }
        
        /* Logs */
        .logs-container {
          background: var(--surface);
          border-radius: 12px;
          padding: 20px;
          box-shadow: var(--shadow);
          border: 1px solid var(--border);
        }
        
        .logs-header {
          display: flex;
          flex-direction: column;
          gap: 16px;
          margin-bottom: 16px;
        }
        
        .log-controls {
  display: flex;
  gap: 8px;
  flex-wrap: nowrap;
  align-items: center;
}
  .log-buttons {
  display: flex;
  gap: 8px;
}
        
        .log-filter {
          padding: 8px 12px;
          background: var(--surface);
          border: 1px solid var(--border);
          border-radius: 8px;
          color: var(--on-surface);
          font-family: 'Inter', sans-serif;
          cursor: pointer;
          font-size: 13px;
          font-weight: 500;
          min-width: 120px;
        }
        
        .logs {
          height: 300px;
          overflow-y: auto;
          background: var(--surface-elevated);
          border-radius: 8px;
          padding: 12px;
          font-family: 'JetBrains Mono', 'Fira Code', monospace;
          font-size: 12px;
          scroll-behavior: smooth;
        }
        
        .logs::-webkit-scrollbar {
          width: 6px;
        }
        
        .logs::-webkit-scrollbar-track {
          background: transparent;
          border-radius: 4px;
        }
        
        .logs::-webkit-scrollbar-thumb {
          background: var(--border);
          border-radius: 4px;
        }
        
        .logs::-webkit-scrollbar-thumb:hover {
          background: var(--on-surface-light);
        }
        
        .log-entry {
          margin-bottom: 10px;
          padding: 10px 12px;
          border-radius: 8px;
          display: flex;
          align-items: flex-start;
          line-height: 1.5;
          transition: all 0.2s;
          background: var(--background);
          flex-wrap: wrap;
        }
        
        .log-entry:last-child {
          margin-bottom: 0;
        }
        
        .log-timestamp {
          color: var(--on-surface-light);
          margin-right: 8px;
          flex-shrink: 0;
          font-size: 11px;
          font-weight: 500;
          min-width: 50px;
        }
        
        .log-icon {
          margin-right: 8px;
          font-weight: bold;
          flex-shrink: 0;
          width: 16px;
          text-align: center;
          font-size: 13px;
        }
        
        .log-message {
          flex-grow: 1;
          word-break: break-word;
          color: var(--on-surface);
          font-weight: 500;
          font-size: 12px;
        }
        
        .log-success {
          border-left: 4px solid var(--success);
          background-color: rgba(16, 185, 129, 0.08);
        }
        
        .log-error {
          border-left: 4px solid var(--error);
          background-color: rgba(239, 68, 68, 0.08);
        }
        
        .log-info {
          border-left: 4px solid var(--info);
          background-color: rgba(59, 130, 246, 0.08);
        }
        
        .log-warning {
          border-left: 4px solid var(--warning);
          background-color: rgba(245, 158, 11, 0.08);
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
        
        /* Buttons and toggles */
        .icon-button {
          width: 36px;
          height: 36px;
          border-radius: 8px;
          display: flex;
          align-items: center;
          justify-content: center;
          background: var(--surface);
          border: 1px solid var(--border);
          color: var(--on-surface);
          cursor: pointer;
          transition: all 0.2s;
          font-size: 18px;
        }
        
        .icon-button:hover {
          background: var(--hover);
          color: var(--primary);
        }
        
        .dark-mode-toggle {
          background: var(--surface);
          border: 1px solid var(--border);
          color: var(--on-surface);
        }
        
        .dark-mode-toggle:hover {
          background: var(--hover);
        }
        
        /* Footer */
        .footer {
          background-color: var(--surface);
          color: var(--on-surface-light);
          padding: 16px;
          text-align: center;
          font-size: 13px;
          border-top: 1px solid var(--border);
          margin-top: auto;
        }
        
        /* Animations */
        @keyframes fadeIn {
          from { opacity: 0; transform: translateY(10px); }
          to { opacity: 1; transform: translateY(0); }
        }
        
        @keyframes pulse {
          0% { opacity: 1; }
          50% { opacity: 0.5; }
          100% { opacity: 1; }
        }
        
        .fade-in {
          animation: fadeIn 0.5s ease forwards;
        }
        
        .pulse {
          animation: pulse 2s infinite;
        }
        
        /* Responsive */
        @media (min-width: 640px) {
          .app-container {
            flex-direction: row;
          }
          
          .sidebar {
            width: 260px;
            height: 100vh;
            position: fixed;
            border-right: 1px solid var(--border);
            border-bottom: none;
            padding: 24px 16px;
            overflow-y: auto;
          }
          
          .main-content {
            margin-left: 260px;
            width: calc(100% - 260px);
            padding: 24px;
          }
          
          .mobile-menu-toggle {
            display: none;
          }
          
          .nav-container {
            max-height: none;
            overflow: visible;
          }
          
          .header {
            flex-direction: row;
            align-items: center;
          }
          
          .header-content {
            align-items: center;
          }
          
          .logs-header {
            flex-direction: row;
            justify-content: space-between;
            align-items: center;
          }
          
          .sensor-details {
            grid-template-columns: 1fr 1fr;
          }
        }
        
        @media (min-width: 768px) {
          .status-grid {
            grid-template-columns: repeat(auto-fit, minmax(220px, 1fr));
          }
          
          .sensor-grid {
            grid-template-columns: repeat(auto-fit, minmax(320px, 1fr));
          }
          
          .control-panel {
            grid-template-columns: 1fr 1fr;
          }
          
          .logs-header {
            flex-direction: row;
          }
        }
        
        @media (min-width: 1024px) {
          .header {
            padding: 16px 24px;
          }
          
          .card {
            padding: 24px;
          }
          
          .status-card {
            padding: 20px;
          }
          
          .sensor-card {
            padding: 24px;
          }
          
          .control-card {
            padding: 24px;
          }
          
          .logs-container {
            padding: 24px;
          }
        }
        
        @media (max-width: 639px) {
          .mobile-menu-toggle {
            display: flex;
          }
          
          .nav-container {
            max-height: 0;
            overflow: hidden;
          }
          
          .nav-container.active {
            max-height: 500px;
          }
        }
        
        @media (max-width: 480px) {
          .header-actions {
            flex-wrap: wrap;
            justify-content: flex-end;
          }
          
          .status-grid {
            grid-template-columns: 1fr;
          }
          
          .sensor-grid {
            grid-template-columns: 1fr;
          }
          
          .log-controls {
            justify-content: space-between;
            width: 100%;
          }
          
          .log-filter {
            flex-grow: 1;
          }
        }

        @media (max-width: 768px) {
  .log-controls {
    flex-wrap: wrap;
    justify-content: space-between;
    width: 100%;
  }
  
  .log-filter {
    flex-grow: 1;
  }
  
  .log-buttons {
    margin-left: auto;
  }
}

        /* Fix for header actions alignment on large screens */
        @media (min-width: 1024px) {
          .header-actions {
            position: static;
            transform: none;
          }
        }

        /* Data transmission card specific styling */
        .transmission-card .card-title {
          align-items: center;
        }
        
        .transmission-icon {
          display: flex;
          align-items: center;
          justify-content: center;
          width: 28px;
          height: 28px;
          background: linear-gradient(135deg, var(--primary), var(--secondary));
          color: white;
          border-radius: 8px;
          font-size: 16px;
        }
      </style>
    </head>
    <body>
      <div class="app-container">
        <!-- Sidebar -->
        <aside class="sidebar">
          <div class="sidebar-header">
            <div class="logo">
              <div class="logo-icon">
                <span class="material-icons-round">sensors</span>
              </div>
              <div class="logo-text">FruitSense Pro</div>
            </div>
            <button class="mobile-menu-toggle" id="mobile-menu-toggle">
              <span class="material-icons-round">menu</span>
            </button>
          </div>
          
          <div class="nav-container" id="nav-container">
            <div class="nav-section">
              <div class="nav-title">Main Navigation</div>
              <div class="nav-items">
                <a href="#" class="nav-item active">
                  <span class="material-icons-round nav-icon">dashboard</span>
                  <span>Dashboard</span>
                </a>
                <a href="#" class="nav-item">
                  <span class="material-icons-round nav-icon">show_chart</span>
                  <span>Analytics</span>
                </a>
                <a href="#" class="nav-item">
                  <span class="material-icons-round nav-icon">notifications</span>
                  <span>Alerts</span>
                </a>
                <a href="#" class="nav-item">
                  <span class="material-icons-round nav-icon">settings</span>
                  <span>Settings</span>
                </a>
              </div>
            </div>
            
            <div class="nav-section">
              <div class="nav-title">System</div>
              <div class="nav-items">
                <a href="#" class="nav-item">
                  <span class="material-icons-round nav-icon">dns</span>
                  <span>Device Info</span>
                </a>
                <a href="#" class="nav-item">
                  <span class="material-icons-round nav-icon">history</span>
                  <span>History</span>
                </a>
                <a href="#" class="nav-item">
                  <span class="material-icons-round nav-icon">help</span>
                  <span>Help & Support</span>
                </a>
              </div>
            </div>
          </div>
        </aside>

        <!-- Main Content -->
        <main class="main-content">
          <div class="header">
            <div class="header-content">
              <h1 class="header-title">Sensor Dashboard</h1>
              <div class="header-actions">
                <button class="icon-button dark-mode-toggle" onclick="toggleDarkMode()" title="Toggle Dark Mode">
                  <span class="material-icons-round">)rawliteral" +
                darkModeIcon + R"rawliteral(</span>
                </button>
                <button class="icon-button" title="Notifications">
                  <span class="material-icons-round">notifications</span>
                </button>
                <button class="icon-button" title="User Profile">
                  <span class="material-icons-round">account_circle</span>
                </button>
              </div>
            </div>
          </div>
          
          <!-- Status Grid -->
          <div class="status-grid">
            <div class="status-card fade-in">
              <div class="status-header">
                <div class="status-icon wifi-icon">
                  <span class="material-icons-round">wifi</span>
                </div>
                <div>
                  <div class="status-name">WiFi Status</div>
                  <div class="status-value wifi-)rawliteral" +
                wifiStatusClass + R"rawliteral(" id="wifi-status">)rawliteral" + wifiStatusText + R"rawliteral(</div>
                </div>
              </div>
            </div>
            
            <div class="status-card fade-in" style="animation-delay: 0.1s">
              <div class="status-header">
                <div class="status-icon label-icon">
                  <span class="material-icons-round">label</span>
                </div>
                <div>
                  <div class="status-name">Current Label</div>
                  <div class="status-value" id="current-label">)rawliteral" +
                currentLabel + R"rawliteral(</div>
                </div>
              </div>
            </div>
            
            <div class="status-card fade-in" style="animation-delay: 0.2s">
              <div class="status-header">
                <div class="status-icon send-icon">
                  <span class="material-icons-round">send</span>
                </div>
                <div>
                  <div class="status-name">Sending Status</div>
                  <div class="status-value )rawliteral" +
                sendingStatusClass + R"rawliteral(" id="sending-status">)rawliteral" + sendingStatusText + R"rawliteral(</div>
                </div>
              </div>
            </div>
            
            <div class="status-card fade-in" style="animation-delay: 0.3s">
              <div class="status-header">
                <div class="status-icon uptime-icon">
                  <span class="material-icons-round">timer</span>
                </div>
                <div>
                  <div class="status-name">Uptime</div>
                  <div class="status-value" id="uptime">0s</div>
                </div>
              </div>
            </div>
            
            <div class="status-card fade-in" style="animation-delay: 0.4s">
              <div class="status-header">
                <div class="status-icon time-icon">
                  <span class="material-icons-round">schedule</span>
                </div>
                <div>
                  <div class="status-name">Local Time</div>
                  <div class="status-value" id="localtime">N/A</div>
                </div>
              </div>
            </div>
          </div>
          
          <!-- Sensor Cards Grid -->
          <div class="sensor-grid">
            <!-- BH1750 Light Sensor Card -->
            <div class="sensor-card fade-in">
              <div class="sensor-header">
                <div class="sensor-icon-container light-icon">
                  <span class="material-icons-round">light_mode</span>
                </div>
                <h3 class="sensor-title">BH1750 Light Sensor</h3>
              </div>
              <div class="sensor-value" id="lux-value">0.00<span class="sensor-unit">lux</span></div>
            </div>
            
            <!-- TGS2600 Sensor Card -->
            <div class="sensor-card fade-in" style="animation-delay: 0.1s">
              <div class="sensor-header">
                <div class="sensor-icon-container gas-icon">
                  <span class="material-icons-round">air</span>
                </div>
                <h3 class="sensor-title">TGS2600 Gas Sensor</h3>
              </div>
              <div class="sensor-value" id="rs-value">0<span class="sensor-unit">Ω</span></div>
              <div class="sensor-details">
                <div class="sensor-detail">
                  <div class="detail-label">Raw Value</div>
                  <div class="detail-value" id="raw-value">0</div>
                </div>
                <div class="sensor-detail">
                  <div class="detail-label">ADC Voltage</div>
                  <div class="detail-value" id="v-adc-value">0.000V</div>
                </div>
                <div class="sensor-detail">
                  <div class="detail-label">Sensor Voltage</div>
                  <div class="detail-value" id="v-sensor-value">0.000V</div>
                </div>
                <div class="sensor-detail">
                  <div class="detail-label">Resistance</div>
                  <div class="detail-value" id="rs-detail-value">0Ω</div>
                </div>
              </div>
            </div>
            
            <!-- BME280 Environmental Sensor Card -->
            <div class="sensor-card fade-in" style="animation-delay: 0.2s">
              <div class="sensor-header">
                <div class="sensor-icon-container env-icon">
                  <span class="material-icons-round">thermostat</span>
                </div>
                <h3 class="sensor-title">BME280 Environmental Sensor</h3>
              </div>
              <div class="sensor-details">
                <div class="sensor-detail">
                  <div class="detail-label">Temperature</div>
                  <div class="detail-value" id="temp-value">0.00°C</div>
                </div>
                <div class="sensor-detail">
                  <div class="detail-label">Humidity</div>
                  <div class="detail-value" id="hum-value">0.00%</div>
                </div>
                <div class="sensor-detail">
                  <div class="detail-label">Pressure</div>
                  <div class="detail-value" id="pres-value">0.00hPa</div>
                </div>
                <div class="sensor-detail">
                  <div class="detail-label">Altitude</div>
                  <div class="detail-value" id="alt-value">0.00m</div>
                </div>
              </div>
            </div>
          </div>
          
          <!-- Control Panel -->
          <div class="control-panel">
            <div class="control-card fade-in">
              <div class="card-header">
                <h2 class="card-title">
                  <span class="material-icons-round">sensors</span>
                  Sensor Configuration
                </h2>
              </div>
              <form id="label-form" onsubmit="event.preventDefault(); setLabel()">
                <div class="form-group">
                  <label for="label" class="form-label">Select Data Label</label>
                  <select name="label" id="label">
                    <option value="clean_air" )rawliteral" +
                selectedClean + R"rawliteral(>Clean Air</option>
                    <option value="raw_fruit" )rawliteral" +
                selectedRaw + R"rawliteral(>Raw Fruit</option>
                    <option value="ripe_fruit" )rawliteral" +
                selectedRipe + R"rawliteral(>Ripe Fruit</option>
                  </select>
                </div>
                <button type="submit">
                  <span class="material-icons-round">update</span>
                  Update Label
                </button>
              </form>
            </div>
            
            <div class="control-card fade-in transmission-card" style="animation-delay: 0.1s">
              <div class="card-header">
                <h2 class="card-title">
                  <span class="transmission-icon">
                    <span class="material-icons-round">data_usage</span>
                  </span>
                  Data Transmission
                </h2>
              </div>
              <form id="pause-form" onsubmit="event.preventDefault(); togglePause()">
                <div class="form-group">
                  <label class="form-label">Data Sending Control</label>
                  <button class="btn-pause )rawliteral" +
                (isPaused ? "paused" : "") + R"rawliteral(" type="submit" id="pause-button">
                    <span class="material-icons-round">)rawliteral" +
                (isPaused ? "play_arrow" : "pause") + R"rawliteral(</span>
                    )rawliteral" +
                pauseButtonText + R"rawliteral( Sending
                  </button>
                </div>
              </form>
              <div class="form-group">
                <label class="form-label">Transmission Interval</label>
                <select id="interval-selector">
                  <option value="2000">2 seconds</option>
                  <option value="5000">5 seconds</option>
                  <option value="10000">10 seconds</option>
                  <option value="30000">30 seconds</option>
                </select>
              </div>
            </div>
          </div>
          
          <!-- Logs Container -->
          <div class="logs-container fade-in" style="animation-delay: 0.2s">
            <div class="logs-header">
              <h2 class="card-title">
                <span class="material-icons-round">list_alt</span>
                System Logs
              </h2>
              <div class="log-controls">
                <select class="log-filter" id="log-filter" onchange="filterLogs()">
                  <option value="all">All Logs</option>
                  <option value="info">Info</option>
                  <option value="success">Success</option>
                  <option value="warning">Warning</option>
                  <option value="error">Error</option>
                </select>
                <div class="log-buttons">
                  <button class="icon-button" onclick="clearLogs()" title="Clear Logs">
                    <span class="material-icons-round">clear_all</span>
                  </button>
                  <button class="icon-button" onclick="exportLogs()" title="Export Logs">
                    <span class="material-icons-round">download</span>
                  </button>
                </div>
              </div>
            </div>
            <div class="logs" id="logs">
  )rawliteral";

  // Add existing logs in chronological order (newest at bottom)
  for (int i = 0; i < 20; i++)
  {
    int idx = (logIndex + i) % 20;
    if (!logs[idx].isEmpty())
    {
      page += logs[idx];
    }
  }

  page += R"rawliteral(
            </div>
          </div>
        </main>
      </div>
      
      <footer class="footer">
        FruitSense Pro &copy; 2023 | Chella Vignesh K P - M24DE3025 - MTP-2
      </footer>
      
      <script>
        // Track if user has manually scrolled up
        let userScrolledUp = false;
        const logsElement = document.getElementById('logs');
        let autoScroll = true;
        
        // Mobile menu toggle
        const mobileMenuToggle = document.getElementById('mobile-menu-toggle');
        const navContainer = document.getElementById('nav-container');
        
        if (mobileMenuToggle && navContainer) {
          mobileMenuToggle.addEventListener('click', function() {
            navContainer.classList.toggle('active');
            const icon = mobileMenuToggle.querySelector('.material-icons-round');
            icon.textContent = navContainer.classList.contains('active') ? 'close' : 'menu';
          });
        }
        
        // Check scroll position
        logsElement.addEventListener('scroll', function() {
          const isNearBottom = logsElement.scrollHeight - logsElement.scrollTop <= logsElement.clientHeight + 50;
          userScrolledUp = !isNearBottom;
          autoScroll = isNearBottom;
        });
        
        // Initialize components
        function initComponents() {
          // Initialize tooltips
          const tooltips = document.querySelectorAll('[title]');
          tooltips.forEach(el => {
            el.addEventListener('mouseenter', showTooltip);
            el.addEventListener('mouseleave', hideTooltip);
          });
          
          // Initialize animations
          const animatedElements = document.querySelectorAll('.fade-in');
          animatedElements.forEach((el, index) => {
            el.style.animationDelay = `${index * 0.1}s`;
          });
          
          // Set initial filter
          const filter = document.getElementById('log-filter').value;
          filterLogs(filter);
        }
        
        function showTooltip(e) {
          const tooltip = document.createElement('div');
          tooltip.className = 'tooltip';
          tooltip.textContent = e.target.getAttribute('title');
          document.body.appendChild(tooltip);
          
          const rect = e.target.getBoundingClientRect();
          tooltip.style.top = `${rect.top - tooltip.offsetHeight - 5}px`;
          tooltip.style.left = `${rect.left + rect.width / 2 - tooltip.offsetWidth / 2}px`;
        }
        
        function hideTooltip() {
          const tooltip = document.querySelector('.tooltip');
          if (tooltip) {
            tooltip.remove();
          }
        }
        
        function toggleDarkMode() {
          fetch('/toggle-dark-mode')
            .then(() => {
              document.documentElement.classList.toggle('dark-mode');
              const icon = document.querySelector('.dark-mode-toggle .material-icons-round');
              icon.textContent = document.documentElement.classList.contains('dark-mode') ? 'light_mode' : 'dark_mode';
              localStorage.setItem('darkMode', document.documentElement.classList.contains('dark-mode'));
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
          logsElement.scrollTo({
            top: logsElement.scrollHeight,
            behavior: 'smooth'
          });
        }
        
        function clearLogs() {
          if (confirm('Are you sure you want to clear all logs?')) {
            logsElement.innerHTML = '';
          }
        }
        
        function exportLogs() {
          const logEntries = logsElement.querySelectorAll('.log-entry');
          let logText = 'FruitSense Pro - System Logs\n';
          logText += 'Generated: ' + new Date().toLocaleString() + '\n\n';
          
          logEntries.forEach(entry => {
            if (entry.style.display !== 'none') {
              logText += entry.querySelector('.log-timestamp').textContent + ' ';
              logText += entry.querySelector('.log-message').textContent + '\n';
            }
          });
          
          const blob = new Blob([logText], { type: 'text/plain' });
          const url = URL.createObjectURL(blob);
          const a = document.createElement('a');
          a.href = url;
          a.download = 'fruitsense-logs-' + new Date().toISOString().split('T')[0] + '.txt';
          document.body.appendChild(a);
          a.click();
          document.body.removeChild(a);
          URL.revokeObjectURL(url);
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
              pauseButton.textContent = data.isPaused ? 'Resume Sending' : 'Pause Sending';
              pauseButton.className = data.isPaused ? 'btn-pause paused' : 'btn-pause';
              pauseButton.querySelector('.material-icons-round').textContent = data.isPaused ? 'play_arrow' : 'pause';
              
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
              document.getElementById('v-adc-value').textContent = data.v_adc.toFixed(3) + 'V';
              document.getElementById('v-sensor-value').textContent = data.v_sensor.toFixed(3) + 'V';
              document.getElementById('rs-detail-value').textContent = Math.round(data.rs) + 'Ω';
              
              // Update BME280 sensor
              document.getElementById('temp-value').textContent = data.temperature.toFixed(2) + '°C';
              document.getElementById('hum-value').textContent = data.humidity.toFixed(2) + '%';
              document.getElementById('pres-value').textContent = data.pressure.toFixed(2) + 'hPa';
              document.getElementById('alt-value').textContent = data.altitude.toFixed(2) + 'm';
              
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
        
        // Check for saved dark mode preference
        if (localStorage.getItem('darkMode') === 'true') {
          document.documentElement.classList.add('dark-mode');
          const icon = document.querySelector('.dark-mode-toggle .material-icons-round');
          if (icon) icon.textContent = 'light_mode';
        }
        
        // Update logs every second
        setInterval(fetchLogs, 1000);
        // Update status every 2 seconds
        setInterval(updateStatus, 2000);
        // Update sensor data every second
        setInterval(updateSensorData, 1000);
        
        // Initial load
        document.addEventListener('DOMContentLoaded', function() {
          initComponents();
          updateStatus();
          updateSensorData();
          smoothScrollToBottom();
          
          // Close mobile menu when clicking outside
          document.addEventListener('click', function(e) {
            if (window.innerWidth < 640 && 
                navContainer.classList.contains('active') &&
                !e.target.closest('.sidebar') &&
                !e.target.closest('.mobile-menu-toggle')) {
              navContainer.classList.remove('active');
              const icon = mobileMenuToggle.querySelector('.material-icons-round');
              if (icon) icon.textContent = 'menu';
            }
          });
        });
      </script>
    </body>
    </html>
  )rawliteral";

  return page;
}

void setup()
{
  Serial.begin(115200);
  startTime = millis();

  // Initialize logs array
  for (int i = 0; i < 20; i++)
  {
    logs[i] = "";
  }

  // Initialize sensors
  Wire.begin(47, 48);

  // Initialize BH1750
  if (lightMeter.begin(BH1750::CONTINUOUS_HIGH_RES_MODE, 0x23))
  {
    Serial.println("BH1750 initialized successfully");
    addLog("success", "BH1750 light sensor initialized");
  }
  else
  {
    Serial.println("Failed to initialize BH1750!");
    addLog("error", "Failed to initialize BH1750 light sensor");
  }

  // Initialize ADS1115
  if (!ads.begin())
  {
    Serial.println("Failed to initialize ADS1115!");
    addLog("error", "Failed to initialize ADS1115 sensor");
    while (1)
      ;
  }
  addLog("success", "ADS1115 sensor initialized");

  // Initialize BME280
  if (!bme.begin(0x77, &Wire))
  { // Try 0x76 if 0x77 doesn't work
    Serial.println("Failed to initialize BME280!");
    addLog("error", "Failed to initialize BME280 sensor");
  }
  else
  {
    Serial.println("BME280 initialized successfully");
    addLog("success", "BME280 sensor initialized");
  }

  // Connect to WiFi
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting to WiFi");
  addLog("info", "Connecting to WiFi...");

  while (WiFi.status() != WL_CONNECTED)
  {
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

void loop()
{
  server.handleClient();
  // Send data to server every 2 seconds
  if (millis() - lastSend >= 2000)
  {
    lastSend = millis();

    // 1. READ SENSORS FRESH FOR THIS SEND CYCLE
    float currentRaw, currentV_adc, currentV_sensor, currentRs, currentLux, currentTemp, currentHum, currentPres, currentAlt;
    readSensor(currentRaw, currentV_adc, currentV_sensor, currentRs, currentLux, currentTemp, currentHum, currentPres, currentAlt);

    // 2. CREATE JSON USING THE FRESHLY READ VALUES
    String json = "{";
    json += "\"label\":\"" + currentLabel + "\",";
    json += "\"timestamp\":" + String(millis()) + ",";
    json += "\"raw\":" + String(currentRaw, 0) + ",";
    json += "\"v_adc\":" + String(currentV_adc, 3) + ",";
    json += "\"v_sensor\":" + String(currentV_sensor, 3) + ",";
    json += "\"Rs\":" + String(currentRs, 0) + ",";
    json += "\"lux\":" + String(currentLux, 2) + ",";
    json += "\"temperature\":" + String(currentTemp, 2) + ",";
    json += "\"humidity\":" + String(currentHum, 2) + ",";
    json += "\"pressure\":" + String(currentPres, 2) + ",";
    json += "\"altitude\":" + String(currentAlt, 2);
    json += "}";

    // 3. UPDATE GLOBAL VARIABLES SO WEB UI GETS THE SAME LATEST VALUES
    rawValue = currentRaw;
    v_adcValue = currentV_adc;
    v_sensorValue = currentV_sensor;
    rsValue = currentRs;
    luxValue = currentLux;
    tempValue = currentTemp;
    humValue = currentHum;
    presValue = currentPres;
    altValue = currentAlt;

    if (isPaused)
    {
      addLog("warning", "Data not sent (paused): " + json);
    }
    else
    {
      addLog("info", "Sending: " + json);
      if (WiFi.status() == WL_CONNECTED)
      {
        HTTPClient http;
        http.begin(serverUrl);
        http.addHeader("Content-Type", "application/json");

        int httpResponseCode = http.POST(json);

        // Check for successful response (codes 200-299)
        if (httpResponseCode >= 200 && httpResponseCode < 300)
        {
          addLog("success", "POST success, code: " + String(httpResponseCode));
        }
        else if (httpResponseCode > 0)
        {
          // Server responded but with an error code
          addLog("error", "POST failed with code: " + String(httpResponseCode));
        }
        else
        {
          // No response received (connection failed)
          addLog("error", "POST failed: " + String(http.errorToString(httpResponseCode).c_str()));
        }
        http.end();
      }
      else
      {
        addLog("error", "WiFi not connected, data not sent");
      }
    }
  }
}
