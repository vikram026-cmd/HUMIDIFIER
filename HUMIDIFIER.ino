// HUMIDIFIER-01 (ESP32) main file: sensor, rules, relay, buzzer, offline sleep
// Other files: config, cloud (Google), blynk (WiFi + Blynk), lcd, private_credentials
// Libraries  : Blynk, DHT sensor library, Adafruit Unified Sensor
#include "config-HUMIDIFIER.h"
#include <DHT.h>
#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_task_wdt.h>

// ---------- Rules ----------
// Averages SAMPLES_PER_WINDOW reads. add() returns true when a window is done.
struct Averager {
  float   sumT = 0, sumH = 0;
  uint8_t good = 0, total = 0, samples = 0;

  bool add(float t, float h, Status &s) {
    if (!isnan(t) && !isnan(h) && h >= 0 && h <= 100) {
      sumT += t;
      sumH += h;
      good++;
    }
    if (++total < SAMPLES_PER_WINDOW) return false;
    samples = good;
    s.sensorOk = good >= 2;
    if (s.sensorOk) {
      s.temperature = sumT / good;
      s.humidity = sumH / good;
    }
    sumT = sumH = 0;
    good = total = 0;
    return true;
  }
};

// ON below the humidity limit or above the temperature limit, with hysteresis
inline bool limitRule(const Status &s, float humOn, float tempOn, bool current) {
  if (!s.sensorOk) return false;                                   // fail safe
  if (s.humidity < humOn || s.temperature > tempOn) return true;
  if (s.humidity >= humOn + HUM_HYST && s.temperature <= tempOn - TEMP_HYST) return false;
  return current;
}

struct Relay {
  bool     on = false, manual = false;
  uint32_t manualAt = 0, changedAt = 0;

  void set(bool value, uint32_t now) {
    if (value == on) return;
    on = value;
    changedAt = now;
  }
  void press(bool value, uint32_t now) {          // Blynk override
    manual = true;
    manualAt = now;
    set(value, now);
  }
  bool expired(uint32_t now) {
    if (!manual || now - manualAt < OVERRIDE_MS) return false;
    manual = false;
    return true;
  }
  void automate(const Status &s, uint32_t now, bool immediately) {
    if (manual) return;
    bool want = s.humidity < HUM_HARD_OFF &&
                limitRule(s, HUM_RELAY_ON, TEMP_RELAY_ON, on && !immediately);
    if (immediately || !s.sensorOk || changedAt == 0 || now - changedAt >= MIN_SWITCH_MS)
      set(want, now);
  }
};

// ---------- Control task ----------
static DHT dht(PIN_DHT, DHT_TYPE);
static TaskHandle_t controlHandle;
static portMUX_TYPE statusMux = portMUX_INITIALIZER_UNLOCKED;
static Status sharedStatus;                      // shared copy, guarded by statusMux
static volatile int8_t pressed = -1;       // -1 none, 0 off, 1 on

void controlPress(bool relayOn) {
  pressed = relayOn;
  xTaskNotifyGive(controlHandle);                   // act at once
}

Status controlStatus() {
  portENTER_CRITICAL(&statusMux);
  Status copy = sharedStatus;
  portEXIT_CRITICAL(&statusMux);
  return copy;
}

static void writeRelay(bool on) {
  digitalWrite(PIN_RELAY, on != RELAY_ACTIVE_LOW);
}

static void buzzerBegin() {
#if BUZZER_TONE_HZ                                   // passive buzzer
  if (!ledcAttach(PIN_BUZZER, BUZZER_TONE_HZ, 8)) Serial.println("Buzzer setup failed");
  ledcWriteTone(PIN_BUZZER, 0);
#else                                                // active buzzer
  pinMode(PIN_BUZZER, OUTPUT);
#endif
}

static void buzzer(bool on) {
#if BUZZER_TONE_HZ
  ledcWriteTone(PIN_BUZZER, on ? BUZZER_TONE_HZ : 0);
#else
  digitalWrite(PIN_BUZZER, on);
#endif
}

// Light sleep when offline, otherwise block until the time is up or V0 is pressed
static void waitFor(uint32_t ms) {
  if (LIGHT_SLEEP_OFFLINE && ms > 20 && !blynkRadioOn() && !cloudBusy() &&
      !(BUZZER_TONE_HZ && controlStatus().buzzer)) {    // tone stops in sleep
    Serial.flush();
    esp_sleep_enable_timer_wakeup(ms * 1000ULL);
    esp_light_sleep_start();
    blynkWake();                          // check the WiFi retry timer
    vTaskDelay(pdMS_TO_TICKS(20));
  } else {
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms));
  }
}

static void controlTask(void *) {
  Status now;                              // owned by this task
  Relay relay;
  Averager average;
  uint32_t sampledAt = millis(), loggedAt = 0;
  bool sounding = false;
  esp_task_wdt_add(nullptr);               // reboot if this task ever hangs

  for (;;) {
    esp_task_wdt_reset();
    if (cloudStuck() || blynkStuck()) {      // last resort: never stay stuck
      Serial.println("Network task stuck: restarting");
      Serial.flush();
      ESP.restart();
    }
    bool newWindow = false;
    if (millis() - sampledAt >= SAMPLE_MS) {
      sampledAt = millis();
      float t = dht.readTemperature(false, true);      // force a fresh read
      newWindow = average.add(t, dht.readHumidity(), now);
    }

    if (newWindow) {
      now.buzzer = limitRule(now, HUM_BUZZER_ON, TEMP_BUZZER_ON, now.buzzer);
      relay.automate(now, millis(), false);
    }
    int8_t request = pressed;
    if (request >= 0) {
      pressed = -1;
      relay.press(request, millis());
    }
    if (relay.expired(millis())) relay.automate(now, millis(), true);

    if (relay.on != now.relayOn) {
      now.relayOn = relay.on;
      writeRelay(relay.on);
      lcdLight();
      Serial.printf("Relay %s (%s)\n", relay.on ? "ON" : "OFF", relay.manual ? "BLYNK" : "AUTO");
    }
    portENTER_CRITICAL(&statusMux);
    sharedStatus = now;
    portEXIT_CRITICAL(&statusMux);
    if (digitalRead(PIN_BUTTON) == LOW) lcdLight();
    lcdShow(now);                          // writes only what changed

    if (newWindow) {
      if (!now.sensorOk) {
        Serial.println("Sensor fault");
      } else {
        Serial.printf("T=%.1f H=%.1f relay=%s buzzer=%s\n", now.temperature, now.humidity,
                      now.relayOn ? "ON" : "OFF", now.buzzer ? "ON" : "OFF");
        uint32_t every = WiFi.status() == WL_CONNECTED ? LOG_ONLINE_MS : LOG_OFFLINE_MS;
        if (!loggedAt || millis() - loggedAt >= every - 500) {
          loggedAt = millis();
          cloudAdd({loggedAt, now.temperature, now.humidity,
                       now.relayOn, now.buzzer, average.samples});
        }
      }
      cloudKick();
    }

    if (now.buzzer != sounding) {          // stays on while the alarm lasts
      sounding = now.buzzer;
      buzzer(sounding);
    }

    uint32_t elapsed = millis() - sampledAt;
    if (elapsed < SAMPLE_MS) waitFor(SAMPLE_MS - elapsed);
  }
}

void setup() {
  writeRelay(false);                        // level first: no boot click
  pinMode(PIN_RELAY, OUTPUT);
  writeRelay(false);
  gpio_sleep_sel_dis((gpio_num_t)PIN_RELAY);   // hold outputs in light sleep
  gpio_sleep_sel_dis((gpio_num_t)PIN_BUZZER);
  gpio_sleep_sel_dis((gpio_num_t)PIN_SDA);
  gpio_sleep_sel_dis((gpio_num_t)PIN_SCL);
  setCpuFrequencyMhz(CPU_MHZ);              // relay is safe before anything else
  Serial.begin(115200);
  buzzerBegin();
  cloudBegin();
  lcdBegin();
  lcdLight();
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  dht.begin();
  buzzer(true);                             // startup test beep
  delay(STARTUP_BEEP_MS);
  buzzer(false);
  xTaskCreatePinnedToCore(controlTask, "control", 5120, nullptr, 3, &controlHandle, 1);
  blynkBegin();            // after control: Blynk calls into it
}

void loop() {
  vTaskDelete(nullptr);    // all work is done in tasks
}