#include <WiFi.h>         // Lets the ESP32 connect to Wi-Fi networks
#include <WebServer.h>    // Runs a small web server for control via browser
#include "time.h"         // Built-in time library for NTP (network time) and local time
#include "esp_sleep.h"    // For deep sleep functions (low power mode)

// STA MODE - For ESP32 to get internet and time
const char* STA_SSID = "SF12"; // WiFi router SSID
const char* STA_PASS = "raaoh123"; // WiFi router password
// AP MODE 
const char* AP_SSID  = "ESP32_AP_Control";
const char* AP_PASS  = "esp32pass";  // min 8 chars

const int PIN_LED2  = 2; //LED PIN of ESP32
const int PIN_RELAY = 4; //GPIO Pin connected to 4 of ESP32
const bool RELAY_ACTIVE_LOW = true; //LOW state turns on

// Time interval
const int SCHED_ON_H  = 11;
const int SCHED_ON_M  =55;
const int SCHED_OFF_H = 11;
const int SCHED_OFF_M = 57;

// Sleep mode time interval
const int SLEEP_START_H = 10;    // Sleep start hour
const int SLEEP_START_M = 30;   
const int SLEEP_END_H    =11;    // Wakeup hour
const int SLEEP_END_M    =50;   

// NTP Config
const char* NTP_SERVER = "pool.ntp.org";
const long GMT_OFFSET_SEC = 19800; // IST +5:30
const int DAYLIGHT_OFFSET_SEC = 0;

// HTTP server
WebServer server(80);
// By default set to false
bool devStateLed2 = false;
bool devStateRelay = false;
bool manualOverrideLed2 = false;
bool manualOverrideRelay = false;
bool timerActiveLed2 = false;
bool timerActiveRelay = false;

unsigned long timerEndLedMillis = 0;
unsigned long timerEndRelayMillis = 0;

bool ntpSynced = false; // Track NTP sync status
bool deepSleepPermitted = true; // Flag to control deep sleep entry

//Prevents printing debug messages
static unsigned long lastPrint = 0;

//Setting LED pin High or Low
void applyHardwareLed2() {
  digitalWrite(PIN_LED2, devStateLed2 ? HIGH : LOW);
}
//Setting RELAYPIN
void applyHardwareRelay() {
  if (RELAY_ACTIVE_LOW) digitalWrite(PIN_RELAY, devStateRelay ? LOW : HIGH);
  else digitalWrite(PIN_RELAY, devStateRelay ? HIGH : LOW);
}
//Updating both LEDpin and RELAYpin simultaneously
void applyAllHardware() {  
  applyHardwareLed2();  
  applyHardwareRelay();  
}
//How many seconds remaining - when Timer set - AP mode
long secondsLeft(unsigned long endMillis) {
  if (endMillis == 0) return 0;
  long msLeft = (long)(endMillis - millis());
  if (msLeft <= 0) return 0;
  return (msLeft + 999) / 1000;
}
//To check if current time lies in Time interval
bool inScheduleWindow() {
  struct tm ti;
  if (!getLocalTime(&ti)) return false;
  int nowMin = ti.tm_hour * 60 + ti.tm_min;
  int startMin = SCHED_ON_H * 60 + SCHED_ON_M;
  int endMin    = SCHED_OFF_H * 60 + SCHED_OFF_M;
  return (nowMin >= startMin && nowMin <= endMin);
}
//Syncing NTP
void ensureTimeSynced() {
  if (!ntpSynced) {
    struct tm ti;
    if (getLocalTime(&ti)) {
      Serial.printf("NTP time synced: %02d:%02d:%02d\n", ti.tm_hour, ti.tm_min, ti.tm_sec);
      ntpSynced = true;
    } else {
      Serial.println("Waiting for NTP sync...");
    }
  }
}

// --- Sleep window check ---
bool inSleepWindow() {
  struct tm ti;
  if (!getLocalTime(&ti)) return false;

  int nowMinutes = ti.tm_hour * 60 + ti.tm_min;
  int sleepStartMinutes = SLEEP_START_H * 60 + SLEEP_START_M;
  int sleepEndMinutes = SLEEP_END_H * 60 + SLEEP_END_M;

  if (sleepStartMinutes < sleepEndMinutes) {
    return (nowMinutes >= sleepStartMinutes && nowMinutes < sleepEndMinutes);
  } else {
    // Sleep window spans midnight
    return (nowMinutes >= sleepStartMinutes || nowMinutes < sleepEndMinutes);
  }
}

// --- Calculate deep sleep duration in microseconds ---
uint64_t getSleepDurationUntilWakeUs() {
  struct tm ti;
  if (!getLocalTime(&ti)) return 0;

  int nowSeconds = ti.tm_hour * 3600 + ti.tm_min * 60 + ti.tm_sec;
  int wakeSeconds = SLEEP_END_H * 3600 + SLEEP_END_M * 60;

  int secondsToSleep;
  if (wakeSeconds > nowSeconds) {
    secondsToSleep = wakeSeconds - nowSeconds;
  } else {
    secondsToSleep = (24 * 3600) - nowSeconds + wakeSeconds; // over midnight
  }
  return (uint64_t)secondsToSleep * 1000000ULL;
}

// ===== WEB UI =====
const char webPage[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 Manual Control</title>
<style>body{font-family:Arial;text-align:center;padding:12px}button{padding:8px 14px;margin:6px}</style>
<script>
async function api(path){ await fetch(path); }
async function refresh(){
  try {
    const r = await fetch('/status'); const j = await r.json();
    document.getElementById('led2_state').innerText = j.led2 ? 'ON' : 'OFF';
    document.getElementById('led2_mode').innerText = j.led2_mode;
    document.getElementById('led2_timer').innerText = j.led2_seconds>0 ? j.led2_seconds+' sec left' : '-';
    document.getElementById('relay_state').innerText = j.relay ? 'ON' : 'OFF';
    document.getElementById('relay_mode').innerText = j.relay_mode;
    document.getElementById('relay_timer').innerText = j.relay_seconds>0 ? j.relay_seconds+' sec left' : '-';
    document.getElementById('sched').innerText = j.schedule ? 'IN SCHEDULE' : 'OUTSIDE SCHEDULE';
    document.getElementById('sleep_state').innerText = j.sleep_active ? 'SLEEP ACTIVE' : 'NO SLEEP'; // New for sleep state
  } catch(e) {}
}
setInterval(refresh,3000); window.onload=refresh;
</script></head><body>
<h2>ESP32 Manual Control</h2>

<div style="border:1px solid #ddd;padding:10px;display:inline-block;margin:6px;text-align:left;">
<h3>GPIO2 — LED</h3>
<p>Status: <b id="led2_state">...</b> &nbsp; Mode: <b id="led2_mode">...</b> &nbsp; Timer: <b id="led2_timer">...</b></p>
<p><button onclick="api('/dev/led2/on')">ON</button><button onclick="api('/dev/led2/off')">OFF</button></p>
<p>Timers: <button onclick="api('/dev/led2/timer?m=1')">1m</button><button onclick="api('/dev/led2/timer?m=2')">2m</button><button onclick="api('/dev/led2/timer?m=3')">3m</button><button onclick="api('/dev/led2/timer?m=4')">4m</button></p>
</div>

<div style="border:1px solid #ddd;padding:10px;display:inline-block;margin:6px;text-align:left;">
<h3>GPIO4 — Relay</h3>
<p>Status: <b id="relay_state">...</b> &nbsp; Mode: <b id="relay_mode">...</b> &nbsp; Timer: <b id="relay_timer">...</b></p>
<p><button onclick="api('/dev/relay/on')">ON</button><button onclick="api('/dev/relay/off')">OFF</button></p>
<p>Timers: <button onclick="api('/dev/relay/timer?m=1')">1m</button><button onclick="api('/dev/relay/timer?m=2')">2m</button><button onclick="api('/dev/relay/timer?m=3')">3m</button><button onclick="api('/dev/relay/timer?m=4')">4m</button></p>
</div>

<p>Schedule: ON at SCHED_PLACEHOLDER</p>
<p>Schedule state: <b id="sched">...</b></p>
<p>Sleep Window: <b id="sleep_state">...</b></p> // New display for sleep state

</body></html>
)rawliteral";

String pageWithSchedule() {
  String s = webPage;
  String start = String(SCHED_ON_H) + ":" + (SCHED_ON_M < 10 ? "0"+String(SCHED_ON_M) : String(SCHED_ON_M));
  String end    = String(SCHED_OFF_H) + ":" + (SCHED_OFF_M < 10 ? "0"+String(SCHED_OFF_M) : String(SCHED_OFF_M));
  s.replace("SCHED_PLACEHOLDER", start + " — " + end);
  return s;
}

// ===== WEB ROUTES =====
void handleRoot() { server.send(200, "text/html", pageWithSchedule()); }
void handleStatus() {
  String j = "{";
  j += "\"led2\":" + String(devStateLed2 ? "true":"false") + ",";
  j += "\"led2_mode\":\"" + String(timerActiveLed2 ? "TIMER" : (manualOverrideLed2 ? "MANUAL":"AUTO")) + "\",";
  j += "\"led2_seconds\":" + String(secondsLeft(timerEndLedMillis)) + ",";
  j += "\"relay\":" + String(devStateRelay ? "true":"false") + ",";
  j += "\"relay_mode\":\"" + String(timerActiveRelay ? "TIMER" : (manualOverrideRelay ? "MANUAL":"AUTO")) + "\",";
  j += "\"relay_seconds\":" + String(secondsLeft(timerEndRelayMillis)) + ",";
  j += "\"schedule\":" + String(inScheduleWindow() ? "true":"false") + ",";
  j += "\"sleep_active\":" + String(inSleepWindow() && ntpSynced && deepSleepPermitted ? "true":"false"); // Add deep sleep status
  j += "}";
  server.send(200, "application/json", j);
}

void handleLed2On()    { devStateLed2 = true; manualOverrideLed2 = true; timerActiveLed2 = false; deepSleepPermitted = false; applyHardwareLed2(); server.send(200, "text/plain", "LED2 ON"); }
void handleLed2Off()  { devStateLed2 = false; manualOverrideLed2 = true; timerActiveLed2 = false; deepSleepPermitted = false; applyHardwareLed2(); server.send(200, "text/plain", "LED2 OFF"); }
void handleLed2Timer() {
  if (server.hasArg("m")) {
    int m = server.arg("m").toInt();
    timerEndLedMillis = millis() + (m * 60000);
    timerActiveLed2 = true;
    manualOverrideLed2 = false; // Timer takes precedence over manual override
    deepSleepPermitted = false; // Prevent deep sleep during a timer
    devStateLed2 = true;
    applyHardwareLed2();
    server.send(200, "text/plain", "LED2 Timer set");
  } else {
    server.send(400, "text/plain", "Missing parameter m");
  }
}
void handleRelayOn()    { devStateRelay = true; manualOverrideRelay = true; timerActiveRelay = false; deepSleepPermitted = false; applyHardwareRelay(); server.send(200, "text/plain", "Relay ON"); }
void handleRelayOff()  { devStateRelay = false; manualOverrideRelay = true; timerActiveRelay = false; deepSleepPermitted = false; applyHardwareRelay(); server.send(200, "text/plain", "Relay OFF"); }
void handleRelayTimer() {
  if (server.hasArg("m")) {
    int m = server.arg("m").toInt();
    timerEndRelayMillis = millis() + (m * 60000);
    timerActiveRelay = true;
    manualOverrideRelay = false; // Timer takes precedence over manual override
    deepSleepPermitted = false; // Prevent deep sleep during a timer
    devStateRelay = true;
    applyHardwareRelay();
    server.send(200, "text/plain", "Relay Timer set");
  } else {
    server.send(400, "text/plain", "Missing parameter m");
  }
}

// ===== SETUP & LOOP =====
void setup() {
  Serial.begin(115200);

  // Print wakeup reason on startup
  esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
  Serial.printf("Wakeup reason: %d\n", wakeup_reason);

  pinMode(PIN_LED2, OUTPUT);
  pinMode(PIN_RELAY, OUTPUT);

  // Set default OFF states
  digitalWrite(PIN_LED2, LOW);
  if (RELAY_ACTIVE_LOW) digitalWrite(PIN_RELAY, HIGH);
  else digitalWrite(PIN_RELAY, LOW);

  // WiFi mode: AP + STA
  WiFi.mode(WIFI_AP_STA);

  // Start AP (always on)
  WiFi.softAP(AP_SSID, AP_PASS);
  delay(100);
  Serial.println("AP started, IP: " + WiFi.softAPIP().toString());

  // Connect to router STA mode
  WiFi.begin(STA_SSID, STA_PASS);
  Serial.print("Connecting to STA WiFi");
  unsigned long st = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - st < 10000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("STA connected, IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("STA not connected");
  }

  // NTP sync setup
  configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);

  // Wait up to 10 sec for NTP sync
  unsigned long startWait = millis();
  while(!ntpSynced && millis() - startWait < 10000) {
    struct tm ti;
    if (getLocalTime(&ti)) {
      ntpSynced = true;
      Serial.printf("NTP synced at %02d:%02d:%02d\n", ti.tm_hour, ti.tm_min, ti.tm_sec);
    }
    delay(500);
  }

  // --- CHANGE START ---
  // Added more debug prints here to verify initial state
  struct tm test_ti;
  if (getLocalTime(&test_ti)) {
    Serial.printf("DEBUG (Setup): Current Time: %02d:%02d:%02d\n", test_ti.tm_hour, test_ti.tm_min, test_ti.tm_sec);
    Serial.printf("DEBUG (Setup): Schedule: %02d:%02d - %02d:%02d | inScheduleWindow(): %s\n",
                  SCHED_ON_H, SCHED_ON_M, SCHED_OFF_H, SCHED_OFF_M,
                  inScheduleWindow() ? "TRUE" : "FALSE");
    Serial.printf("DEBUG (Setup): Sleep Window: %02d:%02d - %02d:%02d | inSleepWindow(): %s\n",
                  SLEEP_START_H, SLEEP_START_M, SLEEP_END_H, SLEEP_END_M,
                  inSleepWindow() ? "TRUE" : "FALSE");
    Serial.printf("DEBUG (Setup): manualOverrideLed2: %s, timerActiveLed2: %s, deepSleepPermitted: %s\n",
                  manualOverrideLed2 ? "TRUE" : "FALSE", timerActiveLed2 ? "TRUE" : "FALSE",
                  deepSleepPermitted ? "TRUE" : "FALSE");
  } else {
    Serial.println("DEBUG (Setup): Time not synced for initial schedule/sleep check.");
  }
  // --- CHANGE END ---

  // Initial check for deep sleep on startup if NTP is synced and in sleep window
  // This will catch cases where the device restarts within the sleep window.
  if (ntpSynced && inSleepWindow()) {
    uint64_t sleepTime = getSleepDurationUntilWakeUs();
    if (sleepTime > 0) {
        Serial.printf("Initial entry to deep sleep for %llu seconds\n", sleepTime / 1000000ULL);

        // Turn OFF all hardware BEFORE sleep:
        devStateLed2 = false;
        devStateRelay = false;
        applyAllHardware();

        // Disconnect WiFi explicitly (to save power)
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);

        // Explicitly set pins LOW and configure as OUTPUT to minimize power
        pinMode(PIN_LED2, OUTPUT);
        digitalWrite(PIN_LED2, LOW);

        pinMode(PIN_RELAY, OUTPUT);
        digitalWrite(PIN_RELAY, RELAY_ACTIVE_LOW ? HIGH : LOW); // OFF state

        // Enable wakeup timer
        esp_sleep_enable_timer_wakeup(sleepTime);
      WiFi.mode(WIFI_OFF);
        // Enter deep sleep
        esp_deep_sleep_start();
        // The code stops here until wakeup
    }
  }

  // Setup webserver routes
  server.on("/", handleRoot);
  server.on("/status", handleStatus);

  server.on("/dev/led2/on", HTTP_GET, handleLed2On);
  server.on("/dev/led2/off", HTTP_GET, handleLed2Off);
  server.on("/dev/led2/timer", HTTP_GET, handleLed2Timer);

  server.on("/dev/relay/on", HTTP_GET, handleRelayOn);
  server.on("/dev/relay/off", HTTP_GET, handleRelayOff);
  server.on("/dev/relay/timer", HTTP_GET, handleRelayTimer);

  server.begin();

  applyAllHardware();
}

// -----------------------------------------------------------------------------
// The main change for deep sleep is here in loop()
// -----------------------------------------------------------------------------
void loop() {
  server.handleClient();

  // Retry NTP sync until success
  ensureTimeSynced();

  // Reset deepSleepPermitted if no manual overrides or timers are active
  // This should be evaluated constantly to enable sleep when conditions allow.
  if (!manualOverrideLed2 && !manualOverrideRelay && !timerActiveLed2 && !timerActiveRelay) {
    deepSleepPermitted = true;
  }

  // Check if current time is in sleep window, NTP is synced, and deep sleep is permitted
  if (ntpSynced && inSleepWindow() && deepSleepPermitted) {
    uint64_t sleepTime = getSleepDurationUntilWakeUs();
    if (sleepTime > 0) {
      Serial.printf("Entering deep sleep for %llu seconds\n", sleepTime / 1000000ULL);

      // Turn OFF all hardware BEFORE sleep:
      devStateLed2 = false;
      devStateRelay = false;
      applyAllHardware();

      // Disconnect WiFi explicitly (to save power)
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);

      // Explicitly set pins LOW and configure as OUTPUT to minimize power
      pinMode(PIN_LED2, OUTPUT);
      digitalWrite(PIN_LED2, LOW);

      pinMode(PIN_RELAY, OUTPUT);
      digitalWrite(PIN_RELAY, RELAY_ACTIVE_LOW ? HIGH : LOW); // OFF state

      // Enable wakeup timer
      esp_sleep_enable_timer_wakeup(sleepTime);

      // Enter deep sleep
      esp_deep_sleep_start();
      // The code stops here until wakeup
    } else 
    {
        Serial.println("Calculated sleep duration is 0, not entering deep sleep.");
    }
  }

  // Check timers expiry for LED2
  if (timerActiveLed2 && (long)(timerEndLedMillis - millis()) <= 0) {
    timerActiveLed2 = false;
    timerEndLedMillis = 0;
    devStateLed2 = false;
    // --- CHANGE START ---
    // CRITICAL FIX: Reset manual override flag here so schedule can take over
    manualOverrideLed2 = false; 
    deepSleepPermitted = true;
    // --- CHANGE END ---
    applyHardwareLed2();
    Serial.println("LED2 timer expired. Control returned to schedule.");
  }

  // Check timers expiry for Relay
  if (timerActiveRelay && (long)(timerEndRelayMillis - millis()) <= 0) {
    timerActiveRelay = false;
    timerEndRelayMillis = 0;
    devStateRelay = false;
    // --- CHANGE START ---
    // CRITICAL FIX: Reset manual override flag here so schedule can take over
    manualOverrideRelay = false;
    // --- CHANGE END ---
    deepSleepPermitted = true;
    applyHardwareRelay();
    Serial.println("Relay timer expired. Control returned to schedule.");
  }

  // Ensure devices ON if timer active
  // This block ensures the device is ON while the timer is active.
  // It's a good failsafe, but timer handlers already set devState to true.
  if (timerActiveLed2 && !devStateLed2) {
    devStateLed2 = true;
    applyHardwareLed2();
  }
  if (timerActiveRelay && !devStateRelay) {
    devStateRelay = true;
    applyHardwareRelay();
  }

  // Apply schedule only if no manual override or timer active
  if (!manualOverrideLed2 && !timerActiveLed2) {
    if (inScheduleWindow()) {
      if (!devStateLed2) {
        devStateLed2 = true;
        applyHardwareLed2();
        Serial.println("Schedule ON - LED2");
      }
    } else {
      if (devStateLed2) {
        devStateLed2 = false;
        applyHardwareLed2();
        Serial.println("Schedule OFF - LED2");
      }
    }
  }

  if (!manualOverrideRelay && !timerActiveRelay) {
    if (inScheduleWindow()) {
      if (!devStateRelay) {
        devStateRelay = true;
        applyHardwareRelay();
        Serial.println("Schedule ON - Relay");
      }
    } else {
      if (devStateRelay) {
        devStateRelay = false;
        applyHardwareRelay();
        Serial.println("Schedule OFF - Relay");
      }
    }
  }

  // Debug print every 10 seconds
  if (millis() - lastPrint > 10000) {
    struct tm ti;
    if (getLocalTime(&ti)) {
      Serial.printf("Time: %02d:%02d:%02d | Manual LED2: %s | Timer LED2: %s | In schedule: %s | In Sleep Window: %s\n",
                     ti.tm_hour, ti.tm_min, ti.tm_sec,
                     manualOverrideLed2 ? "YES" : "NO",
                     timerActiveLed2 ? "YES" : "NO",
                     inScheduleWindow() ? "YES" : "NO",
                     inSleepWindow() ? "YES" : "NO");
      Serial.printf("Manual Relay: %s | Timer Relay: %s | deepSleepPermitted: %s | Current LED2 State: %s | Current Relay State: %s\n", // Added current device states
                     manualOverrideRelay ? "YES" : "NO",
                     timerActiveRelay ? "YES" : "NO",
                     deepSleepPermitted ? "YES" : "NO",
                     devStateLed2 ? "ON" : "OFF", // Debug devStateLed2
                     devStateRelay ? "ON" : "OFF"); // Debug devStateRelay
    } else {
      Serial.println("Time not synced yet for debug print.");
    }
    lastPrint = millis();
  }

  delay(30);
}