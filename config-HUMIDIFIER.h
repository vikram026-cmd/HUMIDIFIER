#pragma once
#include <Arduino.h>

#define DEVICE_ID            "HUMIDIFIER-01"

// ---------- Wiring (change to match your board) ----------
#define PIN_DHT              4
#define DHT_TYPE             DHT11      // or DHT22
#define PIN_RELAY            16
#define RELAY_ACTIVE_LOW     true       // false if the relay switches on with HIGH
#define PIN_BUZZER           19         // buzzer signal pin
#define BUZZER_TONE_HZ       2000       // passive buzzer tone; 0 = active buzzer

// ---------- 16x2 I2C LCD ----------
#define PIN_SDA              21
#define PIN_SCL              22
#define LCD_BACKLIGHT_MS     15000UL    // light stays on this long (0 = never)
#define PIN_BUTTON           0          // BOOT button: hold 2 s to light the LCD
#define LCD_RESTART_MS       60000UL    // restart the LCD this often
#define LCD_ADDRESS          0x27
#define TIMEZONE             "IST-5:30" // India (UTC+5:30)

// ---------- Automation (relay and buzzer limits) ----------
#define HUM_RELAY_ON         50.0f      // relay ON below this humidity...
#define TEMP_RELAY_ON        32.0f      // ...or above this temperature
#define HUM_BUZZER_ON        50.0f
#define TEMP_BUZZER_ON       32.0f
#define HUM_HYST             2.0f       // stops chattering around a limit
#define TEMP_HYST            0.5f
#define HUM_HARD_OFF         90.0f      // AUTO never runs at or above this
#define MIN_SWITCH_MS        30000UL    // minimum time between AUTO relay switches
#define STARTUP_BEEP_MS      300        // alarm itself sounds continuously

// ---------- Sampling and logging ----------
#define SAMPLE_MS            2000UL
#define SAMPLES_PER_WINDOW   5          // Apps Script accepts 2 to 6
#define LOG_ONLINE_MS        10000UL    // keep under the 15 s dashboard offline timeout
#define LOG_OFFLINE_MS       60000UL
#define QUEUE_SIZE           720        // 12 h at one record per minute (RAM only)
#define BATCH_SIZE           20         // records per upload (script allows 60)
#define MAX_AGE_S            86000UL    // just under Apps Script MAX_AGE_S

// ---------- Network ----------
#define OVERRIDE_MS          15000UL    // Blynk override, then back to AUTO
#define WIFI_TRY_MS          15000UL    // search this long...
#define WIFI_RETRY_MS        120000UL   // ...then radio off this long
#define BLYNK_RETRY_MS       30000UL
#define BLYNK_TIMEOUT_MS     3000
#define BLYNK_MIN_MS         60000UL    // saves Blynk message quota
#define BLYNK_TEMP_STEP      0.5f
#define BLYNK_HUM_STEP       2.0f
#define HTTP_TIMEOUT_MS      20000
#define UPLOAD_RETRY_MS      30000UL
#define STUCK_MS             180000UL   // restart if a network task stops

// ---------- Power ----------
#define WIFI_POWER_SAVE      WIFI_PS_MAX_MODEM  // WIFI_PS_MIN_MODEM if Blynk lags
#define CPU_MHZ              80         // lowest speed that supports WiFi
#define LIGHT_SLEEP_OFFLINE  1          // set 0 while debugging
#define NETWORK_PERIOD_MS    100        // how often the network task runs

// ---------- Shared between files ----------
struct Status {
  float temperature = 0, humidity = 0;
  bool  sensorOk = false, relayOn = false, buzzer = false;
};

struct Record {
  uint32_t takenMs;
  float    temperature, humidity;
  uint8_t  relay, buzzer, samples;
};

Status controlStatus();                // HUMIDIFIER.ino
void   controlPress(bool relayOn);

void cloudBegin();                     // cloud-HUMIDIFIER.cpp
void cloudAdd(const Record &r);
void cloudKick();
bool cloudBusy();
bool cloudStuck();

void lcdBegin();                       // lcd-HUMIDIFIER.cpp
void lcdShow(const Status &s);
void lcdLight();                       // backlight on for a short time

void blynkBegin();                     // blynk-HUMIDIFIER.cpp
void blynkWake();
bool blynkRadioOn();
bool blynkStuck();