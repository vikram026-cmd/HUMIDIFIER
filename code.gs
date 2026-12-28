
// ============================================================
// HUMIDIFIER - GOOGLE APPS SCRIPT API
// ESP32 -> Google Sheets
//
// POST : Single telemetry or batch telemetry
// GET  : ?action=health
//        ?action=ping
//        ?action=dashboard
//
// ESP32 performs 2-6 sample averaging.
// This API stores the averaged readings.
// ============================================================

const CONFIG = {
  SPREADSHEET_ID: "*****************",

  DATA_SHEET: "***************",

  API_TOKEN: "***********************************",

  DEVICE_ID: "************",

  MAX_BATCH: 60,
  MAX_AGE_S: 86400,
  MAX_LOG_RECORDS: 100,
  MAX_CHART_RECORDS: 2000,

  OFFLINE_TIMEOUT_MS: 15000,

  MIN_SAMPLE_COUNT: 2,
  MAX_SAMPLE_COUNT: 6,

  TIMEZONE: "Asia/Kolkata"
};

// Exact columns in your Google Sheet
const HEADERS = [
  "Timestamp",
  "Device ID",
  "Temperature",
  "Humidity",
  "Relay",
  "Buzzer"
];

// ============================================================
// SPREADSHEET FUNCTIONS
// ============================================================

function getSpreadsheet() {
  return SpreadsheetApp.openById(CONFIG.SPREADSHEET_ID);
}

function getDataSheet() {
  const ss = getSpreadsheet();
  let sheet = ss.getSheetByName(CONFIG.DATA_SHEET);

  if (!sheet) {
    sheet = ss.insertSheet(CONFIG.DATA_SHEET);
  }

  if (sheet.getLastRow() === 0) {
    sheet.getRange(1, 1, 1, HEADERS.length)
      .setValues([HEADERS]);
  }

  const actual = sheet
    .getRange(1, 1, 1, HEADERS.length)
    .getDisplayValues()[0];

  for (let i = 0; i < HEADERS.length; i++) {
    if (String(actual[i]).trim() !== HEADERS[i]) {
      throw new Error(
        "Header mismatch at column " + (i + 1) +
        ". Expected: " + HEADERS[i] +
        ", Found: " + actual[i]
      );
    }
  }

  sheet.setFrozenRows(1);

  return sheet;
}

// Run once manually from Apps Script editor
function setupHumidifierSheet() {
  const sheet = getDataSheet();

  sheet.setFrozenRows(1);

  sheet.getRange(1, 1, 1, HEADERS.length)
    .setFontWeight("bold");

  sheet.getRange("A:A")
    .setNumberFormat("yyyy-mm-dd hh:mm:ss");

  sheet.getRange("C:D")
    .setNumberFormat("0.00");

  Logger.log("HUMIDIFIER sheet setup successful.");
  Logger.log("Spreadsheet: " + getSpreadsheet().getName());
  Logger.log("Sheet: " + sheet.getName());
}

// ============================================================
// RESPONSE FUNCTIONS
// ============================================================

function jsonResponse(data) {
  return ContentService
    .createTextOutput(JSON.stringify(data))
    .setMimeType(ContentService.MimeType.JSON);
}

function fail(message) {
  return jsonResponse({
    success: false,
    project: "HUMIDIFIER",
    message: message
  });
}

// ============================================================
// VALIDATION FUNCTIONS
// ============================================================

function validNumber(value) {
  return value !== null &&
    value !== undefined &&
    value !== "" &&
    Number.isFinite(Number(value));
}

function validTemperature(value) {
  return validNumber(value) &&
    Number(value) >= -50 &&
    Number(value) <= 150;
}

function validHumidity(value) {
  return validNumber(value) &&
    Number(value) >= 0 &&
    Number(value) <= 100;
}

function normalizeState(value) {
  if (typeof value === "boolean") {
    return value ? "ON" : "OFF";
  }

  if (typeof value === "number") {
    if (value === 1) return "ON";
    if (value === 0) return "OFF";
  }

  const state = String(value).trim().toUpperCase();

  if (["ON", "TRUE", "1", "HIGH"].includes(state)) {
    return "ON";
  }

  if (["OFF", "FALSE", "0", "LOW"].includes(state)) {
    return "OFF";
  }

  throw new Error("Invalid relay/buzzer state: " + value);
}

function safeState(value) {
  try {
    return normalizeState(value);
  } catch (e) {
    return null;
  }
}

function getField(data, names) {
  for (let i = 0; i < names.length; i++) {
    if (Object.prototype.hasOwnProperty.call(data, names[i])) {
      return data[names[i]];
    }
  }

  return undefined;
}

function validateRecord(record) {
  const temperature = getField(record, [
    "temperature",
    "temp",
    "temperature_avg",
    "avg_temperature"
  ]);

  const humidity = getField(record, [
    "humidity",
    "hum",
    "humidity_avg",
    "avg_humidity"
  ]);

  const relay = getField(record, [
    "relay",
    "relay_status"
  ]);

  const buzzer = getField(record, [
    "buzzer",
    "buzzer_status"
  ]);

  if (!validTemperature(temperature)) {
    throw new Error("Invalid temperature.");
  }

  if (!validHumidity(humidity)) {
    throw new Error("Invalid humidity.");
  }

  if (relay === undefined || buzzer === undefined) {
    throw new Error("Missing relay or buzzer status.");
  }

  const sampleValue = getField(record, [
    "sample_count",
    "samples",
    "avg_count"
  ]);

  const sampleCount =
    sampleValue === undefined || sampleValue === null || sampleValue === ""
      ? 2
      : Number(sampleValue);

  if (
    !Number.isInteger(sampleCount) ||
    sampleCount < CONFIG.MIN_SAMPLE_COUNT ||
    sampleCount > CONFIG.MAX_SAMPLE_COUNT
  ) {
    throw new Error("Sample count must be between 2 and 6.");
  }

  return {
    temperature: Number(temperature),
    humidity: Number(humidity),
    relay: normalizeState(relay),
    buzzer: normalizeState(buzzer),
    sample_count: sampleCount
  };
}

// ============================================================
// BATCH PROCESSING
// ============================================================

// Batch must be ordered oldest to newest.
// age_s represents the age of each reading when received.

function batchRows(batch, deviceID, nowMs) {
  if (!Array.isArray(batch) || batch.length === 0) {
    throw new Error("Invalid batch.");
  }

  if (batch.length > CONFIG.MAX_BATCH) {
    throw new Error("Batch limit exceeded.");
  }

  const rows = [];

  // Reverse order so newest record is inserted first
  for (let i = batch.length - 1; i >= 0; i--) {
    const item = batch[i];

    if (!item || typeof item !== "object" || Array.isArray(item)) {
      throw new Error("Invalid batch record.");
    }

    const age = Number(item.age_s);

    if (
      !Number.isFinite(age) ||
      age < 0 ||
      age > CONFIG.MAX_AGE_S
    ) {
      throw new Error("Invalid age_s.");
    }

    const values = validateRecord(item);

    rows.push([
      new Date(nowMs - age * 1000),
      deviceID,
      values.temperature,
      values.humidity,
      values.relay,
      values.buzzer
    ]);
  }

  return rows;
}

// ============================================================
// ESP32 POST API
// ============================================================

function doPost(e) {
  const lock = LockService.getScriptLock();
  let locked = false;

  try {
    if (!e || !e.postData || !e.postData.contents) {
      return fail("Empty request body.");
    }

    let data;

    try {
      data = JSON.parse(e.postData.contents);
    } catch (error) {
      return fail("Invalid JSON.");
    }

    // API authentication
    if (!data.token || data.token !== CONFIG.API_TOKEN) {
      return fail("Invalid API token.");
    }

    const deviceID = String(
      data.device_id || CONFIG.DEVICE_ID
    ).trim();

    if (deviceID !== CONFIG.DEVICE_ID) {
      return fail("Invalid device ID.");
    }

    const nowMs = Date.now();

    let rows;
    let latest;

    // Batch upload
    if (Array.isArray(data.batch) && data.batch.length > 0) {
      rows = batchRows(data.batch, deviceID, nowMs);

      latest = {
        temperature: rows[0][2],
        humidity: rows[0][3],
        relay: rows[0][4],
        buzzer: rows[0][5]
      };

    } else {
      // Single upload
      const values = validateRecord(data);

      rows = [[
        new Date(nowMs),
        deviceID,
        values.temperature,
        values.humidity,
        values.relay,
        values.buzzer
      ]];

      latest = values;
    }

    locked = lock.tryLock(10000);

    if (!locked) {
      return fail("Server busy. Retry later.");
    }

    const sheet = getDataSheet();

    // Insert new readings at Row 2
    sheet.insertRowsBefore(2, rows.length);

    sheet.getRange(
      2,
      1,
      rows.length,
      HEADERS.length
    ).setValues(rows);

    sheet.getRange(2, 1, rows.length, 1)
      .setNumberFormat("yyyy-mm-dd hh:mm:ss");

    sheet.getRange(2, 3, rows.length, 2)
      .setNumberFormat("0.00");

    return jsonResponse({
      success: true,
      project: "HUMIDIFIER",
      device_id: deviceID,
      rows_saved: rows.length,
      timestamp: nowMs,
      latest: latest,
      message: "Telemetry saved successfully."
    });

  } catch (error) {
    return fail(String(error.message || error));

  } finally {
    if (locked) {
      lock.releaseLock();
    }
  }
}

// ============================================================
// DASHBOARD API
// ============================================================

function getDashboardData() {
  try {
    const sheet = getDataSheet();
    const lastRow = sheet.getLastRow();

    const base = {
      success: true,
      project: "HUMIDIFIER",
      deviceId: CONFIG.DEVICE_ID,
      offlineTimeout: CONFIG.OFFLINE_TIMEOUT_MS,
      sampleAveraging: {
        minimum: CONFIG.MIN_SAMPLE_COUNT,
        maximum: CONFIG.MAX_SAMPLE_COUNT
      }
    };

    if (lastRow < 2) {
      return Object.assign(base, {
        online: false,
        telemetryAge: null,
        latest: null,
        chartHistory: [],
        recentLog: [],
        totalRecords: 0,
        chartCount: 0,
        logCount: 0,
        serverTime: Date.now()
      });
    }

    const count = Math.min(
      lastRow - 1,
      CONFIG.MAX_CHART_RECORDS
    );

    const values = sheet
      .getRange(2, 1, count, HEADERS.length)
      .getValues();

    const records = values.map(function(row) {
      const timestamp = row[0] instanceof Date
        ? row[0].getTime()
        : new Date(row[0]).getTime();

      return {
        timestamp: timestamp,
        device_id: String(row[1] || ""),
        temperature: validTemperature(row[2])
          ? Number(row[2])
          : null,
        humidity: validHumidity(row[3])
          ? Number(row[3])
          : null,
        relay: safeState(row[4]),
        buzzer: safeState(row[5])
      };
    });

    // Newest first
    records.sort(function(a, b) {
      return b.timestamp - a.timestamp;
    });

    const validRecords = records.filter(function(record) {
      return Number.isFinite(record.timestamp);
    });

    const latest = validRecords.length
      ? validRecords[0]
      : null;

    const now = Date.now();

    let online = false;
    let telemetryAge = null;

    if (latest) {
      telemetryAge = now - latest.timestamp;

      online =
        telemetryAge >= 0 &&
        telemetryAge <= CONFIG.OFFLINE_TIMEOUT_MS;
    }

    // Charts: oldest to newest
    const chartHistory = validRecords.slice().reverse();

    // Logs: newest to oldest
    const recentLog = validRecords.slice(
      0,
      CONFIG.MAX_LOG_RECORDS
    );

    return Object.assign(base, {
      online: online,
      serverTime: now,
      telemetryAge: telemetryAge,
      latest: latest,
      chartHistory: chartHistory,
      recentLog: recentLog,
      totalRecords: lastRow - 1,
      chartCount: chartHistory.length,
      logCount: recentLog.length
    });

  } catch (error) {
    return {
      success: false,
      project: "HUMIDIFIER",
      message: String(error.message || error),
      chartHistory: [],
      recentLog: []
    };
  }
}

// ============================================================
// GET API
// ============================================================

function doGet(e) {
  const action = e && e.parameter && e.parameter.action
    ? String(e.parameter.action).toLowerCase()
    : "health";

  if (action === "dashboard") {
    return jsonResponse(getDashboardData());
  }

  if (action === "ping" || action === "health") {
    return jsonResponse({
      success: true,
      project: "HUMIDIFIER",
      device: CONFIG.DEVICE_ID,
      service: "HUMIDIFIER Google Apps Script API",
      status: "READY",
      message: "API is working.",
      expectedFields: [
        "token",
        "device_id",
        "temperature",
        "humidity",
        "relay",
        "buzzer",
        "sample_count"
      ],
      averaging: "ESP32 averages 2 to 6 samples.",
      serverTime: Date.now()
    });
  }

  return fail("Invalid action. Use health, ping or dashboard.");
}

// ============================================================
// TEST FUNCTIONS
// ============================================================

function testSpreadsheetConnection() {
  const sheet = getDataSheet();

  Logger.log("SPREADSHEET: " + getSpreadsheet().getName());
  Logger.log("SHEET: " + sheet.getName());
  Logger.log("ROWS: " + sheet.getLastRow());
  Logger.log("CONNECTION: SUCCESS");
}

function testDashboardAPI() {
  Logger.log(
    JSON.stringify(getDashboardData(), null, 2)
  );
}

function testHumidifierThresholds() {
  const examples = [
    { temperature: 25, humidity: 80 },
    { temperature: 25, humidity: 70 },
    { temperature: 25, humidity: 60 },
    { temperature: 30, humidity: 80 },
    { temperature: 33, humidity: 80 }
  ];

  examples.forEach(function(x) {
    Logger.log(JSON.stringify({
      temperature: x.temperature,
      humidity: x.humidity,

      expectedRelay:
        (x.humidity < 75 || x.temperature > 28)
          ? "ON" : "OFF",

      expectedBuzzer:
        (x.humidity < 65 || x.temperature > 32)
          ? "ON" : "OFF"
    }));
  });
}
