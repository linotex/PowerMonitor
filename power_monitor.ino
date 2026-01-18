#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <Preferences.h>
#include <WebServer.h>
#include <ESPmDNS.h>

// ========== DEEP SLEEP ==========
#define uS_TO_S_FACTOR 1000000ULL
RTC_DATA_ATTR bool rtc_powerStatus = false;
RTC_DATA_ATTR int rtc_bootCount = 0;

// ========== PINS ==========
#define SDA_PIN 8
#define SCL_PIN 9
#define BUTTON_PIN 4
#define POWER_ADC_PIN 2     // Power detector (5V voltage divider)
#define BATTERY_ADC_PIN 3   // Battery monitor

// ========== CONSTANTS ==========
#define LONG_PRESS_TIME 3000         // 3 sec for long press
#define CONFIG_UPDATE_INTERVAL 5000  // Updating data in CONFIG MODE (millisecs)
#define DEBOUNCE_DELAY 1000          // Delay for debounce кнопки (millisecs)
#define POWER_THRESHOLD 3100         // Power detect level (ADC raw)
#define BATTERY_CALIBRATION 0.001446 // Battery calibration factor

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
int checkInterval = 5;  // mins
bool lowBatteryAlert = true;

// States
bool powerStatus = false;
bool lastPowerStatus = false;
int batteryPercent = 0;
bool isConfigMode = false;
bool configModeActive = false;
unsigned long lastBatteryWarning = 0;

// ========== ФУНКЦІЇ ДИСПЛЕЯ ==========
//Init display
void initDisplay() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);

  display.setCursor(0,0);
}

//Show info in Config Mode
void displayConfigMode() {
  initDisplay();

  // Рядок 1: Батарея
  display.print("BAT: ");
  display.print(batteryPercent);
  display.print("% (");
  display.print(getBatteryVoltage(), 2);
  display.println("V)");
  
  // Рядок 2: Пароль WiFi
  display.println("Pass: 12345678");
  
  // Рядок 3: IP
  display.println(WiFi.softAPIP().toString());
  
  // Рядок 4: URL
  display.println("/config");
  
  display.display();
}

void displayConnecting(int attempt) {
  initDisplay();

  display.println("Connecting WiFi...");
  display.print("Try ");
  display.print(attempt);
  display.println("/10");
  display.print("SSID: ");
  display.println(wifiSSID.substring(0, 14));
  display.println("Wait...");
  
  display.display();
}

void displayError(String error) {
  initDisplay();

  display.println("ERROR!");
  display.println(error.substring(0, 20));
  display.println("Reset: hold RST");
  display.println("on boot");
  
  display.display();
}

void displayNormal() {
  initDisplay();

  // Рядок 1: Батарея з вольтажем
  int rawValue = analogRead(BATTERY_ADC_PIN);
  float voltage = rawValue * BATTERY_CALIBRATION;
  
  // Обчислити відсотки ТУТ ЖЕ з того самого rawValue
  int percent = 0;
  if (voltage >= 4.2) {
    percent = 100;
  } else if (voltage <= 3.0) {
    percent = 0;
  } else {
    percent = (int)((voltage - 3.0) / (4.2 - 3.0) * 100.0);
  }
  
  display.print("BAT: ");
  display.print(percent);  // Свіжий відсоток!
  display.print("% ");
  display.print(voltage, 1);
  display.println("V");
  
  // Рядок 2: Живлення
  display.print("PWR: ");
  display.println(powerStatus ? "ON" : "OFF");
  
  // Рядок 3: IP адреса
  if (WiFi.status() == WL_CONNECTED) {
    display.println(WiFi.localIP().toString());
  } else if (isConfigMode) {
    display.println(WiFi.softAPIP().toString());
  } else {
    display.println("No WiFi");
  }
  
  // Рядок 4: URL
  display.println("/config");
  
  display.display();
}


// ========== ADC ФУНКЦІЇ ==========
float getBatteryVoltage() {
  int rawValue = analogRead(BATTERY_ADC_PIN);

  return rawValue * BATTERY_CALIBRATION;
}

bool readPowerStatus() {
  int rawValue = analogRead(POWER_ADC_PIN);
  
  // DEBUG
  Serial.print("Power ADC raw: ");
  Serial.print(rawValue);
  
  // Поріг: 3100 (посередині між 2287 та 3976)
  // < 3100 = немає зовнішнього живлення
  // > 3100 = є зарядка
  bool hasPower = (rawValue > POWER_THRESHOLD);
  
  Serial.print(" -> ");
  Serial.println(hasPower ? "ON" : "OFF");
  
  return hasPower;
}

int readBatteryPercent() {
  int rawValue = analogRead(BATTERY_ADC_PIN);
  
  // DEBUG
  Serial.print("Battery ADC raw: ");
  Serial.println(rawValue);
  
  // КАЛІБРОВАНА формула (емпірично виміряно)
  // При raw=2760 має бути 3.99V
  float voltage = rawValue * BATTERY_CALIBRATION;  // Калібрований коефіцієнт
  
  Serial.print("Battery voltage: ");
  Serial.print(voltage);
  Serial.println("V");
  
  // Лінійна інтерполяція для відсотків
  if (voltage >= 4.2) return 100;
  if (voltage <= 3.0) return 0;
  
  return (int)((voltage - 3.0) / (4.2 - 3.0) * 100.0);
}

// ========== TELEGRAM ==========

void sendTelegramMessage(String message) {
  if (bot == nullptr || chatID == "") {
    Serial.println("Telegram not configured");
    return;
  }
  
  String fullMessage = deviceName + ": " + message;
  bool sent = bot->sendMessage(chatID, fullMessage, "");
  
  Serial.print("Telegram message sent: ");
  Serial.println(sent ? "SUCCESS" : "FAILED");
}

void checkPowerChange() {
  powerStatus = readPowerStatus();
  batteryPercent = readBatteryPercent();
  
  // Перевірка зміни статусу живлення
  if (powerStatus != lastPowerStatus) {
    Serial.println("POWER STATUS CHANGED!");
    
    String msg = "";
    if (powerStatus) {
      msg = "⚡ Power ON! 🔋 Battery: " + String(batteryPercent) + "%";
    } else {
      msg = "🔌 Power OFF! 🔋 Battery: " + String(batteryPercent) + "%";
    }
    
    sendTelegramMessage(msg);  // Один раз! ✅
    lastPowerStatus = powerStatus;
  }
  
  // Попередження про низький заряд
  if (lowBatteryAlert && !powerStatus) {
    unsigned long now = millis();
    if (batteryPercent < 20 && (now - lastBatteryWarning > 3600000)) {
      String msg = "⚠️ LOW BATTERY: " + String(batteryPercent) + "%\n🔌 Connect power!";
      sendTelegramMessage(msg);
      lastBatteryWarning = now;
    }
  }
}

// ========== ВЕБ-СЕРВЕР ==========

void handleRoot() {
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
  html += "<title>Power Monitor Config</title>";
  html += "<style>";
  html += "body{font-family:Arial;max-width:500px;margin:50px auto;padding:20px;}";
  html += "input,select{width:100%;padding:10px;margin:10px 0;box-sizing:border-box;}";
  html += "button{width:100%;padding:15px;background:#4CAF50;color:white;border:none;cursor:pointer;font-size:16px;}";
  html += "button:hover{background:#45a049;}";
  html += ".test-btn{background:#2196F3;margin-top:5px;}";
  html += ".test-btn:hover{background:#0b7dda;}";
  html += "label{display:block;margin-top:15px;font-weight:bold;}";
  html += "</style></head><body>";
  
  html += "<h2>Power Monitor</h2>";
  html += "<form action='/save' method='POST'>";
  
  html += "<label>Hostname:</label>";
  html += "<input name='hostname' value='" + deviceHostname + "' placeholder='power-monitor-apt'>";
  
  html += "<label>Device Name (Telegram):</label>";
  html += "<input name='devicename' value='" + deviceName + "' placeholder='Lviv'>";
  
  html += "<label>WiFi SSID:</label>";
  html += "<input name='ssid' value='" + wifiSSID + "' required>";
  
  html += "<label>WiFi Password:</label>";
  html += "<input type='password' name='pass' value='" + wifiPassword + "'>";
  
  html += "<label>Telegram Bot Token:</label>";
  html += "<input name='token' value='" + botToken + "' required>";
  
  html += "<label>Telegram Chat ID:</label>";
  html += "<input name='chatid' value='" + chatID + "' required>";
  
  html += "<label>Check Interval:</label>";
  html += "<select name='interval'>";
  int intervals[] = {1, 3, 5, 10, 15, 30};
  for (int i : intervals) {
    html += "<option value='" + String(i) + "'";
    if (i == checkInterval) html += " selected";
    html += ">" + String(i) + " min</option>";
  }
  html += "</select>";
  
  html += "<label><input type='checkbox' name='lowalert' ";
  if (lowBatteryAlert) html += "checked";
  html += "> Low battery alert (<20%)</label>";
  
  html += "<button type='submit'>SAVE</button>";
  html += "</form>";
  
  html += "<form action='/test' method='POST'>";
  html += "<button type='submit' class='test-btn'>TEST TELEGRAM</button>";
  html += "</form>";
  
  html += "<p style='margin-top:30px;color:#666;font-size:12px;'>";
  html += "Power: " + String(powerStatus ? "ON" : "OFF") + "<br>";
  html += "Battery: " + String(batteryPercent) + "%<br>";
  html += "WiFi: " + String(WiFi.RSSI()) + " dBm<br>";
  html += "IP: " + (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString());
  html += "</p>";
  
  html += "</body></html>";
  
  server.send(200, "text/html", html);
}

void handleSave() {
  deviceHostname = server.arg("hostname");
  deviceName = server.arg("devicename");
  wifiSSID = server.arg("ssid");
  wifiPassword = server.arg("pass");
  botToken = server.arg("token");
  chatID = server.arg("chatid");
  checkInterval = server.arg("interval").toInt();
  lowBatteryAlert = server.hasArg("lowalert");
  
  Serial.println("Saving config:");
  Serial.println("  Hostname: " + deviceHostname);
  Serial.println("  Device: " + deviceName);
  Serial.println("  SSID: " + wifiSSID);
  Serial.println("  Token: " + botToken);
  Serial.println("  ChatID: " + chatID);
  
  preferences.begin("config", false);
  preferences.putString("hostname", deviceHostname);
  preferences.putString("devname", deviceName);
  preferences.putString("ssid", wifiSSID);
  preferences.putString("pass", wifiPassword);
  preferences.putString("token", botToken);
  preferences.putString("chatid", chatID);
  preferences.putInt("interval", checkInterval);
  preferences.putBool("lowalert", lowBatteryAlert);
  preferences.end();
  
  if (bot != nullptr) delete bot;
  client.setInsecure();
  bot = new UniversalTelegramBot(botToken, client);
  
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='3;url=/'>";
  html += "</head><body style='text-align:center;padding:50px;font-family:Arial;'>";
  html += "<h2>SAVED!</h2>";
  html += "<p>Rebooting in 3 seconds...</p>";
  html += "</body></html>";
  
  server.send(200, "text/html", html);
  
  delay(3000);
  ESP.restart();
}

void handleTest() {
  String msg = "TEST MESSAGE\n";
  msg += "Power: " + String(powerStatus ? "ON" : "OFF") + "\n";
  msg += "Battery: " + String(batteryPercent) + "%\n";
  msg += "WiFi: " + String(WiFi.RSSI()) + " dBm";
  
  bool success = false;
  if (bot != nullptr && chatID != "") {
    success = bot->sendMessage(chatID, deviceName + ": " + msg, "");
  }
  
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='3;url=/'>";
  html += "</head><body style='text-align:center;padding:50px;font-family:Arial;'>";
  if (success) {
    html += "<h2>MESSAGE SENT!</h2>";
  } else {
    html += "<h2>FAILED!</h2>";
    html += "<p>Check Token and Chat ID</p>";
  }
  html += "<p>Redirecting...</p>";
  html += "</body></html>";
  
  server.send(200, "text/html", html);
}

// ========== НАЛАШТУВАННЯ ==========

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
  
  if (deviceHostname == "") {
    uint32_t chipId = 0;
    for(int i=0; i<17; i=i+8) {
      chipId |= ((ESP.getEfuseMac() >> (40 - i)) & 0xff) << i;
    }
    deviceHostname = "power-monitor-" + String(chipId, HEX);
  }
  
  if (deviceName == "") {
    deviceName = "Lviv";
  }
  
  Serial.println("Config loaded:");
  Serial.println("  Hostname: " + deviceHostname);
  Serial.println("  Device: " + deviceName);
  Serial.println("  SSID: " + wifiSSID);
}

void setupWiFi() {
  if (wifiSSID != "") {
    Serial.println("Connecting to WiFi: " + wifiSSID);
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(deviceHostname.c_str());
    WiFi.begin(wifiSSID.c_str(), wifiPassword.c_str());
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      displayConnecting(attempts / 2);
      attempts++;
    }
    Serial.println();
    
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("WiFi connected!");
      Serial.print("IP: ");
      Serial.println(WiFi.localIP());
      
      MDNS.begin(deviceHostname.c_str());
      isConfigMode = false;
      return;
    } else {
      Serial.println("WiFi connection failed!");
    }
  }
  
  Serial.println("Starting AP mode");
  isConfigMode = true;
  WiFi.mode(WIFI_AP);
  WiFi.softAP(deviceHostname.c_str(), "12345678");
  
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
  
  displayConfigMode();
  
  MDNS.begin(deviceHostname.c_str());
}

void goToSleep() {
  // Налаштувати wake up sources
  
  // 1. Таймер (checkInterval хвилин)
  uint64_t sleepTime = checkInterval * 60 * uS_TO_S_FACTOR;
  esp_sleep_enable_timer_wakeup(sleepTime);
  Serial.print("Sleep timer: ");
  Serial.print(checkInterval);
  Serial.println(" min");
  
  // 2. Кнопка (GPIO4, LOW = натиснута) - ESP32-C3 метод
  esp_deep_sleep_enable_gpio_wakeup(BIT(GPIO_NUM_4), ESP_GPIO_WAKEUP_GPIO_LOW);
  Serial.println("Sleep button: GPIO4");
  
  // Вимкнути WiFi перед sleep
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  
  Serial.println("Entering deep sleep...\n");
  delay(100);
  
  // DEEP SLEEP!
  esp_deep_sleep_start();
}

// ========== SETUP ==========

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  // Збільшити лічильник завантажень
  rtc_bootCount++;
  Serial.println("\n=== BOOT #" + String(rtc_bootCount) + " ===");
  
  // Перевірка причини пробудження
  esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
  
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(POWER_ADC_PIN, INPUT);
  pinMode(BATTERY_ADC_PIN, INPUT);
  
  // OLED
  Wire.begin(SDA_PIN, SCL_PIN);
  if(!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println("OLED failed!");
    while(1);
  }
  
  // Завантажити конфіг
  loadConfig();
  
  // ========== ПЕРЕВІРКА КНОПКИ ==========
  if (wakeup_reason == ESP_SLEEP_WAKEUP_EXT0 || digitalRead(BUTTON_PIN) == LOW) {
    Serial.println("Woke up by BUTTON");
    
    // Підключитись до WiFi
    setupWiFi();
    
    // Читати стан
    powerStatus = readPowerStatus();
    batteryPercent = readBatteryPercent();
    
    // Перевірити ЧИ ДОВГЕ НАТИСКАННЯ (для конфігурації)
    unsigned long pressStart = millis();
    bool longPress = false;
    
    while(digitalRead(BUTTON_PIN) == LOW) {
      if (millis() - pressStart > LONG_PRESS_TIME && !longPress) {
        // Довге натискання - режим конфігурації!
        longPress = true;
        display.clearDisplay();
        display.setTextSize(1);
        display.setTextColor(SSD1306_WHITE);
        display.setCursor(0,0);
        display.println("CONFIG MODE");
        display.println("Release button");
        display.println("Web server ON");
        display.display();
        Serial.println("LONG PRESS - Config mode activated!");
      }
      
      // Показати екран поки тримаєш
      if (!longPress) {
        if (isConfigMode) {
          displayConfigMode();
        } else {
          displayNormal();
        }
      }
      delay(100);
    }
    
    // Кнопку відпустили
    if (longPress) {
      // РЕЖИМ КОНФІГУРАЦІЇ - залишаємось активними!
      Serial.println("Entering CONFIG MODE - staying awake");
      
      configModeActive = true;
      
      // Піднімаємо веб-сервер
      if (botToken != "" && WiFi.status() == WL_CONNECTED) {
        client.setInsecure();
        bot = new UniversalTelegramBot(botToken, client);
      }
      
      server.on("/", handleRoot);
      server.on("/config", handleRoot);
      server.on("/save", HTTP_POST, handleSave);
      server.on("/test", HTTP_POST, handleTest);
      server.begin();
      Serial.println("Web server started - CONFIG MODE");
      
      // Залишаємось активними - переходимо в LOOP режим
      return;
      
    } else {
      // Коротке натискання - показали екран і спимо
      display.clearDisplay();
      display.display();
      Serial.println("Short press - going to sleep");
      goToSleep();
      return;
    }
  }
  
  // ========== ЗВИЧАЙНА ПЕРЕВІРКА (таймер) ==========
  Serial.println("Woke up by TIMER");
  
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0,0);
  display.println("Checking...");
  display.display();
  
  // Підключитись до WiFi
  setupWiFi();
  
  // Telegram bot
  if (botToken != "" && WiFi.status() == WL_CONNECTED) {
    client.setInsecure();
    bot = new UniversalTelegramBot(botToken, client);
  }
  
  // Startup повідомлення (тільки при першому boot)
  if (rtc_bootCount == 1 && bot != nullptr && chatID != "" && WiFi.status() == WL_CONNECTED) {
    delay(2000);
    powerStatus = readPowerStatus();
    batteryPercent = readBatteryPercent();
    
    String msg = "🔄 Device started!\n";
    msg += powerStatus ? "⚡ Power: ON" : "🔌 Power: OFF";
    msg += "\n🔋 Battery: " + String(batteryPercent) + "%";
    sendTelegramMessage(msg);
    
    rtc_powerStatus = powerStatus;
  } else {
    // Звичайна перевірка
    powerStatus = readPowerStatus();
    batteryPercent = readBatteryPercent();
    
    // Перевірка зміни стану
    if (powerStatus != rtc_powerStatus) {
      Serial.println("POWER STATUS CHANGED!");
      
      String msg = "";
      if (powerStatus) {
        msg = "⚡ Power ON! 🔋 Battery: " + String(batteryPercent) + "%";
      } else {
        msg = "🔌 Power OFF! 🔋 Battery: " + String(batteryPercent) + "%";
      }
      
      sendTelegramMessage(msg);
      rtc_powerStatus = powerStatus;
    }
    
    // Попередження про низький заряд
    if (lowBatteryAlert && !powerStatus && batteryPercent < 20) {
      String msg = "⚠️ LOW BATTERY: " + String(batteryPercent) + "%\n🔌 Connect power!";
      sendTelegramMessage(msg);
    }
  }
  
  // Вимкнути екран
  display.clearDisplay();
  display.display();
  
  Serial.println("Check complete, going to sleep");
  
  // Йдемо спати
  goToSleep();
}

// ========== LOOP ==========
void loop() {
  // Config mode - веб-сервер активний
  if (configModeActive) {
    server.handleClient();
    
    // Перевірка кнопки для виходу
    static unsigned long lastPress = 0;
    if (digitalRead(BUTTON_PIN) == LOW && millis() - lastPress > DEBOUNCE_DELAY) {
      Serial.println("Exiting config mode");
      
      // Показати повідомлення
      display.clearDisplay();
      display.setTextSize(1);
      display.setTextColor(SSD1306_WHITE);
      display.setCursor(0,0);
      display.println("Exiting...");
      display.println("Release button");
      display.display();
      
      // ПОЧЕКАТИ поки кнопку відпустять!
      while(digitalRead(BUTTON_PIN) == LOW) {
        delay(50);
      }
      
      Serial.println("Button released");
      delay(500);  // Невелика пауза
      
      // Вимкнути екран
      display.clearDisplay();
      display.display();
      
      configModeActive = false;
      goToSleep();
      
      lastPress = millis();
    }
    
    // Оновлювати дані
    static unsigned long lastUpdate = 0;
    if (millis() - lastUpdate > CONFIG_UPDATE_INTERVAL) {
      powerStatus = readPowerStatus();
      batteryPercent = readBatteryPercent();
      lastUpdate = millis();
    }
    
    // Постійно показувати екран в CONFIG MODE
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    
    // Рядок 1: CONFIG MODE індикатор + батарея
    display.setCursor(0,0);
    display.print("CFG ");

    int rawValue = analogRead(BATTERY_ADC_PIN);
    float voltage = rawValue * BATTERY_CALIBRATION;

    // Обчислити відсотки з того самого rawValue
    int percent = 0;
    if (voltage >= 4.2) {
      percent = 100;
    } else if (voltage <= 3.0) {
      percent = 0;
    } else {
      percent = (int)((voltage - 3.0) / (4.2 - 3.0) * 100.0);
    }

    display.print(percent);
    display.print("% ");
    display.print(voltage, 1);
    display.println("V");
    
    // Рядок 2: Живлення
    display.print("PWR: ");
    display.println(powerStatus ? "ON" : "OFF");
    
    // Рядок 3: IP
    display.println(WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : WiFi.softAPIP().toString());
    
    // Рядок 4: Підказка
    display.println("Press to exit");
    
    display.display();
  }
  
  delay(100);
}