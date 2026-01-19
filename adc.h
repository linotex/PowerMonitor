#ifndef ADC_H
#define ADC_H

// Sensor constants
#define POWER_THRESHOLD 3100         // Power detect level (ADC raw)
#define BATTERY_CALIBRATION 0.000721 // Battery calibration factor
#define BATTERY_MIN_VOLTAGE 3.0      // Minimum voltage (0%)
#define BATTERY_MAX_VOLTAGE 4.2      // Maximum voltage (100%)
#define POWER_CALIBRATION 0.00065    // Power voltage calibration (adjust after testing!)

int getRawBatteryVoltage() {
  return analogRead(BATTERY_ADC_PIN);
}

int getRawPowerVoltage() {
  return analogRead(POWER_ADC_PIN);
}

// ========== BATTERY FUNCTIONS ==========
float getBatteryVoltage() {
  int rawValue = getRawBatteryVoltage();
  float voltage = rawValue * BATTERY_CALIBRATION * 2;

  Serial.print("Battery ADC raw: ");
  Serial.print(rawValue);
  Serial.print(" -> ");
  Serial.print(voltage, 2);
  Serial.println("V");

  return voltage;
}

int getBatteryPercent() {
  // Lookup table for Li-Ion
  const float v[] = {3.0, 3.3, 3.4, 3.5, 3.6, 3.7, 3.8, 3.9, 4.0, 4.1, 4.2};
  const int p[]   = {0,   5,   10,  20,  30,  50,  70,  80,  90,  95,  100};
  
  float voltage = getBatteryVoltage();

  // Below minimum
  if (voltage <= BATTERY_MIN_VOLTAGE) {
    return 0;
  }
  
  // Above maximum
  if (voltage >= BATTERY_MAX_VOLTAGE) {
    return 100;
  }
  
  // Find between which points and interpolate
  for (int i = 0; i < 10; i++) {
    if (voltage >= v[i] && voltage < v[i+1]) {
      // Linear interpolation
      return p[i] + (voltage - v[i]) * (p[i+1] - p[i]) / (v[i+1] - v[i]);
    }
  }
  
  return 0;
}

// ========== POWER VOLTAGE ==========
float getPowerVoltage() {
  int rawValue = getRawPowerVoltage();
  
  // Voltage divider (2x 10kΩ) divides by 2
  // So multiply by 2 to get actual input voltage
  float voltage = rawValue * POWER_CALIBRATION * 2;
  
  Serial.print("Power ADC raw: ");
  Serial.print(rawValue);
  Serial.print(" -> ");
  Serial.print(voltage, 2);
  Serial.println("V");
  
  return voltage;
}

// ========== POWER DETECTION ==========
bool isPowerOn() {
  int rawValue = analogRead(POWER_ADC_PIN);

  // Threshold: 3100 (middle between 2287 and 3976)
  // < 3100 = no external power
  // > 3100 = charger connected
  bool hasPower = (rawValue > POWER_THRESHOLD);

  Serial.print("Power ADC raw: ");
  Serial.print(rawValue);
  Serial.print(" -> ");
  Serial.println(hasPower ? "ON" : "OFF");

  return hasPower;
}

// ========== COMBINED STATUS ==========
String formatPowerStatus(bool powerStatus, float powerVoltage) {
  char buf[50];
  sprintf(buf, "POWER: %s (%.2fV)", powerStatus ? "ON" : "OFF", powerVoltage);

  return String(buf);
}

String formatBatteryStatus(int percent, float voltage) {
  char buf[50];
  sprintf(buf, "BTR: %d%% (%.2fV)", percent, voltage);

  return String(buf);
}

void printSensorStatus() {
  Serial.println("========== SENSOR STATUS ==========");

  bool powerStatus = isPowerOn();
  float powerVoltage = getPowerVoltage();
  float batteryVoltage = getBatteryVoltage();
  int batteryPercent = getBatteryPercent();

  Serial.println(formatPowerStatus(powerStatus, powerVoltage));
  Serial.println(formatBatteryStatus(batteryPercent, batteryVoltage));
  Serial.println("===================================");
}

#endif