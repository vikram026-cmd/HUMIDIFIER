// 16x2 I2C LCD. Line 1: temp + humidity. Line 2: date + time.
#include "config-HUMIDIFIER.h"
#include <LiquidCrystal_I2C.h>
#include <Wire.h>
#include <time.h>

static LiquidCrystal_I2C lcd(LCD_ADDRESS, 16, 2);
static char shown[2][17];                // what is on the screen now
static uint32_t startedAt, litAt;
static bool lit = false;

void lcdBegin() {
  Wire.begin(PIN_SDA, PIN_SCL);
  lcd.init();
  if (lit) lcd.backlight();
  else lcd.noBacklight();
  memset(shown, 0, sizeof(shown));         // redraw everything
  startedAt = millis();
}

void lcdLight() {
  if (!LCD_BACKLIGHT_MS) return;
  litAt = millis();
  lit = true;
  lcd.backlight();
}

// Writes a line only if it changed
static void line(uint8_t row, const char *text) {
  if (!strcmp(shown[row], text)) return;
  lcd.setCursor(0, row);
  lcd.print(text);
  strcpy(shown[row], text);
}

void lcdShow(const Status &s) {
  if (millis() - startedAt >= LCD_RESTART_MS) lcdBegin();  // recover a blank LCD

  if (lit && millis() - litAt >= LCD_BACKLIGHT_MS) {
    lit = false;
    lcd.noBacklight();
  }

  char raw[24], text[17];
  if (s.sensorOk) snprintf(raw, sizeof(raw), "T:%.1fC H:%.1f%%", s.temperature, s.humidity);
  else strcpy(raw, "No sensor data");
  snprintf(text, sizeof(text), "%-16.16s", raw);
  if (s.relayOn && text[15] == ' ') text[15] = '*';   // * = relay on
  line(0, text);

  time_t now = time(nullptr);
  struct tm t;
  localtime_r(&now, &t);
  if (t.tm_year >= 124) strftime(raw, sizeof(raw), "%d-%m-%Y %H:%M", &t);
  else strcpy(raw, "Time not synced");
  snprintf(text, sizeof(text), "%-16.16s", raw);
  line(1, text);
}