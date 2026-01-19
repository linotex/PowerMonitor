#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#define WIFI_CONECTION_ATTEMS 60
#define WIFI_TRY_CONECTION_DELAY 1000

// Global variables declaration (defined in power_monitor.ino)
extern Preferences preferences;
extern String deviceHostname;
extern String deviceName;
extern String wifiSSID;
extern String wifiPassword;

// Display functions declaration (defined in display.h)
extern void displayMsg(const String& row1, const String& row2, const String& row3, const String& row4);

int attempts = 0;

// ========== WIFI IS CONNECTED OR NOT ==========
bool wifiIsConnected() {
  return WiFi.status() == WL_CONNECTED;
}

String getRSSI() {
  return String(WiFi.RSSI());
}

// ========== SIMPLE MESSAGE TRY ATTEMPS ==========
void displayTryingAttempts(int attempts) {
  displayMsg("Connecting WiFi", wifiSSID.substring(0, 14), "Waiting " + String(attempts + 1) + "/" + String(WIFI_CONECTION_ATTEMS), String("RSSI: ") + getRSSI());
}

// ========== GET CONNECTED IP ==========
String getIP() {
  return WiFi.localIP().toString();
}

void turnOffWiFi() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

// ========== TRY TO CONNECT TO WIFI ==========
void connectToWiFi() {
  if (wifiSSID == "") {
    return;
  }

  delay(1000);

  // Try to connect to saved network
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(deviceHostname.c_str());
  WiFi.begin(wifiSSID.c_str(), wifiPassword.c_str());
  WiFi.setTxPower(WIFI_POWER_19_5dBm); 

  int attempts = 0;

  displayTryingAttempts(attempts);

  //We are waiting 1 mins (60 attempts witn 1000 delay)
  while (!wifiIsConnected() && attempts < WIFI_CONECTION_ATTEMS) {
    delay(WIFI_TRY_CONECTION_DELAY);
    Serial.print(".");
    attempts++;

    displayTryingAttempts(attempts);
  }

  if (wifiIsConnected()) {
    Serial.println("\nWiFi connected!");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

    displayMsg("Connected!", wifiSSID, "IP: " + getIP(), String("RSSI: ") + getRSSI());
    delay(500);

    return;
  }

  Serial.println("\nWiFi connection failed!");
  displayMsg("WiFi connection failed!");
}

// ========== GENERATE RANDOM WIFI AP PASSWORD ==========
String generateAPPassword() {
  // Get MAC address
  uint64_t mac = ESP.getEfuseMac();
  
  // Convert to hex (lowercase) and take last 8 chars
  String password = String((uint32_t)mac, HEX);
  
  // If less than 8 chars - add zeros at start
  while (password.length() < 8) {
    password = "0" + password;
  }
  
  // Take last 8 chars
  password = password.substring(password.length() - 8);
  
  Serial.println("Generated AP password: " + password);
  
  return password;
}

// ========== SETUP WIFI ==========
void setupWiFi() {
  // Try to connect to saved network
  connectToWiFi();

  if (wifiIsConnected()) {
    return;
  }

  // Create AP if not connected
  String apSSID = "PowerMon";
  Serial.println("Creating AP: " + apSSID);

  String password = generateAPPassword();

  WiFi.mode(WIFI_AP);

  bool apStarted = WiFi.softAP(apSSID.c_str(), password);
  WiFi.setTxPower(WIFI_POWER_8_5dBm);

  displayMsg("WiFi Setup Mode", apSSID, String("Pass: ") + password, WiFi.softAPIP().toString());
  delay(3000);

  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());

  Serial.print("AP started: ");
  Serial.println(apStarted ? "YES" : "NO");
}

#endif