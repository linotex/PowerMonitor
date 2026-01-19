#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <Wire.h>
#include <Preferences.h>
#include <WebServer.h>
#include <ESPmDNS.h>

#include "hardware.h"
#include "display.h"
#include "adc.h"
#include "wifi_manager.h"
#include "telegram.h"
#include "web_config.h"

// ========== CONSTANTS ==========
#define RESET_ESP_BUTTON_TIMEOUT 3000 //milliseconds

// ========== DEEP SLEEP ==========
#define uS_TO_S_FACTOR 1000000ULL
RTC_DATA_ATTR bool rtc_powerStatus = false;
RTC_DATA_ATTR int rtc_bootCount = 0;

// ========== OLED ==========
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 32
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ========== VARIABLES ==========
Preferences preferences;
WiFiClientSecure client;
UniversalTelegramBot* bot = nullptr;
WebServer server(80);

// Settings (saving in EEPROM)
String deviceHostname = "";
String deviceName = "";
String wifiSSID = "";
String wifiPassword = "";
String botToken = "";
String chatID = "";
int checkInterval = 5;
bool lowBatteryAlert = true;

// States
bool powerStatus = false;
float powerVoltage = 0;
int batteryPercent = 0;
float batteryVoltage = 0;

// Telegram flags
bool startupMessageWasSent = false;
int attemptsStartupMsg = 0;

// loop flags
unsigned long prevConfigModeMillis = 0;
unsigned long prevCheckStatusMillis = 0;
bool isConfigMode = false;

// ========== SETUP ==========
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("Init");

  initPins();
  
  // OLED
  Wire.begin(SDA_PIN, SCL_PIN);

  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("OLED failed!");
    while(1);
  }
  
  // ========== FACTORY RESET ON BOOT ==========
  // ESP will restart if it is resetting
  if (btnIsPress()) {
    resetESP();
  }

  // Load config
  loadConfig();

  // ========== READ SENSORS ==========
  powerStatus = isPowerOn();
  powerVoltage = getPowerVoltage();
  batteryPercent = getBatteryPercent();
  batteryVoltage = getBatteryVoltage();
  printSensorStatus();  // Show in Serial Monitor

  // Connect to WiFi
  setupWiFi();

  delay(1000);

  // ========== TELEGRAM INIT ==========
  if (wifiIsConnected()) {
    attemptsStartupMsg++;
    displayMsg("Sending startup", "message", String("RSSI: ") + getRSSI());

    initTelegramBot();
    sendStartupMessage(attemptsStartupMsg);
  }

  // ========== START WEB SERVER ==========
  Serial.println("Web is starting");

  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/test", handleTest);  
  server.begin();

  Serial.println("Web server started");

  delay(1000);

  turnOffDisplay();
}

// ========== LOOP ==========
void loop() {
  server.handleClient();
  delay(10);

  if (!startupMessageWasSent) {
    if (!wifiIsConnected() && wifiSSID != "") {
      reconnectWiFi();
    }

    if (wifiIsConnected()) {
      attemptsStartupMsg++;
      powerStatus = isPowerOn();
      displayMsg("Resending startup", "message (" + String(attemptsStartupMsg) + ")", String("RSSI: ") + getRSSI(), String("UP: ") + String(getUpTime()));    
      delay(1000);

      initTelegramBot();
      sendStartupMessage(attemptsStartupMsg);

      if (startupMessageWasSent) {
        //turnOffWiFi();
        turnOffDisplay();
      } else if (attemptsStartupMsg >= 10) {
        //ESP.restart();
        // turnOffWiFi();
      }
    }
  }

  if (btnIsPress()) {
    isConfigMode = !isConfigMode;
    
    while (btnIsPress());

    if (!isConfigMode) {
      //turnOffWiFi();
      turnOffDisplay();
    }
  }

  if (millis() - prevCheckStatusMillis >= checkInterval * 60 * 1000 && startupMessageWasSent) {
    Serial.println("Check power status");
    prevCheckStatusMillis = millis();
    bool currentPowerStatus = isPowerOn();
    
    if (currentPowerStatus != powerStatus) {
      if (!wifiIsConnected()) {
        reconnectWiFi();
      }

      // Update ALL sensor values before sending message
      powerStatus = currentPowerStatus;
      powerVoltage = getPowerVoltage();
      batteryPercent = getBatteryPercent();
      batteryVoltage = getBatteryVoltage();

      String msg = "⚡ " + formatPowerStatus(powerStatus, powerVoltage) + "\n";
      msg += "🔋 " + formatBatteryStatus(batteryPercent, batteryVoltage) + "\n";
      msg += "⏰ UP: " + formattedUpTime() + "\n";
      msg += "📡 " + String("IP: ") + getIP();
      
      int attemptsPowerMsg = 1;

      initTelegramBot();

      while(!sendTelegramMessage(msg, attemptsPowerMsg)) {
        if (!wifiIsConnected()) {
          reconnectWiFi();
        }
        
        displayMsg("Resending power", "status message", String("RSSI: ") + getRSSI(), String("UP: ") + getUpTime());
        attemptsPowerMsg++;
        delay(1000);
      }

      //turnOffWiFi();
      turnOffDisplay();
    }
  }

  if (isConfigMode) {
    unsigned long currentMillis = millis();

    if (currentMillis - prevConfigModeMillis >= 1000) {
      prevConfigModeMillis = currentMillis;

      if (!wifiIsConnected()) {
        reconnectWiFi();
      }

      powerStatus = isPowerOn();
      powerVoltage = getPowerVoltage();
      batteryPercent = getBatteryPercent();
      batteryVoltage = getBatteryVoltage();

      displayMsg(
        String(deviceName) + " - UP: " + getUpTime(), 
        formatPowerStatus(powerStatus, powerVoltage), 
        formatBatteryStatus(batteryPercent, batteryVoltage), 
        String("IP: ") + getIP()
      );
    }
  }
}

// ========== RECONNECT WIFI =======
void reconnectWiFi() {
  Serial.println("Reconnect...");
  displayMsg("Reconnect WiFi...", String("RSSI: ") + String(WiFi.RSSI()), String("UP: ") + String(getUpTime()));
  
  turnOffWiFi();
  delay(1000);

  connectToWiFi();
}

// ========== LOAD CONFIG ==========
void loadConfig() {
  preferences.begin("config", true);

  deviceHostname = preferences.getString("hostname", "");
  deviceName = preferences.getString("devname", "");
  wifiSSID = preferences.getString("ssid", "");
  wifiPassword = preferences.getString("pass", "");
  botToken = preferences.getString("token", "");
  chatID = preferences.getString("chatid", "");
  checkInterval = preferences.getInt("interval", 5);
  lowBatteryAlert = preferences.getBool("lowalert", true);

  preferences.end();

  // Generate hostname if empty
  if (deviceHostname == "") {
    uint32_t chipId = 0;

    for (int i = 0; i < 17; i = i + 8) {
      chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
    }

    deviceHostname = "power-monitor-" + String(chipId, HEX);
  }

  if (deviceName == "") {
    deviceName = "PowerMon";
  }

  Serial.println("Config loaded:");
  Serial.println("  Hostname: " + deviceHostname);
  Serial.println("  Device: " + deviceName);
  Serial.println("  SSID: " + wifiSSID);
  Serial.println("  SSID Pass: " + wifiPassword);
}

// ========== RESET ESP ==========
void resetESP() {
  Serial.println("Button pressed on boot - checking for factory reset");
    
  // Show message "Hold for reset"
  displayMsg("FACTORY RESET", "", "Hold button", "for 3 seconds...");
  
  delay(RESET_ESP_BUTTON_TIMEOUT); // Wait
  
  if (digitalRead(BUTTON_PIN) == LOW) {
    // BUTTON STILL PRESSED - FACTORY RESET!
    Serial.println("FACTORY RESET STARTING!");
    
    // Show "Resetting..."
    displayMsg("FACTORY RESET", "", "Resetting...");
    
    // CLEAR ALL
    preferences.begin("config", false);
    preferences.clear();
    preferences.end();
    
    delay(1000);
    
    // Show "Complete!"
    displayMsg("FACTORY RESET", "Complete!", "Rebooting...", "Release button");
    
    Serial.println("FACTORY RESET COMPLETE! Rebooting...");
    
    // Wait until button released
    while(digitalRead(BUTTON_PIN) == LOW) {
      delay(10);
    }
    
    delay(100);
    
    turnOffDisplay();

    // REBOOT
    ESP.restart();
  } else {
    // Button released earlier - continue normal boot
    Serial.println("Button released - normal boot");
    turnOffDisplay();
  }
}

// ========= GET UPTIME ========
unsigned long getUpTime() {
  return millis() / 1000;
}

String formattedUpTime() {
  unsigned long totalSeconds = getUpTime();

  unsigned long hours = totalSeconds / 3600;
  unsigned long minutes = (totalSeconds % 3600) / 60;
  unsigned long seconds = totalSeconds % 60;
  
  char buf[50];
  
  if (hours > 0) {
    // Has hours: "2 h 23 min(s) 22 secs"
    sprintf(buf, "%lu h %lu min(s) %lu secs", hours, minutes, seconds);
  } else if (minutes > 0) {
    // Has minutes: "23 min(s) 45 secs"
    sprintf(buf, "%lu min(s) %lu secs", minutes, seconds);
  } else {
    // Only seconds: "45 secs"
    sprintf(buf, "%lu secs", seconds);
  }
  
  return String(buf);
}

bool btnIsPress() {
  return digitalRead(BUTTON_PIN) == LOW;
}