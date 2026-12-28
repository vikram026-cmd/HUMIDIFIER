# HUMIDIFIER-FOR-MUSHROOM-FARM 

### Smart Temperature \& Humidity Monitoring System

An IoT-based environmental monitoring and automatic control project that tracks **temperature**, **relative humidity**, **relay operation**, and **buzzer alerts**. Telemetry is logged to **Google Sheets** and visualized through a responsive monitoring dashboard.

> \*\*Device ID:\*\* `HUMIDIFIER-01`  
> \*\*Data sheet:\*\* `HUMIDIFIER\_DATA`  
> \*\*System:\*\* IoT temperature and humidity monitoring with automatic control

## Overview

HUMIDIFIER monitors environmental conditions and uses predefined thresholds to determine when a relay or warning buzzer should activate. The dashboard presents recorded device states alongside temperature and humidity trends, helping users identify normal, warning, and critical conditions.

## Key Features

* Temperature monitoring in °C and relative humidity monitoring in %.
* Recorded relay and buzzer ON/OFF status.
* Automatic relay and buzzer threshold logic.
* Google Sheets-based telemetry storage.
* Live dashboard with four KPI cards and four interactive charts.
* Recent telemetry log with search and filters.
* Automatic refresh every **5 seconds**.
* Device offline detection after **15 seconds** without new telemetry.
* Responsive, dark-themed industrial monitoring interface.

## Control Logic

|Condition|Threshold|Expected action|
|-|-|-|
|Low humidity|Humidity < 75%|Relay ON|
|High temperature|Temperature > 28°C|Relay ON|
|Critical humidity|Humidity < 65%|Buzzer ON|
|Critical temperature|Temperature > 32°C|Buzzer ON|

**Relay:** `ON` when `(Humidity < 75) OR (Temperature > 28)`; otherwise `OFF`.

**Buzzer:** `ON` when `(Humidity < 65) OR (Temperature > 32)`; otherwise `OFF`.

The dashboard **shows actual relay and buzzer values from telemetry**, not calculated replacements. Expected states can be compared against recorded states for diagnostic purposes.

## Operating Conditions

|Indicator|Rule|
|-|-|
|NORMAL|Humidity ≥ 75% and temperature ≤ 28°C|
|HUMIDITY LOW|Humidity < 75%|
|TEMPERATURE HIGH|Temperature > 28°C|
|CRITICAL|Humidity < 65% or temperature > 32°C|

Multiple applicable warnings can be displayed together. Missing or invalid sensor values are displayed as `N/A` rather than invented.

## Dashboard

### Live Monitoring

Four status cards display:

1. **Temperature:** Current value, gauge, and normal/high/critical status.
2. **Humidity:** Current value, gauge, and normal/low/critical status.
3. **Relay:** Actual ON/OFF reading and condition warning.
4. **Buzzer:** Actual ON/OFF reading and critical alert indicator.

The header shows the device ID, latest telemetry timestamp, last successful refresh, and online/offline status.


### LIVE LINK:
        [ LINK HEAR](https://docs.google.com/spreadsheets/d/e/2PACX-1vQqtkZT-cn99j7b1to9DhUbOzIwY0zeabuJCO1Oaco5Jgng1h4SbrMIBZFJd3qCycKKdjUfFw5TWniP/pubhtml?gid=1996662719&single=true) 
### Interactive Charts

|Chart|Visualization|
|-|-|
|Temperature History|Time-series line with 28°C and 32°C reference thresholds|
|Humidity History|Time-series line with 75% and 65% reference thresholds|
|Relay Activity|Step-line chart of recorded ON/OFF switching|
|Combined Environmental Monitoring|Temperature, humidity, relay, and buzzer series with independently readable scales|

Charts display readings chronologically and support interactive tooltips. The combined chart supports toggling individual series.

### Recent Telemetry Log

The collapsible log displays up to **100 latest valid records**, newest first, with:

* Timestamp and device ID
* Temperature and humidity
* Relay and buzzer status
* Search, device/status filters, and date/time filtering where supported
* Manual refresh and mobile horizontal scrolling

## Google Sheets Integration

**Spreadsheet tab:** `HUMIDIFIER\_DATA`

Expected telemetry fields:

|Column|Description|
|-|-|
|Timestamp|Time of measurement|
|Device ID|Source device identifier|
|Temperature|Temperature in °C|
|Humidity|Relative humidity in %|
|Relay|Recorded relay ON/OFF state|
|Buzzer|Recorded buzzer ON/OFF state|

The integration should match actual column headers (including minor naming variations), identify the correct worksheet, and retrieve the latest 100 valid records. A newest-first sheet may place the latest reading in row 2, but the dashboard should determine recency from timestamps. Historical telemetry is **read-only** from the dashboard's perspective.

### Connectivity Rules

* **ONLINE:** Latest device telemetry timestamp is no more than 15 seconds old.
* **OFFLINE:** Latest device telemetry timestamp is older than 15 seconds.
* Refresh spreadsheet data every 5 seconds.
* Keep the last successfully retrieved values visible if a refresh fails.
* Report fetch errors without falsely marking the device online.

> A successful API response does \*\*not\*\* mean the device is online. Connectivity is based on the device's latest recorded telemetry timestamp.

## Device Configuration

|Setting|Value|
|-|-|
|Project|HUMIDIFIER|
|Device ID|`HUMIDIFIER-01`|
|Minimum averaging samples|2|
|Maximum averaging samples|6|
|Offline timeout|15,000 ms|
|Dashboard refresh interval|5,000 ms|

## Data Flow

`Sensors → IoT Controller → Relay/Buzzer Logic → Google Apps Script → Google Sheets → Monitoring Dashboard`

The dashboard reads stored telemetry and visualizes the recorded sensor and actuator states.

## Configuration \& Security

Keep deployment-specific values in private configuration or environment variables, not in the repository README:

```env
GOOGLE\_APPS\_SCRIPT\_URL=your\_deployed\_web\_app\_url
GOOGLE\_SPREADSHEET\_ID=your\_spreadsheet\_id
GOOGLE\_SHEET\_NAME=HUMIDIFIER\_DATA
DEVICE\_ID=HUMIDIFIER-01
API\_TOKEN=your\_private\_api\_token
BLYNK\_AUTH\_TOKEN=your\_private\_blynk\_token
BLYNK\_TEMPLATE\_ID=your\_template\_id
```

Project Scope

This project is focused on **temperature and humidity monitoring and automatic environmental control**. It does not include irrigation, soil moisture sensing, water-tank monitoring, or pump control.

## Status

The project is completed and test verify the functionality and core objective of the project.

\---

**HUMIDIFIER** | Smart Temperature \& Humidity Monitoring System

