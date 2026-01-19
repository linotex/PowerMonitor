#ifndef HARDWARE_H
#define HARDWARE_H

#include <Arduino.h>

// Pins
#define BUTTON_PIN 4
#define POWER_ADC_PIN 2   // Power detector (5V voltage divider)
#define BATTERY_ADC_PIN 3 // Battery monitor
#define SDA_PIN 8
#define SCL_PIN 9

void initPins() {
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(POWER_ADC_PIN, INPUT);
  pinMode(BATTERY_ADC_PIN, INPUT);
}

#endif 