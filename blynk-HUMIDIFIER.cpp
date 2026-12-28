// WiFi and Blynk (the only file that includes Blynk)
// V0 override (then back to AUTO), V1 temperature, V2 humidity, V3 relay
#include "private_credentials-HUMIDIFIER.h"   // must come before Blynk
#include "config-HUMIDIFIER.h"
#include <BlynkSimpleEsp32.h>
#include <WiFi.h>

static TaskHandle_t blynkHandle;
static volatile bool radioOn = true;
static volatile uint32_t beatAt = 0;           // last time the task looped

bool blynkRadioOn() { return radioOn; }
bool blynkStuck() {
  uint32_t at = beatAt;                          // read before millis()
  return millis() - at >= STUCK_MS;
}
void blynkWake() { xTaskNotifyGive(blynkHandle); }

static bool sentRelay = false;

static void publishRelay(bool on) {
  sentRelay = on;
  Blynk.virtualWrite(V0, on);
  Blynk.virtualWrite(V3, on);
}

// Sends only real changes, to save the Blynk message quota
static void publishSensors(const Status &s, bool force) {
  static float sentT, sentH;
  static uint32_t sentAt = 0;
  if (!s.sensorOk) return;
  bool changed = fabsf(s.temperature - sentT) >= BLYNK_TEMP_STEP ||
                 fabsf(s.humidity - sentH) >= BLYNK_HUM_STEP;
  if (!force && sentAt && (!changed || millis() - sentAt < BLYNK_MIN_MS)) return;
  sentT = s.temperature;
  sentH = s.humidity;
  sentAt = millis();
  Blynk.virtualWrite(V1, sentT);
  Blynk.virtualWrite(V2, sentH);
}

BLYNK_CONNECTED() {                 // V0 is not synced: boot is always AUTO
  Serial.println("Blynk connected");
  Status s = controlStatus();
  publishRelay(s.relayOn);
  publishSensors(s, true);
}

BLYNK_WRITE(V0) {
  Serial.printf("Blynk V0 = %d\n", param.asInt());
  controlPress(param.asInt() != 0);
}

static void blynkTask(void *) {
  uint32_t changedAt = 0, connectedAt = 0, blynkTriedAt = 0;
  bool start = true, online = false;
  WiFi.persistent(false);
  Blynk.config(BLYNK_AUTH_TOKEN);

  for (;;) {
    beatAt = millis();
    if (start) {
      radioOn = true;
      changedAt = millis();
      WiFi.mode(WIFI_STA);
      WiFi.setSleep(WIFI_POWER_SAVE);           // modem sleep
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
      configTzTime(TIMEZONE, "pool.ntp.org", "time.google.com");  // clock sync
      start = false;
    }

    if (!radioOn) {
      start = millis() - changedAt >= WIFI_RETRY_MS;
      if (!start) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
      continue;
    }

    if (WiFi.status() != WL_CONNECTED) online = false;
    if (WiFi.status() == WL_CONNECTED) {
      if (!online) Serial.printf("WiFi connected %s\n", WiFi.localIP().toString().c_str());
      online = true;
      connectedAt = millis();
      if (Blynk.connected()) {
        Blynk.run();
        Status s = controlStatus();
        if (s.relayOn != sentRelay) publishRelay(s.relayOn);
        publishSensors(s, false);
      } else if (!blynkTriedAt || millis() - blynkTriedAt >= BLYNK_RETRY_MS) {
        blynkTriedAt = millis();
        Blynk.connect(BLYNK_TIMEOUT_MS);
      }
      cloudKick();
    } else if (millis() - max(changedAt, connectedAt) >= WIFI_TRY_MS && !cloudBusy()) {
      Blynk.disconnect();
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
      changedAt = millis();
      radioOn = false;                          // last: sleep is now allowed
      Serial.println("Offline: radio off");
    }
    vTaskDelay(pdMS_TO_TICKS(NETWORK_PERIOD_MS));
  }
}

void blynkBegin() {
  xTaskCreatePinnedToCore(blynkTask, "blynk", 8192, nullptr, 2, &blynkHandle, 1);
}