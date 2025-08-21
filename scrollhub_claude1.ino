//Enhanced ESP8266 Clock and Message Scroller Hub
//Features: Multi-panel support, NTP/RTC clock, message queue, alarms, timers, REST API
//Original LTI tracking functionality preserved and enhanced

//ESPAsyncHTTPUpdateServer compile error: size_t fsSize = ((size_t)FS_end - (size_t)FS_start);
//Fix- Install version2 library, in cpp file replace above line with size_t fsSize = (ESP.getFlashChipSize() - ESP.getSketchSize());


// Configuration defines should go before library include
#define PxMATRIX_OE_INVERT     1
#define PxMATRIX_DATA_INVERT   1
#define PxMATRIX_GAMMA_PRESET  3
#define PxMATRIX_DOUBLE_BUFFER 1
#define PxMATRIX_SPI_FREQUENCY 16000000L

#include <PxMatrix.h>
#include <Fonts/FreeSans9pt7b.h>
#include "muHeavy8ptBold.h"
#include "muMatrix8ptRegular.h"

#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <ESPAsyncHTTPUpdateServer.h>
#include <WiFiUdp.h>
#include <NTPClient.h>
#include <TimeLib.h>
#include <Wire.h>
#include <RTClib.h>
#include <FS.h>
#include <LittleFS.h>
#include <Ticker.h>
#include <ArduinoJson.h>
#include <vector>
#include <algorithm>

// Pin definitions
#define P_A   D0
#define P_B   D3
#define P_OE  D8
#define P_LAT D4
#define IR_RECEIVE_PIN D6
#define BUZZER_PIN D1  // For alarms
#define SPI_MOSI D7
#define SPI_SCK  D5

// IR Library
#include "TinyIRReceiver.hpp"
#define NO_LED_FEEDBACK_CODE
#define ENABLE_NEC2_REPEATS
volatile struct TinyIRReceiverCallbackDataStruct sCallbackData;

// System Configuration
struct Config {
  // Panel settings
  uint8_t numPanels = 1;          // 1-4 panels
  uint8_t brightness = 255;       // 0-255
  uint8_t nightBrightness = 50;   // Night mode brightness
  
  // Clock settings
  bool use24Hour = true;
  int8_t timezoneOffset = 0;      // Hours offset from UTC
  bool dstEnabled = false;
  bool autoTimeSync = true;
  int16_t manualTimeOffset = 0;   // Manual offset in minutes
  
  // Display settings
  uint8_t scrollSpeed = 3;        // 1-10 scale
  bool showSeconds = true;
  bool showDate = true;
  bool showDayOfWeek = true;
  uint8_t dateFormat = 0;         // 0: DD/MM, 1: DD-MMM, 2: MMM DD
  
  // Power saving
  bool nightMode = false;
  uint8_t nightStartHour = 23;
  uint8_t nightEndHour = 6;
  bool autoOff = false;
  
  // Message settings
  uint8_t maxQueueSize = 50;
  bool enableRSSFeeds = true;
  String separator = " • ";
  
  // IR settings
  bool debugIR = false;
  uint32_t irCodes[16];           // Mappable IR codes
  
  // Legacy LTI settings
  int previousRecord = 0;
  int daysWithoutLTI = 0;
  bool noLTIsinceInception = false;
  DateTime lastIncrementTime;
};

// Message structure for queue
struct Message {
  String text;
  uint8_t priority;               // 0: System, 1: User, 2: External, 3: Info
  DateTime fromTime;
  DateTime toTime;
  uint16_t iterations;
  uint16_t scrolledCount;
  bool hasTimeConstraints;
  String source;
};

// Alarm structure
struct Alarm {
  uint8_t id;
  uint8_t hour;
  uint8_t minute;
  bool enabled;
  uint8_t repeatDays;             // Bit field: Sun=1, Mon=2, Tue=4, etc.
  String label;
  bool snoozed;
  DateTime snoozeUntil;
  uint8_t soundPattern;           // Different buzzer patterns
};

// Timer structure
struct Timer {
  bool active;
  uint32_t duration;              // In seconds
  uint32_t startTime;
  String label;
};

// Stopwatch structure
struct Stopwatch {
  bool running;
  uint32_t startTime;
  uint32_t elapsedTime;
};

// Global objects
Config config;
PxMATRIX display(64, 16, P_LAT, P_OE, P_A, P_B);  // Will be reconfigured based on panel count
RTC_DS3231 rtc;

ESPAsyncHTTPUpdateServer updateServer;
AsyncWebServer server(80);

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 0, 60000);  // Update every minute
Ticker displayTicker;
Ticker systemTicker;

// Global variables
bool rtcAvailable = false;
bool ntpAvailable = false;
String ssid;
const char* password = "password123";
uint32_t lastNTPSync = 0;
bool displayEnabled = true;
uint8_t currentBrightness = 255;

// Message queue and display management
std::vector<Message> messageQueue;
std::vector<Alarm> alarms;
Timer currentTimer;
Stopwatch currentStopwatch;
uint8_t currentDisplayMode = 0;  // 0: Clock, 1: Messages, 2: Timer, 3: Stopwatch
int16_t scrollPosition = 0;
String currentScrollText = "";
uint32_t lastScrollUpdate = 0;
uint32_t scrollDelay = 100;      // ms between scroll updates

// Display update interrupt
const uint8_t frame_scan_counts = (1 << PxMATRIX_COLOR_DEPTH);
uint8_t scan_counts = 0;

void IRAM_ATTR display_updater() {
  display.display(50);
  if (++scan_counts == frame_scan_counts) {
    scan_counts = 0;
  }
}

// IR interrupt handler
void IRAM_ATTR handleReceivedTinyIRData(uint8_t aAddress, uint8_t aCommand, uint8_t aFlags) {
  sCallbackData.Address = aAddress;
  sCallbackData.Command = aCommand;
  sCallbackData.Flags = aFlags;
  sCallbackData.justWritten = true;
}

// Initialize display based on panel count
void initializeDisplay() {
  // Reconfigure display based on panel count
  uint16_t totalWidth = config.numPanels * 32;
  uint16_t totalHeight = 16;
  
  // Note: PxMatrix library may need modification for dynamic sizing
  // For now, we'll work with maximum size and mask unused areas
  display.begin(4);
  display.flushDisplay();
  display.clearDisplay();
  display.setBrightness(config.brightness);
  
  // Calculate scroll delay based on speed setting (1=slow, 10=fast)
  scrollDelay = 200 - (config.scrollSpeed * 20);
}

// Time management functions
DateTime getCurrentTime() {
  if (ntpAvailable && WiFi.status() == WL_CONNECTED) {
    timeClient.update();
    return DateTime(timeClient.getEpochTime() + (config.timezoneOffset * 3600) + (config.manualTimeOffset * 60));
  } else if (rtcAvailable) {
    DateTime rtcTime = rtc.now();
    return DateTime(rtcTime.unixtime() + (config.manualTimeOffset * 60));
  } else {
    // Fallback to ESP8266 internal clock
    return DateTime(now() + (config.timezoneOffset * 3600) + (config.manualTimeOffset * 60));
  }
}

// Message queue management
void addMessage(String text, uint8_t priority = 1, DateTime fromTime = DateTime(), 
               DateTime toTime = DateTime(), uint16_t iterations = 3, String source = "user") {
  if (messageQueue.size() >= config.maxQueueSize) {
    Serial.println("Queue full, message rejected");
    return;
  }
  
  Message msg;
  msg.text = text;
  msg.priority = priority;
  msg.fromTime = fromTime;
  msg.toTime = toTime;
  msg.iterations = iterations;
  msg.scrolledCount = 0;
  msg.hasTimeConstraints = (fromTime.isValid() || toTime.isValid());
  msg.source = source;
  
  // Insert based on priority
  auto insertPos = messageQueue.begin();
  while (insertPos != messageQueue.end() && insertPos->priority <= priority) {
    ++insertPos;
  }
  messageQueue.insert(insertPos, msg);
  
  Serial.println("Message added to queue: " + text);
}

// Clean expired messages from queue
void cleanMessageQueue() {
  DateTime now = getCurrentTime();
  messageQueue.erase(
    std::remove_if(messageQueue.begin(), messageQueue.end(), 
                   [&now](const Message& msg) {
                     // Remove if iterations exceeded
                     if (msg.scrolledCount >= msg.iterations) return true;
                     // Remove if expired
                     if (msg.toTime.isValid() && now > msg.toTime) return true;
                     return false;
                   }), 
    messageQueue.end()
  );
}

// Get next valid message from queue
Message* getNextMessage() {
  cleanMessageQueue();
  DateTime now = getCurrentTime();
  
  for (auto& msg : messageQueue) {
    // Check time constraints
    if (msg.hasTimeConstraints) {
      if (msg.fromTime.isValid() && now < msg.fromTime) continue;
      if (msg.toTime.isValid() && now > msg.toTime) continue;
    }
    return &msg;
  }
  return nullptr;
}

// Alarm management
void checkAlarms() {
  DateTime now = getCurrentTime();
  
  for (auto& alarm : alarms) {
    if (!alarm.enabled) continue;
    if (alarm.snoozed && now < alarm.snoozeUntil) continue;
    
    // Check if alarm should trigger
    if (now.hour() == alarm.hour && now.minute() == alarm.minute && now.second() < 2) {
      // Check repeat days (0 = one-time, 255 = daily)
      if (alarm.repeatDays == 0 || alarm.repeatDays == 255 || 
          (alarm.repeatDays & (1 << now.dayOfTheWeek()))) {
        triggerAlarm(alarm);
      }
    }
  }
}

void triggerAlarm(Alarm& alarm) {
  Serial.println("Alarm triggered: " + alarm.label);
  
  // Add alarm message to high priority queue
  addMessage("⏰ ALARM: " + alarm.label, 0, DateTime(), DateTime(), 5, "alarm");
  
  // Trigger buzzer
  for (int i = 0; i < 5; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(200);
    digitalWrite(BUZZER_PIN, LOW);
    delay(200);
  }
  
  // Disable one-time alarms
  if (alarm.repeatDays == 0) {
    alarm.enabled = false;
  }
}

// Timer functions
void startTimer(uint32_t duration, String label = "") {
  currentTimer.active = true;
  currentTimer.duration = duration;
  currentTimer.startTime = millis();
  currentTimer.label = label.length() > 0 ? label : "Timer";
  Serial.println("Timer started: " + String(duration) + "s");
}

void stopTimer() {
  currentTimer.active = false;
  Serial.println("Timer stopped");
}

void checkTimer() {
  if (!currentTimer.active) return;
  
  uint32_t elapsed = (millis() - currentTimer.startTime) / 1000;
  if (elapsed >= currentTimer.duration) {
    // Timer expired
    addMessage("⏲️ TIMER: " + currentTimer.label + " FINISHED!", 0, DateTime(), DateTime(), 5, "timer");
    
    // Buzzer for timer
    for (int i = 0; i < 3; i++) {
      digitalWrite(BUZZER_PIN, HIGH);
      delay(300);
      digitalWrite(BUZZER_PIN, LOW);
      delay(300);
    }
    
    currentTimer.active = false;
  }
}

// Stopwatch functions
void startStopwatch() {
  if (!currentStopwatch.running) {
    currentStopwatch.startTime = millis();
    currentStopwatch.running = true;
  } else {
    // Resume from pause
    currentStopwatch.startTime = millis() - currentStopwatch.elapsedTime;
  }
}

void stopStopwatch() {
  if (currentStopwatch.running) {
    currentStopwatch.elapsedTime = millis() - currentStopwatch.startTime;
    currentStopwatch.running = false;
  }
}

void resetStopwatch() {
  currentStopwatch.running = false;
  currentStopwatch.elapsedTime = 0;
}

// Display layout functions
void displayClock() {
  DateTime now = getCurrentTime();
  display.setTextColor(0xFFFF);
  
  // Calculate display area based on panel count
  uint16_t displayWidth = config.numPanels * 32;
  
  if (config.numPanels == 1) {
    // Single panel layout
    if (config.use24Hour) {
      display.setFont(&muHeavy8ptBold);
      display.setCursor(2, 11);
      display.printf("%02d:%02d", now.hour(), now.minute());
    } else {
      display.setFont(&muMatrix8ptRegular);
      display.setCursor(1, 8);
      int hour12 = now.hour() % 12;
      if (hour12 == 0) hour12 = 12;
      display.printf("%02d:%02d%s", hour12, now.minute(), now.hour() >= 12 ? "PM" : "AM");
    }
    
    if (config.showSeconds) {
      display.setFont();
      display.setCursor(52, 8);
      display.printf("%02d", now.second());
    }
  } else {
    // Multi-panel layout - larger clock
    display.setFont(&FreeSans9pt7b);
    display.setCursor(5, 13);
    
    if (config.use24Hour) {
      display.printf("%02d:%02d", now.hour(), now.minute());
    } else {
      int hour12 = now.hour() % 12;
      if (hour12 == 0) hour12 = 12;
      display.printf("%02d:%02d%s", hour12, now.minute(), now.hour() >= 12 ? "PM" : "AM");
    }
    
    if (config.showSeconds && displayWidth >= 96) {
      display.setCursor(displayWidth - 20, 13);
      display.printf(":%02d", now.second());
    }
  }
}

void displayDate() {
  if (!config.showDate) return;
  
  DateTime now = getCurrentTime();
  display.setFont();
  display.setTextColor(0xFFFF);
  
  String dateStr = "";
  const char* months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  const char* days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  
  switch (config.dateFormat) {
    case 0: // DD/MM
      dateStr = String(now.day()) + "/" + String(now.month());
      break;
    case 1: // DD-MMM
      dateStr = String(now.day()) + "-" + months[now.month()-1];
      break;
    case 2: // MMM DD
      dateStr = String(months[now.month()-1]) + " " + String(now.day());
      break;
  }
  
  if (config.showDayOfWeek) {
    dateStr = String(days[now.dayOfTheWeek()]) + " " + dateStr;
  }
  
  // Position date based on layout
  if (config.numPanels == 1) {
    display.setCursor(1, 16);
  } else {
    display.setCursor(config.numPanels * 32 - dateStr.length() * 6, 16);
  }
  
  display.print(dateStr);
}

void displayScrollingMessage() {
  Message* msg = getNextMessage();
  if (!msg) {
    // No messages - show date if space available
    if (config.numPanels > 1) {
      displayDate();
    }
    return;
  }
  
  // Setup scrolling area (bottom portion for single panel, right side for multi-panel)
  uint16_t scrollY = (config.numPanels == 1) ? 9 : 16;
  uint16_t scrollWidth = config.numPanels * 32;
  
  if (currentScrollText != msg->text) {
    currentScrollText = msg->text;
    scrollPosition = scrollWidth;  // Start from right edge
  }
  
  // Update scroll position
  if (millis() - lastScrollUpdate > scrollDelay) {
    scrollPosition -= 1;
    lastScrollUpdate = millis();
    
    // Check if message completed one full scroll
    int textWidth = currentScrollText.length() * 6;  // Approximate width
    if (scrollPosition < -textWidth) {
      scrollPosition = scrollWidth;
      msg->scrolledCount++;
      
      // If message is done, remove it
      if (msg->scrolledCount >= msg->iterations) {
        messageQueue.erase(
          std::remove_if(messageQueue.begin(), messageQueue.end(),
                        [msg](const Message& m) { return &m == msg; }),
          messageQueue.end()
        );
      }
    }
  }
  
  // Draw scrolling text
  display.setFont();
  display.setTextColor(0xFFFF);
  display.setCursor(scrollPosition, scrollY);
  display.print(currentScrollText);
  Serial.print("Now Scrolling message:");
  Serial.println(currentScrollText);
  display.showBuffer();
}

void displayTimer() {
  if (!currentTimer.active) return;
  
  uint32_t elapsed = (millis() - currentTimer.startTime) / 1000;
  uint32_t remaining = currentTimer.duration - elapsed;
  
  display.setFont(&muHeavy8ptBold);
  display.setTextColor(0xFFFF);
  display.setCursor(2, 11);
  
  uint16_t minutes = remaining / 60;
  uint16_t seconds = remaining % 60;
  display.printf("T:%02d:%02d", minutes, seconds);
}

void displayStopwatch() {
  if (!currentStopwatch.running && currentStopwatch.elapsedTime == 0) return;
  
  uint32_t totalElapsed = currentStopwatch.elapsedTime;
  if (currentStopwatch.running) {
    totalElapsed += (millis() - currentStopwatch.startTime);
  }
  
  uint32_t seconds = totalElapsed / 1000;
  uint16_t minutes = seconds / 60;
  seconds %= 60;
  
  display.setFont(&muHeavy8ptBold);
  display.setTextColor(0xFFFF);
  display.setCursor(2, 11);
  display.printf("S:%02d:%02d", minutes, seconds);
}

// Main display update function
void updateDisplay() {
  if (!displayEnabled) {
    display.clearDisplay();
    display.showBuffer();
    return;
  }
  
  display.clearDisplay();
  
  // Priority display order: Alarm > Timer > Stopwatch > Messages > Clock
  bool hasUrgentContent = false;
  
  // Check for urgent alarms
  DateTime now = getCurrentTime();
  for (auto& alarm : alarms) {
    if (alarm.enabled && now.hour() == alarm.hour && now.minute() == alarm.minute) {
      display.setFont(&muMatrix8ptRegular);
      display.setTextColor(0xFFFF);
      display.setCursor(1, 8);
      display.print("ALARM: " + alarm.label);
      hasUrgentContent = true;
      break;
    }
  }
  
  if (!hasUrgentContent) {
    if (currentTimer.active && currentDisplayMode == 2) {
      displayTimer();
    } else if ((currentStopwatch.running || currentStopwatch.elapsedTime > 0) && currentDisplayMode == 3) {
      displayStopwatch();
    } else if (currentDisplayMode == 1 || messageQueue.size() > 0) {
      // Show clock + messages
      displayClock();
      displayScrollingMessage();
    } else {
      // Default clock display
      displayClock();
      displayDate();
    }
  }
  
  display.showBuffer();
}

// Configuration management
void saveConfig() {
  File file = LittleFS.open("/config.json", "w");
  if (!file) {
    Serial.println("Failed to open config file for writing");
    return;
  }
  
  DynamicJsonDocument doc(2048);
  
  // Panel settings
  doc["numPanels"] = config.numPanels;
  doc["brightness"] = config.brightness;
  doc["nightBrightness"] = config.nightBrightness;
  
  // Clock settings
  doc["use24Hour"] = config.use24Hour;
  doc["timezoneOffset"] = config.timezoneOffset;
  doc["dstEnabled"] = config.dstEnabled;
  doc["autoTimeSync"] = config.autoTimeSync;
  doc["manualTimeOffset"] = config.manualTimeOffset;
  
  // Display settings
  doc["scrollSpeed"] = config.scrollSpeed;
  doc["showSeconds"] = config.showSeconds;
  doc["showDate"] = config.showDate;
  doc["showDayOfWeek"] = config.showDayOfWeek;
  doc["dateFormat"] = config.dateFormat;
  
  // Legacy LTI settings
  doc["previousRecord"] = config.previousRecord;
  doc["daysWithoutLTI"] = config.daysWithoutLTI;
  doc["noLTIsinceInception"] = config.noLTIsinceInception;
  doc["lastIncrementTime"] = config.lastIncrementTime.unixtime();
  
  serializeJson(doc, file);
  file.close();
  Serial.println("Configuration saved");
}

void loadConfig() {
  File file = LittleFS.open("/config.json", "r");
  if (!file) {
    Serial.println("Config file not found, using defaults");
    return;
  }
  
  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  
  if (error) {
    Serial.println("Failed to parse config file");
    return;
  }
  
  // Load all configuration values
  config.numPanels = doc["numPanels"] | 1;
  config.brightness = doc["brightness"] | 255;
  config.nightBrightness = doc["nightBrightness"] | 50;
  config.use24Hour = doc["use24Hour"] | true;
  config.timezoneOffset = doc["timezoneOffset"] | 0;
  config.dstEnabled = doc["dstEnabled"] | false;
  config.autoTimeSync = doc["autoTimeSync"] | true;
  config.manualTimeOffset = doc["manualTimeOffset"] | 0;
  config.scrollSpeed = doc["scrollSpeed"] | 3;
  config.showSeconds = doc["showSeconds"] | true;
  config.showDate = doc["showDate"] | true;
  config.showDayOfWeek = doc["showDayOfWeek"] | true;
  config.dateFormat = doc["dateFormat"] | 0;
  
  // Legacy LTI settings
  config.previousRecord = doc["previousRecord"] | 0;
  config.daysWithoutLTI = doc["daysWithoutLTI"] | 0;
  config.noLTIsinceInception = doc["noLTIsinceInception"] | false;
  
  if (doc.containsKey("lastIncrementTime")) {
    config.lastIncrementTime = DateTime(doc["lastIncrementTime"].as<uint32_t>());
  } else {
    config.lastIncrementTime = getCurrentTime();
  }
  
  Serial.println("Configuration loaded");
}

// Legacy LTI increment function (preserved from original)
void handleDailyIncrement() {
  DateTime now = getCurrentTime();
  DateTime currentDate(now.year(), now.month(), now.day());
  DateTime lastDate(config.lastIncrementTime.year(), config.lastIncrementTime.month(), config.lastIncrementTime.day());
  
  int daysPassed = (currentDate - lastDate).days();
  
  if (daysPassed > 0) {
    config.daysWithoutLTI += daysPassed;
    
    if (config.noLTIsinceInception) {
      config.previousRecord = config.daysWithoutLTI;
    }
    
    config.lastIncrementTime = now;
    saveConfig();
    
    Serial.println("LTI days incremented by " + String(daysPassed));
  }
}

// Web server setup
void setupWebServer() {
  // Main settings page
  server.on("/settings", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateMainWebPage();
    request->send(200, "text/html", html);
  });
  
  // Settings update endpoint
  server.on("/set", HTTP_POST, [](AsyncWebServerRequest *request) {
    handleSettingsUpdate(request);
    request->redirect("/");
  });
 
  // REST API endpoints
 //// setupRESTAPI();
  
  // OTA update server
  updateServer.setup(&server);
  
  server.begin();
  updateServer.setup(&server, "admin", "admin");
  Serial.println("Web server started on: " + WiFi.softAPIP().toString());
}


String generateMainWebPage() {
  String html = R"(
<!DOCTYPE html>
<html>
<head>
    <title>ESP8266 Clock Hub</title>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <style>
        body { font-family: Arial, sans-serif; margin: 20px; background: #f0f0f0; }
        .container { max-width: 800px; margin: 0 auto; background: white; padding: 20px; border-radius: 10px; }
        .section { margin: 20px 0; padding: 15px; border: 1px solid #ddd; border-radius: 5px; }
        .btn { background: #007bff; color: white; padding: 10px 15px; border: none; border-radius: 5px; cursor: pointer; margin: 5px; }
        .btn:hover { background: #0056b3; }
        .btn-danger { background: #dc3545; }
        .btn-success { background: #28a745; }
        input, select { padding: 8px; margin: 5px; border: 1px solid #ccc; border-radius: 3px; }
        .status { padding: 10px; margin: 10px 0; border-radius: 5px; }
        .status-ok { background: #d4edda; color: #155724; }
        .status-warn { background: #fff3cd; color: #856404; }
        .status-error { background: #f8d7da; color: #721c24; }
        .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 20px; }
        .full-width { grid-column: 1 / -1; }
        table { width: 100%; border-collapse: collapse; }
        th, td { padding: 8px; text-align: left; border-bottom: 1px solid #ddd; }
        .time-display { font-size: 24px; font-weight: bold; text-align: center; margin: 20px 0; }
    </style>
</head>
<body>
    <div class="container">
        <h1>🕐 ESP8266 Clock & Message Hub</h1>
)";

  // Current time display
  DateTime now = getCurrentTime();
  html += "<div class='time-display'>";
  if (config.use24Hour) {
    html += String(now.hour()) + ":" + (now.minute() < 10 ? "0" : "") + String(now.minute());
  } else {
    int hour12 = now.hour() % 12;
    if (hour12 == 0) hour12 = 12;
    html += String(hour12) + ":" + (now.minute() < 10 ? "0" : "") + String(now.minute()) + 
            (now.hour() >= 12 ? " PM" : " AM");
  }
  html += "</div>";
  
  // System status
  html += "<div class='section'>";
  html += "<h3>📊 System Status</h3>";
  html += "<div class='status " + String(rtcAvailable ? "status-ok" : "status-warn") + "'>RTC: " + 
          String(rtcAvailable ? "Connected" : "Not Found") + "</div>";
  html += "<div class='status " + String(ntpAvailable ? "status-ok" : "status-warn") + "'>NTP: " + 
          String(ntpAvailable ? "Synced" : "No Internet") + "</div>";
  html += "<div class='status status-ok'>Queue: " + String(messageQueue.size()) + "/" + String(config.maxQueueSize) + " messages</div>";
  html += "</div>";
  
  // Quick controls
  html += "<div class='section'>";
  html += "<h3>🎛️ Quick Controls</h3>";
  html += "<button class='btn' onclick='toggleDisplay()'>Toggle Display</button>";
  html += "<button class='btn' onclick='location.href=\"/alarms\"'>⏰ Manage Alarms</button>";
  html += "<button class='btn' onclick='location.href=\"/timer\"'>⏲️ Timer</button>";
  html += "<button class='btn' onclick='location.href=\"/stopwatch\"'>⏱️ Stopwatch</button>";
  html += "<button class='btn' onclick='location.href=\"/messages\"'>📜 Message Queue</button>";
  html += "</div>";
  
  // Configuration form
  html += "<form method='POST' action='/set'>";
  html += "<div class='grid'>";
  
  // Panel & Display Settings
  html += "<div class='section'>";
  html += "<h3>🖥️ Display Settings</h3>";
  html += "<label>Number of Panels:</label>";
  html += "<select name='numPanels'>";
  for (int i = 1; i <= 4; i++) {
    html += "<option value='" + String(i) + "'" + (config.numPanels == i ? " selected" : "") + ">" + String(i) + "</option>";
  }
  html += "</select><br>";
  html += "<label>Brightness (0-255):</label>";
  html += "<input type='range' name='brightness' min='0' max='255' value='" + String(config.brightness) + "'><br>";
  html += "<label>Scroll Speed (1-10):</label>";
  html += "<input type='range' name='scrollSpeed' min='1' max='10' value='" + String(config.scrollSpeed) + "'><br>";
  html += "<label><input type='checkbox' name='showSeconds'" + String(config.showSeconds ? " checked" : "") + "> Show Seconds</label><br>";
  html += "<label><input type='checkbox' name='showDate'" + String(config.showDate ? " checked" : "") + "> Show Date</label><br>";
  html += "<label><input type='checkbox' name='showDayOfWeek'" + String(config.showDayOfWeek ? " checked" : "") + "> Show Day of Week</label>";
  html += "</div>";
  
  // Clock Settings
  html += "<div class='section'>";
  html += "<h3>🕐 Clock Settings</h3>";
  html += "<label><input type='checkbox' name='use24Hour'" + String(config.use24Hour ? " checked" : "") + "> 24-Hour Format</label><br>";
  html += "<label>Timezone Offset (hours):</label>";
  html += "<input type='number' name='timezoneOffset' min='-12' max='12' value='" + String(config.timezoneOffset) + "'><br>";
  html += "<label>Manual Time Offset (minutes):</label>";
  html += "<input type='number' name='manualTimeOffset' min='-1440' max='1440' value='" + String(config.manualTimeOffset) + "'><br>";
  html += "<label>Date Format:</label>";
  html += "<select name='dateFormat'>";
  html += "<option value='0'" + String(config.dateFormat == 0 ? " selected" : "") + ">DD/MM</option>";
  html += "<option value='1'" + String(config.dateFormat == 1 ? " selected" : "") + ">DD-MMM</option>";
  html += "<option value='2'" + String(config.dateFormat == 2 ? " selected" : "") + ">MMM DD</option>";
  html += "</select>";
  html += "</div>";
  
  // Legacy LTI Settings
  html += "<div class='section full-width'>";
  html += "<h3>📈 Safety Tracking (Legacy LTI)</h3>";
  html += "<label><input type='checkbox' name='noLTIsinceInception'" + String(config.noLTIsinceInception ? " checked" : "") + "> No LTI Since Inception</label><br>";
  html += "<label>Days Without LTI:</label>";
  html += "<input type='number' name='daysWithoutLTI' min='0' max='9999' value='" + String(config.daysWithoutLTI) + "'><br>";
  html += "<label>Previous Record:</label>";
  html += "<input type='number' name='previousRecord' min='0' max='9999' value='" + String(config.previousRecord) + "'>";
  html += "</div>";
  
  html += "</div>"; // End grid
  html += "<button type='submit' class='btn btn-success'>💾 Save Settings</button>";
  html += "</form>";
  
  // JavaScript for dynamic controls
  html += R"(
<script>
function toggleDisplay() {
    fetch('/api/display/toggle', {method: 'POST'})
    .then(response => response.json())
    .then(data => {
        alert('Display ' + (data.enabled ? 'enabled' : 'disabled'));
        setTimeout(() => location.reload(), 1000);
    });
}

// Auto-refresh every 30 seconds
setTimeout(() => location.reload(), 30000);
</script>
</body>
</html>)";

  return html;
}


void handleSettingsUpdate(AsyncWebServerRequest *request) {
  // Update configuration from form parameters
  if (request->hasParam("numPanels", true)) {
    config.numPanels = request->getParam("numPanels", true)->value().toInt();
    if (config.numPanels < 1) config.numPanels = 1;
    if (config.numPanels > 4) config.numPanels = 4;
  }
  
  if (request->hasParam("brightness", true)) {
    config.brightness = request->getParam("brightness", true)->value().toInt();
    display.setBrightness(config.brightness);
  }
  
  if (request->hasParam("scrollSpeed", true)) {
    config.scrollSpeed = request->getParam("scrollSpeed", true)->value().toInt();
    scrollDelay = 200 - (config.scrollSpeed * 20);
  }
  
  config.use24Hour = request->hasParam("use24Hour", true);
  config.showSeconds = request->hasParam("showSeconds", true);
  config.showDate = request->hasParam("showDate", true);
  config.showDayOfWeek = request->hasParam("showDayOfWeek", true);
  
  if (request->hasParam("timezoneOffset", true)) {
    config.timezoneOffset = request->getParam("timezoneOffset", true)->value().toInt();
  }
  
  if (request->hasParam("manualTimeOffset", true)) {
    config.manualTimeOffset = request->getParam("manualTimeOffset", true)->value().toInt();
  }
  
  if (request->hasParam("dateFormat", true)) {
    config.dateFormat = request->getParam("dateFormat", true)->value().toInt();
  }
  
  // Legacy LTI settings
  config.noLTIsinceInception = request->hasParam("noLTIsinceInception", true);
  
  if (request->hasParam("daysWithoutLTI", true)) {
    config.daysWithoutLTI = request->getParam("daysWithoutLTI", true)->value().toInt();
  }
  
  if (request->hasParam("previousRecord", true)) {
    config.previousRecord = request->getParam("previousRecord", true)->value().toInt();
  }
  
  // Reinitialize display if panel count changed
  initializeDisplay();
  
  saveConfig();
  Serial.println("Settings updated via web interface");
}

// REST API endpoints
void setupRESTAPI() {
  // Time endpoints
  server.on("/api/time", HTTP_GET, [](AsyncWebServerRequest *request) {
    DateTime now = getCurrentTime();
    DynamicJsonDocument doc(512);
    doc["timestamp"] = now.unixtime();
    doc["formatted"] = now.timestamp();
    doc["hour"] = now.hour();
    doc["minute"] = now.minute();
    doc["second"] = now.second();
    doc["is24hour"] = config.use24Hour;
    doc["timezone_offset"] = config.timezoneOffset;
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/time", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("timestamp", true)) {
      uint32_t timestamp = request->getParam("timestamp", true)->value().toInt();
      if (rtcAvailable) {
        rtc.adjust(DateTime(timestamp));
        Serial.println("Time set via API");
        request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Time updated\"}");
      } else {
        request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"No RTC available\"}");
      }
    } else {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing timestamp parameter\"}");
    }
  });
  
  // Message queue endpoints
  server.on("/api/scroll", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (!request->hasParam("text", true)) {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing text parameter\"}");
      return;
    }
    
    String text = request->getParam("text", true)->value();
    uint8_t priority = request->hasParam("priority", true) ? request->getParam("priority", true)->value().toInt() : 1;
    uint16_t iterations = request->hasParam("iterations", true) ? request->getParam("iterations", true)->value().toInt() : 3;
    String source = request->hasParam("source", true) ? request->getParam("source", true)->value() : "api";
    
    DateTime fromTime, toTime;
    if (request->hasParam("from_time", true)) {
      fromTime = DateTime(request->getParam("from_time", true)->value().toInt());
    }
    if (request->hasParam("to_time", true)) {
      toTime = DateTime(request->getParam("to_time", true)->value().toInt());
    }
    
    addMessage(text, priority, fromTime, toTime, iterations, source);
    
    DynamicJsonDocument doc(256);
    doc["status"] = "ok";
    doc["message"] = "Message added to queue";
    doc["queue_size"] = messageQueue.size();
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/queue", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(2048);
    doc["size"] = messageQueue.size();
    doc["max_size"] = config.maxQueueSize;
    doc["full"] = (messageQueue.size() >= config.maxQueueSize * 0.8); // 80% threshold
    
    JsonArray messages = doc.createNestedArray("messages");
    for (const auto& msg : messageQueue) {
      JsonObject msgObj = messages.createNestedObject();
      msgObj["text"] = msg.text;
      msgObj["priority"] = msg.priority;
      msgObj["iterations"] = msg.iterations;
      msgObj["scrolled_count"] = msg.scrolledCount;
      msgObj["source"] = msg.source;
    }
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/queue/clear", HTTP_POST, [](AsyncWebServerRequest *request) {
    messageQueue.clear();
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Queue cleared\"}");
  });
  
  // Alarm endpoints
  server.on("/api/alarm", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(1024);
    JsonArray alarmArray = doc.createNestedArray("alarms");
    
    for (const auto& alarm : alarms) {
      JsonObject alarmObj = alarmArray.createNestedObject();
      alarmObj["id"] = alarm.id;
      alarmObj["hour"] = alarm.hour;
      alarmObj["minute"] = alarm.minute;
      alarmObj["enabled"] = alarm.enabled;
      alarmObj["repeat_days"] = alarm.repeatDays;
      alarmObj["label"] = alarm.label;
    }
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/alarm", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (!request->hasParam("hour", true) || !request->hasParam("minute", true)) {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing time parameters\"}");
      return;
    }
    
    Alarm newAlarm;
    newAlarm.id = alarms.size();
    newAlarm.hour = request->getParam("hour", true)->value().toInt();
    newAlarm.minute = request->getParam("minute", true)->value().toInt();
    newAlarm.enabled = true;
    newAlarm.repeatDays = request->hasParam("repeat_days", true) ? request->getParam("repeat_days", true)->value().toInt() : 255; // Daily by default
    newAlarm.label = request->hasParam("label", true) ? request->getParam("label", true)->value() : "Alarm";
    newAlarm.snoozed = false;
    newAlarm.soundPattern = 0;
    
    alarms.push_back(newAlarm);
    
    DynamicJsonDocument doc(256);
    doc["status"] = "ok";
    doc["message"] = "Alarm added";
    doc["id"] = newAlarm.id;
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  // Timer endpoints
  server.on("/api/timer", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(512);
    doc["active"] = currentTimer.active;
    doc["duration"] = currentTimer.duration;
    doc["label"] = currentTimer.label;
    
    if (currentTimer.active) {
      uint32_t elapsed = (millis() - currentTimer.startTime) / 1000;
      doc["elapsed"] = elapsed;
      doc["remaining"] = currentTimer.duration - elapsed;
    }
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/timer/start", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (!request->hasParam("duration", true)) {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing duration parameter\"}");
      return;
    }
    
    uint32_t duration = request->getParam("duration", true)->value().toInt();
    String label = request->hasParam("label", true) ? request->getParam("label", true)->value() : "Timer";
    
    startTimer(duration, label);
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Timer started\"}");
  });
  
  server.on("/api/timer/stop", HTTP_POST, [](AsyncWebServerRequest *request) {
    stopTimer();
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Timer stopped\"}");
  });
  
  // Stopwatch endpoints
  server.on("/api/stopwatch", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(256);
    doc["running"] = currentStopwatch.running;
    
    uint32_t totalElapsed = currentStopwatch.elapsedTime;
    if (currentStopwatch.running) {
      totalElapsed += (millis() - currentStopwatch.startTime);
    }
    doc["elapsed"] = totalElapsed / 1000;
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/stopwatch/start", HTTP_POST, [](AsyncWebServerRequest *request) {
    startStopwatch();
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Stopwatch started\"}");
  });
  
  server.on("/api/stopwatch/stop", HTTP_POST, [](AsyncWebServerRequest *request) {
    stopStopwatch();
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Stopwatch stopped\"}");
  });
  
  server.on("/api/stopwatch/reset", HTTP_POST, [](AsyncWebServerRequest *request) {
    resetStopwatch();
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Stopwatch reset\"}");
  });
  
  // Display control endpoints
  server.on("/api/display/toggle", HTTP_POST, [](AsyncWebServerRequest *request) {
    displayEnabled = !displayEnabled;
    DynamicJsonDocument doc(128);
    doc["enabled"] = displayEnabled;
    doc["status"] = "ok";
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/display/brightness", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("value", true)) {
      uint8_t brightness = request->getParam("value", true)->value().toInt();
      if (brightness > 255) brightness = 255;
      config.brightness = brightness;
      display.setBrightness(brightness);
      saveConfig();
      request->send(200, "application/json", "{\"status\":\"ok\",\"brightness\":" + String(brightness) + "}");
    } else {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing brightness value\"}");
    }
  });
  
  // System status endpoint
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(1024);
    doc["uptime"] = millis() / 1000;
    doc["free_heap"] = ESP.getFreeHeap();
    doc["rtc_available"] = rtcAvailable;
    doc["ntp_available"] = ntpAvailable;
    doc["display_enabled"] = displayEnabled;
    doc["wifi_connected"] = WiFi.status() == WL_CONNECTED;
    doc["queue_size"] = messageQueue.size();
    doc["alarm_count"] = alarms.size();
    doc["timer_active"] = currentTimer.active;
    doc["stopwatch_running"] = currentStopwatch.running;
    
    DateTime now = getCurrentTime();
    doc["current_time"] = now.timestamp();
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  // Legacy LTI API endpoints (preserved)
  server.on("/api/lti/increment", HTTP_POST, [](AsyncWebServerRequest *request) {
    config.daysWithoutLTI++;
    if (config.noLTIsinceInception) {
      config.previousRecord = config.daysWithoutLTI;
    }
    config.lastIncrementTime = getCurrentTime();
    saveConfig();
    
    DynamicJsonDocument doc(256);
    doc["status"] = "ok";
    doc["days_without_lti"] = config.daysWithoutLTI;
    doc["previous_record"] = config.previousRecord;
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  server.on("/api/lti/reset", HTTP_POST, [](AsyncWebServerRequest *request) {
    config.daysWithoutLTI = 0;
    config.lastIncrementTime = getCurrentTime();
    saveConfig();
    
    addMessage("⚠️ LTI COUNTER RESET", 0, DateTime(), DateTime(), 5, "system");
    
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"LTI counter reset\"}");
  });
}

// IR remote handling
void handleIRRemote() {
  if (!sCallbackData.justWritten) return;
  
  sCallbackData.justWritten = false;
  uint32_t command = sCallbackData.Command;
  
  // Debug mode
  if (config.debugIR) {
    String debugMsg = "IR: 0x" + String(command, HEX);
    addMessage(debugMsg, 3, DateTime(), DateTime(), 1, "ir");
    Serial.println(debugMsg);
  }
  
  // Handle predefined IR commands
  switch (command) {
    case 0x40: // Power toggle (example code)
      displayEnabled = !displayEnabled;
      break;
      
    case 0x41: // Brightness up
      if (config.brightness < 245) {
        config.brightness += 10;
        display.setBrightness(config.brightness);
        saveConfig();
      }
      break;
      
    case 0x42: // Brightness down
      if (config.brightness > 10) {
        config.brightness -= 10;
        display.setBrightness(config.brightness);
        saveConfig();
      }
      break;
      
    case 0x43: // Scroll speed up
      if (config.scrollSpeed < 10) {
        config.scrollSpeed++;
        scrollDelay = 200 - (config.scrollSpeed * 20);
        saveConfig();
      }
      break;
      
    case 0x44: // Scroll speed down
      if (config.scrollSpeed > 1) {
        config.scrollSpeed--;
        scrollDelay = 200 - (config.scrollSpeed * 20);
        saveConfig();
      }
      break;
      
    case 0x45: // Switch display mode
      currentDisplayMode = (currentDisplayMode + 1) % 4;
      break;
      
    case 0x46: // Alarm snooze
      for (auto& alarm : alarms) {
        if (alarm.enabled && !alarm.snoozed) {
          alarm.snoozed = true;
          alarm.snoozeUntil = DateTime(getCurrentTime().unixtime() + 600); // 10 minutes
          break;
        }
      }
      break;
      
    // Legacy LTI IR codes (preserved from original)
    case 0x48: // Previous record increment
      config.previousRecord++;
      saveConfig();
      addMessage("Previous Record: " + String(config.previousRecord), 2, DateTime(), DateTime(), 2, "ir");
      break;
      
    case 0x49: // Previous record decrement
      if (config.previousRecord > 0) {
        config.previousRecord--;
        saveConfig();
        addMessage("Previous Record: " + String(config.previousRecord), 2, DateTime(), DateTime(), 2, "ir");
      }
      break;
      
    case 0x4A: // Days without LTI increment
      config.daysWithoutLTI++;
      if (config.noLTIsinceInception) {
        config.previousRecord = config.daysWithoutLTI;
      }
      saveConfig();
      addMessage("Days Without LTI: " + String(config.daysWithoutLTI), 2, DateTime(), DateTime(), 2, "ir");
      break;
      
    case 0x4B: // Days without LTI decrement
      if (config.daysWithoutLTI > 0) {
        config.daysWithoutLTI--;
        saveConfig();
        addMessage("Days Without LTI: " + String(config.daysWithoutLTI), 2, DateTime(), DateTime(), 2, "ir");
      }
      break;
      
    default:
      // Log unknown codes for user mapping
      Serial.println("Unknown IR code: 0x" + String(command, HEX));
      break;
  }
  
  delay(200); // Debounce
}

// System tick function (called every second)
void systemTick() {
  static uint32_t lastSecond = 0;
  uint32_t currentSecond = millis() / 1000;
  
  if (currentSecond != lastSecond) {
    lastSecond = currentSecond;
    
    // Check alarms
    checkAlarms();
    
    // Check timer
    checkTimer();
    
    // Handle daily LTI increment (every 5 minutes)
    if (currentSecond % 300 == 0) {
      handleDailyIncrement();
    }
    
    // NTP sync (every hour)
    if (currentSecond % 3600 == 0 && WiFi.status() == WL_CONNECTED) {
      if (timeClient.update()) {
        ntpAvailable = true;
        lastNTPSync = currentSecond;
        Serial.println("NTP time synced");
      }
    }
    
    // Night mode check
    DateTime now = getCurrentTime();
    bool shouldBeNightMode = (now.hour() >= config.nightStartHour || now.hour() < config.nightEndHour);
    
    if (shouldBeNightMode != config.nightMode) {
      config.nightMode = shouldBeNightMode;
      uint8_t targetBrightness = shouldBeNightMode ? config.nightBrightness : config.brightness;
      display.setBrightness(targetBrightness);
      Serial.println("Night mode " + String(shouldBeNightMode ? "enabled" : "disabled"));
    }
  }
}

// ============================================================================
// ENHANCED MAIN SETUP FUNCTION (Updated)
// ============================================================================

void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000);
  
  Serial.println(F("\n" 
    "╔══════════════════════════════════════════════╗\n"
    "║        ESP8266 Clock & Message Hub           ║\n"
    "║              Enhanced Edition                ║\n"
    "╚══════════════════════════════════════════════╝"));
  
  // Hardware initialization
  initializeHardware();
  
  // File system and configuration
  initializeFileSystem();
  
  // Network setup
  initializeNetwork();
  
  // Display and timing
  initializeDisplaySystem();
  
  // Initialize the optimized web server (ADD THIS LINE)
  setupCompleteWebServer();
  
  // Web server and API
  initializeWebServices();
  
  // Final startup
  finalizeSetup();
  
  Serial.println(F("🚀 === SYSTEM READY ==="));
  logSystemInfo();
}

// ============================================================================
// MODULAR INITIALIZATION FUNCTIONS
// ============================================================================

void initializeHardware() {
  Serial.println(F("🔌 Initializing hardware..."));
  
  // Pin setup
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  digitalWrite(LED_BUILTIN, HIGH); // Turn off built-in LED
  
  // I2C for RTC
  Wire.begin();
  Wire.setClock(100000); // 100kHz for RTC stability
  
  // Test buzzer
  for (int i = 0; i < 2; i++) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(100);
    digitalWrite(BUZZER_PIN, LOW);
    delay(100);
  }
  
  Serial.println(F("  ✓ GPIO pins configured"));
  Serial.println(F("  ✓ I2C bus initialized"));
  Serial.println(F("  ✓ Buzzer tested"));
}

void initializeFileSystem() {
  Serial.println(F("💾 Initializing file system..."));
  
  if (!LittleFS.begin()) {
    Serial.println(F("❌ LittleFS mount failed, formatting..."));
    LittleFS.format();
    if (!LittleFS.begin()) {
      Serial.println(F("❌ Critical: File system failed!"));
      while (true) {
        digitalWrite(LED_BUILTIN, !digitalRead(LED_BUILTIN));
        delay(200);
      }
    }
  }
  
  // Load all configuration
  loadConfig();
  loadAlarmsFromFile();
  loadWiFiCredentials();
  
  // File system info
  FSInfo fs_info;
  LittleFS.info(fs_info);
  Serial.printf("  ✓ LittleFS: %u/%u bytes used (%.1f%%)\n", 
                fs_info.usedBytes, fs_info.totalBytes, 
                (fs_info.usedBytes * 100.0) / fs_info.totalBytes);
}

void initializeNetwork() {
  Serial.println(F("🌐 Initializing network..."));
  
  // Generate unique SSID
  String mac = WiFi.macAddress();
  mac.replace(":", "");
  ssid = "ClockHub_" + mac.substring(6);
  
  // Start access point
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(ssid.c_str(), password);
  
  Serial.println("  ✓ Hotspot: " + ssid);
  Serial.println("  ✓ Password: " + String(password));
  Serial.println("  ✓ AP IP: " + WiFi.softAPIP().toString());
  
  // Try to connect to saved WiFi
  WiFi.begin(); // Uses saved credentials
  unsigned long startTime = millis();
  
  while (WiFi.status() != WL_CONNECTED && millis() - startTime < 15000) {
    delay(500);
    Serial.print(".");
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.println("  ✓ WiFi: " + WiFi.SSID());
    Serial.println("  ✓ Station IP: " + WiFi.localIP().toString());
    Serial.println("  ✓ Signal: " + String(WiFi.RSSI()) + " dBm");
    
    // Initialize NTP
    timeClient.begin();
    timeClient.setTimeOffset(config.timezoneOffset * 3600);
    
    if (timeClient.update()) {
      ntpAvailable = true;
      lastNTPSync = millis();
      Serial.println("  ✓ NTP synchronized");
      
      // Sync RTC with NTP if available
      if (rtcAvailable) {
        rtc.adjust(DateTime(timeClient.getEpochTime()));
        Serial.println("  ✓ RTC synchronized with NTP");
      }
    }
  } else {
    Serial.println();
    Serial.println("  ⚠ No WiFi connection - hotspot only");
  }
}

void initializeDisplaySystem() {
  Serial.println(F("🖥️ Initializing display system..."));
  
  // RTC initialization
  if (rtc.begin()) {
    rtcAvailable = true;
    
    if (rtc.lostPower()) {
      Serial.println("  ⚠ RTC lost power, setting compile time");
      rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }
    
    // Get RTC temperature for diagnostics
    float temp = rtc.getTemperature();
    Serial.printf("  ✓ RTC DS3231 found (%.1f°C)\n", temp);
    
    // Set initial time if not set by NTP
    if (!ntpAvailable) {
      config.lastIncrementTime = rtc.now();
    }
  } else {
    rtcAvailable = false;
    Serial.println("  ⚠ RTC DS3231 not found");
    config.lastIncrementTime = DateTime(F(__DATE__), F(__TIME__));
  }
  
  // Display initialization
  initializeDisplay();
  displayTicker.attach(0.001, display_updater);
  
  Serial.printf("  ✓ Display: %d panels (%dx16)\n", config.numPanels, config.numPanels * 32);
  Serial.printf("  ✓ Brightness: %d/255\n", config.brightness);
  
  // IR receiver
  if (initPCIInterruptForTinyReceiver()) {
    Serial.println("  ✓ IR receiver on pin D6");
  } else {
    Serial.println("  ⚠ IR receiver failed");
  }
  
  // Test display
  display.clearDisplay();
  display.setTextColor(0xFFFF);
  display.setFont(&muMatrix8ptRegular);
  display.setCursor(2, 8);
  display.print("STARTING...");
  display.showBuffer();
  //delay(5000);
}

void initializeWebServices() {
  Serial.println(F("🌍 Starting web services..."));
  
  // Main web server setup
  setupWebServer();
  ////setupAdditionalWebPages();
  setupWiFiScanEndpoint();
  
  // OTA update server
  updateServer.setup(&server, "admin", "admin");
  
  server.begin();
  
  Serial.println("  ✓ Web server started");
  Serial.println("  ✓ REST API available");
  Serial.println("  ✓ OTA updates enabled");
  Serial.println();
  Serial.println("📱 Web Interface:");
  Serial.println("   http://" + WiFi.softAPIP().toString() + "/");
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("   http://" + WiFi.localIP().toString() + "/");
  }
}

void finalizeSetup() {
  // System ticker for regular tasks
  systemTicker.attach(1.0, systemTick);
  
  // Perform daily increment check on startup
  if (rtcAvailable) {
    handleDailyIncrement();
  }
  
  // Add startup message to queue
  String startupMsg = "🚀 " + ssid + " Online - " + 
                     String(rtcAvailable ? "RTC OK" : "No RTC") + " - " +
                     String(ntpAvailable ? "NTP OK" : "No NTP");
  
  addMessage(startupMsg, 1, DateTime(), DateTime(), 3, "system");
  
  // Load any startup messages from file
  loadStartupMessages();
  
  // Set initial display mode
  currentDisplayMode = 0; // Start with clock
  
  Serial.println(F("✓ System initialization complete"));
}

void logSystemInfo() {
  Serial.println(F("\n📊 System Information:"));
  Serial.printf("   Chip ID: 0x%08X\n", ESP.getChipId());
  Serial.printf("   Flash: %u bytes\n", ESP.getFlashChipRealSize());
  Serial.printf("   Free Heap: %u bytes\n", ESP.getFreeHeap());
  Serial.printf("   SDK: %s\n", ESP.getSdkVersion());
  
  Serial.println(F("\n⚙️ Configuration:"));
  Serial.printf("   Panels: %d\n", config.numPanels);
  Serial.printf("   Time Format: %s\n", config.use24Hour ? "24-hour" : "12-hour");
  Serial.printf("   Timezone: UTC%+d\n", config.timezoneOffset);
  Serial.printf("   Manual Offset: %+d minutes\n", config.manualTimeOffset);
  Serial.printf("   Scroll Speed: %d/10\n", config.scrollSpeed);
  Serial.printf("   Max Queue Size: %d\n", config.maxQueueSize);
  
  Serial.println(F("\n🔗 Network Access:"));
  Serial.println("   Hotspot SSID: " + ssid);
  Serial.println("   Hotspot Password: " + String(password));
  Serial.println("   Web Interface: http://" + WiFi.softAPIP().toString() + "/");
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("   Also available at: http://" + WiFi.localIP().toString() + "/");
  }
  
  Serial.println(F("\n📡 Available Endpoints:"));
  Serial.println(F("   /           - Main interface"));
  Serial.println(F("   /alarms     - Alarm management"));  
  Serial.println(F("   /timer      - Timer & stopwatch"));
  Serial.println(F("   /messages   - Message queue"));
  Serial.println(F("   /ir         - IR learning"));
  Serial.println(F("   /system     - System info"));
  Serial.println(F("   /wifi       - WiFi config"));
  Serial.println(F("   /preview    - Display preview"));
  Serial.println(F("   /api/*      - REST API"));
  Serial.println(F("   /update     - OTA firmware"));
  
  Serial.println();
}

// ============================================================================
// ENHANCED MESSAGE QUEUE WITH HEART BEAT
// ============================================================================

void setupHeartbeatAPI() {
  // Heartbeat endpoint for ESP32 integration
  server.on("/api/heartbeat", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(512);
    
    doc["status"] = "alive";
    doc["uptime"] = millis() / 1000;
    doc["queue_size"] = messageQueue.size();
    doc["queue_free"] = config.maxQueueSize - messageQueue.size();
    doc["queue_full"] = (messageQueue.size() >= config.maxQueueSize * 0.8);
    doc["accepting_messages"] = (messageQueue.size() < config.maxQueueSize * 0.9);
    doc["current_time"] = getCurrentTime().unixtime();
    doc["time_source"] = ntpAvailable ? "ntp" : (rtcAvailable ? "rtc" : "internal");
    doc["wifi_connected"] = (WiFi.status() == WL_CONNECTED);
    doc["display_enabled"] = displayEnabled;
    
    // Queue statistics
    JsonObject queueStats = doc.createNestedObject("queue_stats");
    int priorities[4] = {0, 0, 0, 0};
    for (const auto& msg : messageQueue) {
      if (msg.priority < 4) priorities[msg.priority]++;
    }
    queueStats["system"] = priorities[0];
    queueStats["user"] = priorities[1]; 
    queueStats["external"] = priorities[2];
    queueStats["info"] = priorities[3];
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
  
  // Bulk message endpoint for ESP32 RSS feeds
  server.on("/api/messages/bulk", HTTP_POST, [](AsyncWebServerRequest *request) {
    // Handle bulk message uploads from ESP32
  }, NULL, [](AsyncWebServerRequest *request, uint8_t *data, size_t len, size_t index, size_t total) {
    // Parse JSON array of messages
    if (index == 0) {
      DynamicJsonDocument doc(4096);
      DeserializationError error = deserializeJson(doc, data, len);
      
      if (!error && doc.is<JsonArray>()) {
        JsonArray messages = doc.as<JsonArray>();
        int added = 0;
        int rejected = 0;
        
        for (JsonObject msgObj : messages) {
          if (messageQueue.size() >= config.maxQueueSize) {
            rejected++;
            continue;
          }
          
          String text = msgObj["text"] | "";
          if (text.length() == 0) continue;
          
          uint8_t priority = msgObj["priority"] | 2; // External feed priority
          uint16_t iterations = msgObj["iterations"] | 3;
          String source = msgObj["source"] | "esp32";
          
          // Parse time constraints if provided
          DateTime fromTime, toTime;
          if (msgObj.containsKey("from_time")) {
            fromTime = DateTime(msgObj["from_time"].as<uint32_t>());
          }
          if (msgObj.containsKey("to_time")) {
            toTime = DateTime(msgObj["to_time"].as<uint32_t>());
          }
          
          addMessage(text, priority, fromTime, toTime, iterations, source);
          added++;
        }
        
        DynamicJsonDocument response(256);
        response["status"] = "ok";
        response["added"] = added;
        response["rejected"] = rejected;
        response["queue_size"] = messageQueue.size();
        
        String responseStr;
        serializeJson(response, responseStr);
        request->send(200, "application/json", responseStr);
      } else {
        request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Invalid JSON\"}");
      }
    }
  });
}

// ============================================================================
// ENHANCED DISPLAY FUNCTIONS WITH EFFECTS
// ============================================================================

// Advanced scrolling effects
enum ScrollEffect {
  SCROLL_NORMAL = 0,
  SCROLL_BOUNCE = 1,
  SCROLL_FADE = 2,
  SCROLL_WAVE = 3
};

void displayScrollingMessageWithEffect(ScrollEffect effect = SCROLL_NORMAL) {
  Message* msg = getNextMessage();
  if (!msg) {
    if (config.numPanels > 1) {
      displayDate();
    }
    return;
  }
  
  uint16_t scrollY = (config.numPanels == 1) ? 9 : 16;
  uint16_t scrollWidth = config.numPanels * 32;
  
  if (currentScrollText != msg->text) {
    currentScrollText = msg->text;
    scrollPosition = scrollWidth;
  }
  
  if (millis() - lastScrollUpdate > scrollDelay) {
    switch (effect) {
      case SCROLL_BOUNCE:
        updateBounceScroll(scrollWidth);
        break;
      case SCROLL_FADE:
        updateFadeScroll(scrollWidth);
        break;
      case SCROLL_WAVE:
        updateWaveScroll(scrollWidth);
        break;
      default:
        updateNormalScroll(scrollWidth);
        break;
    }
    
    lastScrollUpdate = millis();
    
    // Check completion
    int textWidth = currentScrollText.length() * 6;
    if (scrollPosition < -textWidth) {
      scrollPosition = scrollWidth;
      msg->scrolledCount++;
      
      if (msg->scrolledCount >= msg->iterations) {
        messageQueue.erase(
          std::remove_if(messageQueue.begin(), messageQueue.end(),
                        [msg](const Message& m) { return &m == msg; }),
          messageQueue.end()
        );
      }
    }
  }
  
  // Draw text
  display.setFont();
  display.setTextColor(0xFFFF);
  display.setCursor(scrollPosition, scrollY);
  display.print(currentScrollText);
}

void updateNormalScroll(uint16_t scrollWidth) {
  scrollPosition -= 1;
}

void updateBounceScroll(uint16_t scrollWidth) {
  static bool bounceDirection = false;
  static int bounceCounter = 0;
  
  if (bounceCounter++ < 3) {
    scrollPosition -= bounceDirection ? -1 : 1;
  } else {
    scrollPosition -= 1;
    bounceCounter = 0;
    bounceDirection = !bounceDirection;
  }
}

void updateFadeScroll(uint16_t scrollWidth) {
  scrollPosition -= 1;
  // Fade effect would require more advanced display control
  // This is a placeholder for demonstration
}

void updateWaveScroll(uint16_t scrollWidth) {
  static float wavePhase = 0;
  scrollPosition -= 1;
  
  // Add slight vertical wave motion
  int waveOffset = (int)(sin(wavePhase) * 2);
  wavePhase += 0.2;
  
  // Apply wave offset to Y position (implementation depends on display library capabilities)
}

// ============================================================================
// POWER MANAGEMENT AND OPTIMIZATION
// ============================================================================

void setupPowerManagement() {
  // Night mode configuration
  server.on("/api/nightmode", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("enabled", true)) {
      config.nightMode = (request->getParam("enabled", true)->value() == "true");
      saveConfig();
    }
    if (request->hasParam("start_hour", true)) {
      config.nightStartHour = request->getParam("start_hour", true)->value().toInt();
    }
    if (request->hasParam("end_hour", true)) {
      config.nightEndHour = request->getParam("end_hour", true)->value().toInt();
    }
    if (request->hasParam("brightness", true)) {
      config.nightBrightness = request->getParam("brightness", true)->value().toInt();
    }
    
    saveConfig();
    request->send(200, "application/json", "{\"status\":\"ok\"}");
  });
}

// ============================================================================
// ADVANCED FEATURES FOR ESP32 INTEGRATION
// ============================================================================

void setupESP32Integration() {
  // Weather update endpoint
  server.on("/api/weather", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("text", true)) {
      String weatherText = "🌤️ " + request->getParam("text", true)->value();
      addMessage(weatherText, 2, DateTime(), DateTime(), 2, "weather");
      request->send(200, "application/json", "{\"status\":\"ok\"}");
    } else {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing text\"}");
    }
  });
  
  // RSS feed endpoint with category
  server.on("/api/rss", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("headline", true)) {
      String category = request->hasParam("category", true) ? request->getParam("category", true)->value() : "NEWS";
      String headline = "📰 " + category + ": " + request->getParam("headline", true)->value();
      
      // Limit RSS message length
      if (headline.length() > 120) {
        headline = headline.substring(0, 117) + "...";
      }
      
      addMessage(headline, 2, DateTime(), DateTime(), 2, "rss");
      request->send(200, "application/json", "{\"status\":\"ok\"}");
    } else {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing headline\"}");
    }
  });
  
  // System command endpoint (for ESP32 to control this device)
  server.on("/api/command", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("action", true)) {
      String action = request->getParam("action", true)->value();
      
      if (action == "display_toggle") {
        displayEnabled = !displayEnabled;
      } else if (action == "brightness_up") {
        if (config.brightness < 245) {
          config.brightness += 10;
          display.setBrightness(config.brightness);
          saveConfig();
        }
      } else if (action == "brightness_down") {
        if (config.brightness > 10) {
          config.brightness -= 10;
          display.setBrightness(config.brightness);
          saveConfig();
        }
      } else if (action == "clear_queue") {
        messageQueue.clear();
      } else if (action == "emergency_message") {
        if (request->hasParam("text", true)) {
          String emergencyText = "🚨 ALERT: " + request->getParam("text", true)->value();
          addMessage(emergencyText, 0, DateTime(), DateTime(), 10, "emergency");
        }
      }
      
      request->send(200, "application/json", "{\"status\":\"ok\",\"action\":\"" + action + "\"}");
    } else {
      request->send(400, "application/json", "{\"status\":\"error\",\"message\":\"Missing action\"}");
    }
  });
}

// ============================================================================
// STARTUP MESSAGES AND CONFIGURATION LOADING
// ============================================================================

void loadStartupMessages() {
  File file = LittleFS.open("/startup_messages.txt", "r");
  if (file) {
    while (file.available()) {
      String line = file.readStringUntil('\n');
      line.trim();
      if (line.length() > 0 && !line.startsWith("#")) {
        addMessage(line, 3, DateTime(), DateTime(), 1, "startup");
      }
    }
    file.close();
    Serial.println("✓ Startup messages loaded");
  }
}

// ============================================================================
// FINAL MAIN LOOP WITH OPTIMIZATIONS
// ============================================================================

void loop() {
  static unsigned long lastMemoryCheck = 0;
  static unsigned long lastDisplayUpdate = 0;
  
  // Handle IR remote (high priority)
  handleIRRemote();
  
  // Update display (every 50ms for smooth scrolling)
  if (millis() - lastDisplayUpdate >= 50) {
    updateDisplay();
    lastDisplayUpdate = millis();
  }
  
  // Memory check every 30 seconds
  if (millis() - lastMemoryCheck >= 30000) {
    if (ESP.getFreeHeap() < 8192) { // Less than 8KB free
      Serial.println("⚠️ Low memory: " + String(ESP.getFreeHeap()) + " bytes");
      
      // Emergency cleanup
      if (messageQueue.size() > 10) {
        // Remove lowest priority messages
        messageQueue.erase(
          std::remove_if(messageQueue.begin(), messageQueue.end(),
                        [](const Message& m) { return m.priority == 3; }),
          messageQueue.end()
        );
      }
    }
    lastMemoryCheck = millis();
  }
  
  // Yield to prevent watchdog reset
  yield();
  
  // Short delay to prevent excessive CPU usage
  delay(10);
}

// ============================================================================
// UTILITY FUNCTIONS FOR INTEGRATION
// ============================================================================

// Function to be called from main setup()
void setupFullSystem() {
  // Initialize all enhanced features
  setupHeartbeatAPI();
  setupPowerManagement();
  setupESP32Integration();
  setupEnhancedFeatures();
  
  Serial.println("✓ All enhanced features initialized");
}
