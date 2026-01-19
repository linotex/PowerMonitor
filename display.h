#ifndef DISPLAY_H
#define DISPLAY_H

#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Global display object (declared in power_monitor.ino)
extern Adafruit_SSD1306 display;

// Initialize display
void initDisplay() {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
}

// Show message on screen (1-4 rows)
void displayMsg(const String& row1, const String& row2 = "", const String& row3 = "", const String& row4 = "") {
  initDisplay();

  display.println(row1);
  display.println(row2);
  display.println(row3);
  display.println(row4);

  display.display();
}

// Turn off display
void turnOffDisplay() {
  display.clearDisplay();
  display.display();
}

#endif