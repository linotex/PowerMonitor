#ifndef WEB_CONFIG_H
#define WEB_CONFIG_H

// Global variables declaration (defined in power_monitor.ino)
extern WebServer server;
extern Preferences preferences;
extern String deviceName;
extern String wifiSSID;
extern String wifiPassword;
extern String botToken;
extern String chatID;
extern int checkInterval;
extern bool lowBatteryAlert;

extern void sendTestMessage();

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
  html += "label{display:block;margin-top:15px;font-weight:bold;}";
  html += "</style></head><body>";

  html += "<h2>Power Monitor Config</h2>";
  html += "<form action='/save' method='POST'>";

  html += "<label>Device Name (Telegram):</label>";
  html += "<input name='devicename' value='" + deviceName + "' placeholder='Power Monitor' required>";

  html += "<label>WiFi SSID:</label>";
  html += "<input name='ssid' value='" + wifiSSID + "' required>";

  html += "<label>WiFi Password:</label>";
  html += "<input type='text' name='pass' value='" + wifiPassword + "'>";

  html += "<label>Telegram Bot Token:</label>";
  html += "<input name='token' value='" + botToken + "' required>";

  html += "<label>Telegram Chat ID:</label>";
  html += "<input name='chatid' value='" + chatID + "' required>";

  html += "<label>Check Interval (minutes):</label>";
  html += "<select name='interval'>";

  int intervals[] = { 1, 3, 5, 10, 15, 30 };

  for (int i : intervals) {
    html += "<option value='" + String(i) + "'";

    if (i == checkInterval) {
      html += " selected";
    };

    html += ">" + String(i) + " min</option>";
  }

  html += "</select>";
  html += "<label style='display:flex;align-items: center;'><input type='checkbox' name='lowalert' style='width: auto;margin-right: 8px;'";

  if (lowBatteryAlert) {
    html += "checked";
  }

  html += ">Low battery alert (<20%)</label>";
  html += "<button type='submit'>SAVE & REBOOT</button>";
  html += "</form>";

  // ======== SEND TEST TELEGRAM =======
  html += "<br>";
  html += "<form action='/test' method='GET'>";
  html += "<button type='submit' style='background:#2196F3;'>📱 TEST TELEGRAM</button>";
  html += "</form>";

  html += "</body></html>";

  server.send(200, "text/html", html);
}

void handleSave() {
  deviceName = server.arg("devicename");
  wifiSSID = server.arg("ssid");
  wifiPassword = server.arg("pass");
  botToken = server.arg("token");
  chatID = server.arg("chatid");
  checkInterval = server.arg("interval").toInt();
  lowBatteryAlert = server.hasArg("lowalert");

  Serial.println("Saving config...");

  preferences.begin("config", false);
  preferences.putString("devname", deviceName);
  preferences.putString("ssid", wifiSSID);
  preferences.putString("pass", wifiPassword);
  preferences.putString("token", botToken);
  preferences.putString("chatid", chatID);
  preferences.putInt("interval", checkInterval);
  preferences.putBool("lowalert", lowBatteryAlert);
  preferences.end();

  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='3;url=/'>";
  html += "</head><body style='text-align:center;padding:50px;font-family:Arial;'>";
  html += "<h2>✅ SAVED!</h2>";
  html += "<p>Rebooting in 3 seconds...</p>";
  html += "</body></html>";

  server.send(200, "text/html", html);

  delay(3000);
  ESP.restart();
}

void handleTest() {
  Serial.println("Test button pressed");
  
  // Send test message
  sendTestMessage();
  
  // Return response
  String html = "<!DOCTYPE html><html><head>";
  html += "<meta charset='UTF-8'>";
  html += "<meta http-equiv='refresh' content='3;url=/'>";
  html += "</head><body style='text-align:center;padding:50px;font-family:Arial;'>";
  html += "<h2>📱 Test Message Sent!</h2>";
  html += "<p>Check your Telegram</p>";
  html += "<p>Redirecting back...</p>";
  html += "</body></html>";
  
  server.send(200, "text/html", html);
}

#endif