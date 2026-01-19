#ifndef TELEGRAM_H
#define TELEGRAM_H

#define TELEGRAM_TIMEOUT 3000

// Global variables declaration (defined in power_monitor.ino)
extern WiFiClientSecure client;
extern UniversalTelegramBot* bot;
extern String botToken;
extern String chatID;
extern String deviceName;
extern bool powerStatus;
extern int batteryPercent;
extern float batteryVoltage;
extern bool startupMessageWasSent;

extern void displayMsg(const String& row1, const String& row2, const String& row3, const String& row4);
extern bool wifiIsConnected();
extern String formattedUpTime();

void initTelegramBot() {
  //You have to be sure WIFI is connected
  if (botToken != "") {
    client.setTimeout(TELEGRAM_TIMEOUT);
    client.setInsecure();

    bot = new UniversalTelegramBot(botToken, client);

    Serial.println("Telegram bot initialized");
  } else {
    Serial.println("Telegram bot NOT initialized (no token or no WiFi)");
  }
}

bool sendTelegramMessage(String message, int attempts = 0) {
  if (bot == nullptr || chatID == "") {
    Serial.println("Cannot send Telegram: bot not initialized or no chatID");

    return false;
  }

  String fullMessage = deviceName + "\n" + message + "\n\nAttempts: " + String(attempts);

  Serial.println("Sending Telegram:\n" + fullMessage);

  bool sent = bot->sendMessage(chatID, fullMessage, "");

  if (sent) {
    Serial.println("Telegram sent OK");
    displayMsg("Telegram send OK");
    delay(500);
  } else {
    displayMsg("Telegram send FAILED");
    delay(500);
    Serial.println("Telegram send FAILED");
  }

  return sent;
}

// ======= SENDING STARTUP MESSAGE ========
void sendStartupMessage(int attempts = 0) {
  if (bot == nullptr || chatID == "") {
    Serial.println("Skipping startup message - bot not configured");
    return;
  }

  String msg = "🔄 Device started!\n";
  msg += "📡 IP: " + WiFi.localIP().toString() + "\n";
  msg += "⏰ UP: " + formattedUpTime() + "\n";
  msg += "⚡ Power: " + String(powerStatus ? "ON" : "OFF");

  Serial.println("Sending startup message...");
  startupMessageWasSent = sendTelegramMessage(msg, attempts);
}

void sendTestMessage() {
  if (bot == nullptr || chatID == "") {
    Serial.println("Cannot send test: bot not initialized or no chatID");
    
    return;
  }

  String msg = "✅ Test message OK!\n";
  msg += "Device: " + deviceName + "\n";
  msg += "⚡ Power: " + String(powerStatus ? "ON" : "OFF") + "\n";
  msg += "🔋 Battery: " + String(batteryPercent) + "%";

  Serial.println("Sending test message...");
  sendTelegramMessage(msg);
}

#endif