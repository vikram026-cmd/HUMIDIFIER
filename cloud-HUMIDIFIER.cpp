// Cloud: offline queue and upload to Google Apps Script
#include "private_credentials-HUMIDIFIER.h"
#include "config-HUMIDIFIER.h"
#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

// Ring buffer of unsent records; the oldest is dropped when full
struct Queue {
  Record   buf[QUEUE_SIZE];
  uint16_t head = 0, count = 0;
  uint32_t headSeq = 0;                           // sequence number of buf[head]

  void drop() {
    head = (head + 1) % QUEUE_SIZE;
    count--;
    headSeq++;
  }
  void push(const Record &r) {
    if (count == QUEUE_SIZE) drop();
    buf[(head + count++) % QUEUE_SIZE] = r;
  }
  uint16_t peek(Record *out, uint16_t max) const {
    uint16_t n = count < max ? count : max;
    for (uint16_t i = 0; i < n; i++) out[i] = buf[(head + i) % QUEUE_SIZE];
    return n;
  }
  void dropBefore(uint32_t seq) {
    while (count && (int32_t)(seq - headSeq) > 0) drop();
  }
};

// One entry of the Apps Script "batch" array
inline void formatRecord(char *out, size_t size, const Record &r, uint32_t ageS, bool comma) {
  snprintf(out, size,
           "%s{\"age_s\":%lu,\"temperature\":%.2f,\"humidity\":%.2f,"
           "\"relay\":\"%s\",\"buzzer\":\"%s\",\"sample_count\":%u}",
           comma ? "," : "", (unsigned long)ageS, r.temperature, r.humidity,
           r.relay ? "ON" : "OFF", r.buzzer ? "ON" : "OFF", r.samples);
}

static Queue records;
static portMUX_TYPE queueMux = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t uploadHandle;
static volatile bool uploading = false;
static volatile uint32_t failedAt = 0;          // 0 = last upload was fine

static volatile uint32_t beatAt = 0;            // last upload progress

// One TLS connection at a time (less RAM), closed after each request
static WiFiClientSecure tls;
static HTTPClient http;

void cloudAdd(const Record &r) {
  portENTER_CRITICAL(&queueMux);
  records.push(r);
  portEXIT_CRITICAL(&queueMux);
}

void cloudKick() {
  if (!records.count || WiFi.status() != WL_CONNECTED) return;
  if (failedAt && millis() - failedAt < UPLOAD_RETRY_MS) return;
  portENTER_CRITICAL(&queueMux);                     // two tasks may call this
  bool start = !uploading;
  if (start) beatAt = millis();
  uploading = true;
  portEXIT_CRITICAL(&queueMux);
  if (start) xTaskNotifyGive(uploadHandle);
}

// True when the script confirms the data was saved
static bool post(const String &body) {
  if (!http.begin(tls, APPS_SCRIPT_URL)) {
    Serial.println("Upload failed: bad APPS_SCRIPT_URL");
    return false;
  }
  const char *wanted[] = {"Location"};
  http.collectHeaders(wanted, 1);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST((uint8_t *)body.c_str(), body.length());  // no copy
  String location = http.header("Location");
  String reply = (code > 0 && code != 302) ? http.getString() : String();
  http.end();

  // Apps Script answers 302; the JSON result is at the redirect address
  if (code == 302 && location.length() && http.begin(tls, location)) {
    code = http.GET();
    reply = code > 0 ? http.getString() : String();
    http.end();
  }

  if (code == 200 && reply.indexOf("\"success\":true") >= 0) return true;
  Serial.printf("Upload failed: %d %s, free heap %u\n%.200s\n", code,
                code < 0 ? HTTPClient::errorToString(code).c_str() : "",
                (unsigned)ESP.getFreeHeap(), reply.c_str());
  return false;
}

static bool uploadBatch() {
  static Record batch[BATCH_SIZE];
  portENTER_CRITICAL(&queueMux);
  uint32_t first = records.headSeq;
  uint16_t n = records.peek(batch, BATCH_SIZE);
  portEXIT_CRITICAL(&queueMux);

  static String body;                           // buffer reused every upload
  body = "{\"token\":\"" API_TOKEN "\",\"device_id\":\"" DEVICE_ID "\",\"batch\":[";
  body.reserve(body.length() + n * 110);
  char item[128];
  uint16_t added = 0;
  for (uint16_t i = 0; i < n; i++) {            // oldest to newest
    uint32_t age = (millis() - batch[i].takenMs) / 1000;
    if (age > MAX_AGE_S) continue;              // script would reject the batch
    formatRecord(item, sizeof(item), batch[i], age, added++);
    body += item;
  }
  body += "]}";
  if (added && !post(body)) return false;
  Serial.printf("Uploaded %u record(s)\n", added);

  portENTER_CRITICAL(&queueMux);
  records.dropBefore(first + n);
  portEXIT_CRITICAL(&queueMux);
  return true;
}

static void uploadTask(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);    // sleeps until there is work
    failedAt = 0;
    while (!failedAt && records.count && WiFi.status() == WL_CONNECTED) {
      beatAt = millis();
      if (!uploadBatch()) failedAt = millis();
      vTaskDelay(pdMS_TO_TICKS(200));
    }
    uploading = false;
  }
}

bool cloudBusy() { return uploading; }

bool cloudStuck() {
  uint32_t at = beatAt;                         // read before millis()
  return uploading && millis() - at >= STUCK_MS;
}

void cloudBegin() {
  tls.setInsecure();                            // certificate not checked
  tls.setHandshakeTimeout(HTTP_TIMEOUT_MS / 1000);   // never wait forever
  http.setConnectTimeout(HTTP_TIMEOUT_MS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.setReuse(false);
  xTaskCreatePinnedToCore(uploadTask, "upload", 8192, nullptr, 1, &uploadHandle, 0);
}