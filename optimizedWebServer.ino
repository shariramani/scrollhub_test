// optimizedWebServer.ino - Optimized web server for ESP8266 Clock Hub
// This version stores static files in LittleFS and uses efficient serving

/*
#include <ESP8266WiFi.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
*/

// Forward declarations
void setupOptimizedWebServer();
void createWebFiles();
void setupWebRoutes();
String processor(const String& var);

/*
// External variables (declare these in your main .ino file)
extern AsyncWebServer server;
extern std::vector<Alarm> alarms;
extern std::vector<Message> messageQueue;
extern Config config;
extern String ssid;
extern String password;
extern Timer currentTimer;
extern Stopwatch currentStopwatch;
extern uint8_t currentDisplayMode;
extern bool rtcAvailable;
extern bool ntpAvailable;
*/

// Initialize optimized web server
void setupOptimizedWebServer() {
  // Create web files if they don't exist
  if (!LittleFS.exists("/web/style.css")) {
    Serial.println("Creating web files...");
    createWebFiles();
  }
  
  // Setup routes
  setupWebRoutes();
  
  Serial.println("Optimized web server ready");
}

// Create optimized web files
void createWebFiles() {
  // Create web directory
  LittleFS.mkdir("/web");
  
  // Create CSS file
  File cssFile = LittleFS.open("/web/style.css", "w");
  if (cssFile) {
    cssFile.print(F(
      "body{font-family:Arial,sans-serif;margin:0;padding:10px;background:#f5f5f5}"
      ".container{max-width:800px;margin:0 auto;background:#fff;padding:15px;border-radius:8px;box-shadow:0 2px 8px rgba(0,0,0,0.1)}"
      ".section{margin:15px 0;padding:10px;border:1px solid #ddd;border-radius:5px;background:#fafafa}"
      ".btn{background:#007bff;color:#fff;padding:6px 12px;border:none;border-radius:4px;cursor:pointer;text-decoration:none;display:inline-block;margin:2px}"
      ".btn:hover{background:#0056b3}"
      ".btn-sm{padding:4px 8px;font-size:12px}"
      ".btn-danger{background:#dc3545}"
      ".btn-success{background:#28a745}"
      ".btn-warning{background:#ffc107;color:#212529}"
      "input,select,textarea{padding:6px;margin:3px;border:1px solid #ccc;border-radius:3px}"
      "table{width:100%;border-collapse:collapse;margin:8px 0}"
      "th,td{padding:6px;text-align:left;border-bottom:1px solid #ddd}"
      "th{background:#f8f9fa}"
      ".nav{text-align:center;margin:20px 0;padding:15px;border-top:2px solid #dee2e6}"
      ".status{padding:8px;margin:8px 0;border-radius:4px}"
      ".status-ok{background:#d4edda;color:#155724}"
      ".status-warn{background:#fff3cd;color:#856404}"
      ".status-error{background:#f8d7da;color:#721c24}"
      ".timer-big{text-align:center;font-size:36px;margin:15px 0;color:#495057}"
      ".form-row{margin:8px 0}"
      ".form-row label{display:inline-block;width:120px;font-weight:bold}"
    ));
    cssFile.close();
  }
  
  // Create main page template
  File indexFile = LittleFS.open("/web/index.html", "w");
  if (indexFile) {
    indexFile.print(F(
      "<!DOCTYPE html><html><head><title>Clock Hub</title>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<link rel='stylesheet' href='/web/style.css'></head><body>"
      "<div class='container'><h1>ESP8266 Clock Hub</h1>"
      "<div class='section'><h3>System Status</h3>"
      "<p><strong>Current Time:</strong> %CURRENT_TIME%</p>"
      "<p><strong>Display Mode:</strong> %DISPLAY_MODE%</p>"
      "<p><strong>WiFi:</strong> %WIFI_STATUS%</p>"
      "<p><strong>Free Memory:</strong> %FREE_MEMORY% bytes</p></div>"
      "<div class='section'><h3>Quick Actions</h3>"
      "<a href='/alarms' class='btn'>Manage Alarms</a>"
      "<a href='/timer' class='btn'>Timer & Stopwatch</a>"
      "<a href='/messages' class='btn'>Messages</a>"
      "<a href='/system' class='btn'>System Info</a></div>"
      "<div class='section'><h3>Send Quick Message</h3>"
      "<form method='POST' action='/api/message'>"
      "<input type='text' name='text' placeholder='Enter message...' required style='width:60%'>"
      "<button type='submit' class='btn btn-success'>Send</button></form></div>"
      "<div class='nav'><p>ESP8266 Clock Hub v1.0</p></div></div>"
      "<script>setTimeout(()=>location.reload(),30000);</script></body></html>"
    ));
    indexFile.close();
  }
  
  // Create alarm page template
  File alarmFile = LittleFS.open("/web/alarms.html", "w");
  if (alarmFile) {
    alarmFile.print(F(
      "<!DOCTYPE html><html><head><title>Alarms - Clock Hub</title>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<link rel='stylesheet' href='/web/style.css'></head><body>"
      "<div class='container'><h1>Alarm Management</h1>"
      "<div class='section'><h3>Current Alarms</h3>%ALARM_LIST%</div>"
      "<div class='section'><h3>Add New Alarm</h3>"
      "<form method='POST' action='/alarms/add'>"
      "<div class='form-row'><label>Time:</label>"
      "<input type='number' name='hour' min='0' max='23' placeholder='Hour' required> : "
      "<input type='number' name='minute' min='0' max='59' placeholder='Min' required></div>"
      "<div class='form-row'><label>Label:</label>"
      "<input type='text' name='label' placeholder='Alarm description'></div>"
      "<div class='form-row'><label>Repeat:</label>"
      "<select name='repeat_days'>"
      "<option value='255'>Every day</option>"
      "<option value='62'>Weekdays</option>"
      "<option value='3'>Weekends</option>"
      "<option value='0'>One time</option></select></div>"
      "<button type='submit' class='btn btn-success'>Add Alarm</button></form></div>"
      "<div class='nav'><a href='/' class='btn'>Back to Home</a></div></div></body></html>"
    ));
    alarmFile.close();
  }
  
  // Create timer page template
  File timerFile = LittleFS.open("/web/timer.html", "w");
  if (timerFile) {
    timerFile.print(F(
      "<!DOCTYPE html><html><head><title>Timer - Clock Hub</title>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<link rel='stylesheet' href='/web/style.css'></head><body>"
      "<div class='container'><h1>Timer & Stopwatch</h1>"
      "<div class='section'><h3>Timer</h3>%TIMER_CONTENT%</div>"
      "<div class='section'><h3>Stopwatch</h3>%STOPWATCH_CONTENT%</div>"
      "<div class='nav'><a href='/' class='btn'>Back to Home</a></div></div>"
      "%AUTO_REFRESH%</body></html>"
    ));
    timerFile.close();
  }
  
  // Create messages page template
  File msgFile = LittleFS.open("/web/messages.html", "w");
  if (msgFile) {
    msgFile.print(F(
      "<!DOCTYPE html><html><head><title>Messages - Clock Hub</title>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<link rel='stylesheet' href='/web/style.css'></head><body>"
      "<div class='container'><h1>Message Queue</h1>"
      "<div class='section'><h3>Queue Status</h3>"
      "<p>Messages: %QUEUE_COUNT% / %QUEUE_MAX%</p>%QUEUE_STATUS%</div>"
      "<div class='section'><h3>Current Messages</h3>%MESSAGE_LIST%</div>"
      "<div class='section'><h3>Add Message</h3>"
      "<form method='POST' action='/messages/add'>"
      "<div class='form-row'><label>Text:</label>"
      "<textarea name='text' rows='3' style='width:70%' required></textarea></div>"
      "<div class='form-row'><label>Priority:</label>"
      "<select name='priority'>"
      "<option value='1'>Normal</option>"
      "<option value='0'>High</option>"
      "<option value='2'>Low</option></select></div>"
      "<button type='submit' class='btn btn-success'>Add Message</button></form></div>"
      "<div class='nav'><a href='/' class='btn'>Back to Home</a></div></div></body></html>"
    ));
    msgFile.close();
  }
  
  // Create system page template
  File sysFile = LittleFS.open("/web/system.html", "w");
  if (sysFile) {
    sysFile.print(F(
      "<!DOCTYPE html><html><head><title>System - Clock Hub</title>"
      "<meta name='viewport' content='width=device-width,initial-scale=1'>"
      "<link rel='stylesheet' href='/web/style.css'></head><body>"
      "<div class='container'><h1>System Information</h1>"
      "<div class='section'><h3>System Status</h3>%SYSTEM_INFO%</div>"
      "<div class='section'><h3>Network Status</h3>%NETWORK_INFO%</div>"
      "<div class='section'><h3>Hardware Status</h3>%HARDWARE_INFO%</div>"
      "<div class='section'><h3>Actions</h3>"
      "<form method='POST' action='/system/restart' style='display:inline'>"
      "<button type='submit' class='btn btn-warning' onclick='return confirm(\"Restart?\")'>Restart</button></form> "
      "<form method='POST' action='/system/reset' style='display:inline'>"
      "<input type='hidden' name='confirm' value='yes'>"
      "<button type='submit' class='btn btn-danger' onclick='return confirm(\"Factory Reset?\")'>Factory Reset</button></form></div>"
      "<div class='nav'><a href='/' class='btn'>Back to Home</a></div></div>"
      "<script>setTimeout(()=>location.reload(),30000);</script></body></html>"
    ));
    sysFile.close();
  }
  
  // Create favicon (simple 16x16 icon data)
  File faviconFile = LittleFS.open("/web/favicon.ico", "w");
  if (faviconFile) {
    // Simple 16x16 favicon (clock icon)
    uint8_t favicon[] = {
      0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x10, 0x10, 0x10, 0x00, 0x01, 0x00, 0x04, 0x00, 0x28, 0x01,
      0x00, 0x00, 0x16, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x20, 0x00,
      0x00, 0x00, 0x01, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
    };
    faviconFile.write(favicon, sizeof(favicon));
    faviconFile.close();
  }
  
  Serial.println("Web files created successfully");
}

// Setup web routes
void setupWebRoutes() {
  // Serve static files from LittleFS
  server.serveStatic("/web/", LittleFS, "/web/");
  
  // Favicon
  server.on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists("/web/favicon.ico")) {
      request->send(LittleFS, "/web/favicon.ico", "image/x-icon");
    } else {
      request->send(204); // No content
    }
  });
  
  // Main page
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists("/web/index.html")) {
      request->send(LittleFS, "/web/index.html", "text/html", false, processor);
    } else {
      request->send(500, "text/plain", "Web files not found");
    }
  });
  
  // Alarm management
  server.on("/alarms", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists("/web/alarms.html")) {
      request->send(LittleFS, "/web/alarms.html", "text/html", false, processor);
    } else {
      request->send(500, "text/plain", "Template not found");
    }
  });
  
  // Timer page
  server.on("/timer", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists("/web/timer.html")) {
      request->send(LittleFS, "/web/timer.html", "text/html", false, processor);
    } else {
      request->send(500, "text/plain", "Template not found");
    }
  });
  
  // Messages page
  server.on("/messages", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists("/web/messages.html")) {
      request->send(LittleFS, "/web/messages.html", "text/html", false, processor);
    } else {
      request->send(500, "text/plain", "Template not found");
    }
  });
  
  // System page
  server.on("/system", HTTP_GET, [](AsyncWebServerRequest *request) {
    if (LittleFS.exists("/web/system.html")) {
      request->send(LittleFS, "/web/system.html", "text/html", false, processor);
    } else {
      request->send(500, "text/plain", "Template not found");
    }
  });
  
  // API Endpoints - Compact and efficient
  
  // Quick message API
  server.on("/api/message", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("text", true)) {
      String text = request->getParam("text", true)->value();
      addMessage(text, 1, DateTime(), DateTime(), 3, "web");
    }
    request->redirect("/");
  });
  
  // Alarm management APIs
  server.on("/alarms/add", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("hour", true) && request->hasParam("minute", true)) {
      Alarm newAlarm;
      newAlarm.id = alarms.size();
      newAlarm.hour = request->getParam("hour", true)->value().toInt();
      newAlarm.minute = request->getParam("minute", true)->value().toInt();
      newAlarm.enabled = true;
      newAlarm.repeatDays = request->hasParam("repeat_days", true) ? 
                           request->getParam("repeat_days", true)->value().toInt() : 255;
      newAlarm.label = request->hasParam("label", true) ? 
                      request->getParam("label", true)->value() : "Alarm";
      newAlarm.snoozed = false;
      newAlarm.soundPattern = 0;
      
      alarms.push_back(newAlarm);
      saveAlarmsToFile();
    }
    request->redirect("/alarms");
  });
  
  server.on("/alarms/delete", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("id", true)) {
      uint8_t id = request->getParam("id", true)->value().toInt();
      alarms.erase(std::remove_if(alarms.begin(), alarms.end(),
                                 [id](const Alarm& a) { return a.id == id; }),
                  alarms.end());
      saveAlarmsToFile();
    }
    request->redirect("/alarms");
  });
  
  server.on("/alarms/toggle", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("id", true)) {
      uint8_t id = request->getParam("id", true)->value().toInt();
      for (auto& alarm : alarms) {
        if (alarm.id == id) {
          alarm.enabled = !alarm.enabled;
          alarm.snoozed = false;
          break;
        }
      }
      saveAlarmsToFile();
    }
    request->redirect("/alarms");
  });
  
  // Timer APIs
  server.on("/timer/start", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("minutes", true)) {
      uint32_t minutes = request->getParam("minutes", true)->value().toInt();
      uint32_t seconds = request->hasParam("seconds", true) ? 
                        request->getParam("seconds", true)->value().toInt() : 0;
      String label = request->hasParam("label", true) ? 
                    request->getParam("label", true)->value() : "Timer";
      
      startTimer(minutes * 60 + seconds, label);
      currentDisplayMode = 2;
    }
    request->redirect("/timer");
  });
  
  // Message management APIs
  server.on("/messages/add", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("text", true)) {
      String text = request->getParam("text", true)->value();
      uint8_t priority = request->hasParam("priority", true) ? 
                        request->getParam("priority", true)->value().toInt() : 1;
      
      addMessage(text, priority, DateTime(), DateTime(), 3, "web");
    }
    request->redirect("/messages");
  });
  
  server.on("/messages/clear", HTTP_POST, [](AsyncWebServerRequest *request) {
    messageQueue.clear();
    request->redirect("/messages");
  });
  
  // System APIs
  server.on("/system/restart", HTTP_POST, [](AsyncWebServerRequest *request) {
    request->send(200, "text/plain", "Restarting...");
    delay(1000);
    ESP.restart();
  });
  
  server.on("/system/reset", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("confirm", true) && 
        request->getParam("confirm", true)->value() == "yes") {
      LittleFS.format();
      ESP.restart();
    }
    request->redirect("/system");
  });
}

// Template processor - replaces placeholders with actual data
String processor(const String& var) {
  // Keep processor lightweight to avoid memory issues
  
  if (var == "CURRENT_TIME") {
    DateTime now = getCurrentTime();
    return now.timestamp();
  }
  
  if (var == "DISPLAY_MODE") {
    switch (currentDisplayMode) {
      case 0: return "Clock";
      case 1: return "Messages";
      case 2: return "Timer";
      case 3: return "Stopwatch";
      default: return "Unknown";
    }
  }
  
  if (var == "WIFI_STATUS") {
    if (WiFi.status() == WL_CONNECTED) {
      return "Connected to " + WiFi.SSID();
    }
    return "Hotspot Mode";
  }
  
  if (var == "FREE_MEMORY") {
    return String(ESP.getFreeHeap());
  }
  
  if (var == "ALARM_LIST") {
    String html = "";
    if (alarms.empty()) {
      html = "<p>No alarms configured.</p>";
    } else {
      html = "<table><tr><th>Time</th><th>Label</th><th>Status</th><th>Actions</th></tr>";
      for (const auto& alarm : alarms) {
        html += "<tr>";
        html += "<td>" + String(alarm.hour) + ":" + (alarm.minute < 10 ? "0" : "") + String(alarm.minute) + "</td>";
        html += "<td>" + alarm.label + "</td>";
        html += "<td>" + String(alarm.enabled ? "On" : "Off") + "</td>";
        html += "<td>";
        html += "<form style='display:inline' method='POST' action='/alarms/toggle'>";
        html += "<input type='hidden' name='id' value='" + String(alarm.id) + "'>";
        html += "<button type='submit' class='btn btn-sm'>" + String(alarm.enabled ? "Off" : "On") + "</button></form> ";
        html += "<form style='display:inline' method='POST' action='/alarms/delete'>";
        html += "<input type='hidden' name='id' value='" + String(alarm.id) + "'>";
        html += "<button type='submit' class='btn btn-danger btn-sm' onclick='return confirm(\"Delete?\")'>Del</button></form>";
        html += "</td></tr>";
      }
      html += "</table>";
    }
    return html;
  }
  
  if (var == "TIMER_CONTENT") {
    if (currentTimer.active) {
      uint32_t elapsed = (millis() - currentTimer.startTime) / 1000;
      uint32_t remaining = currentTimer.duration > elapsed ? currentTimer.duration - elapsed : 0;
      uint16_t minutes = remaining / 60;
      uint16_t seconds = remaining % 60;
      
      String html = "<div class='timer-big'>" + String(minutes) + ":" + 
                   (seconds < 10 ? "0" : "") + String(seconds) + "</div>";
      html += "<p>Label: " + currentTimer.label + "</p>";
      html += "<form method='POST' action='/api/timer/stop'>";
      html += "<button type='submit' class='btn btn-danger'>Stop</button></form>";
      return html;
    } else {
      String html = "<form method='POST' action='/timer/start'>";
      html += "<div class='form-row'><label>Duration:</label>";
      html += "<input type='number' name='minutes' min='0' max='999' value='5'> min ";
      html += "<input type='number' name='seconds' min='0' max='59' value='0'> sec</div>";
      html += "<div class='form-row'><label>Label:</label>";
      html += "<input type='text' name='label' placeholder='Timer name'></div>";
      html += "<button type='submit' class='btn btn-success'>Start</button></form>";
      return html;
    }
  }
  
  if (var == "STOPWATCH_CONTENT") {
    uint32_t totalElapsed = currentStopwatch.elapsedTime;
    if (currentStopwatch.running) {
      totalElapsed += (millis() - currentStopwatch.startTime);
    }
    uint32_t seconds = totalElapsed / 1000;
    uint16_t minutes = seconds / 60;
    seconds %= 60;
    
    String html = "<div class='timer-big'>" + String(minutes) + ":" + 
                 (seconds < 10 ? "0" : "") + String(seconds) + "</div>";
    html += "<p>Status: " + String(currentStopwatch.running ? "Running" : "Stopped") + "</p>";
    
    if (currentStopwatch.running) {
      html += "<form style='display:inline' method='POST' action='/api/stopwatch/stop'>";
      html += "<button type='submit' class='btn btn-warning'>Pause</button></form> ";
    } else {
      html += "<form style='display:inline' method='POST' action='/api/stopwatch/start'>";
      html += "<button type='submit' class='btn btn-success'>" + 
             String(totalElapsed > 0 ? "Resume" : "Start") + "</button></form> ";
    }
    html += "<form style='display:inline' method='POST' action='/api/stopwatch/reset'>";
    html += "<button type='submit' class='btn btn-danger'>Reset</button></form>";
    
    return html;
  }
  
  if (var == "AUTO_REFRESH") {
    if (currentTimer.active || currentStopwatch.running) {
      return "<script>setTimeout(()=>location.reload(),1000);</script>";
    }
    return "";
  }
  
  if (var == "QUEUE_COUNT") {
    return String(messageQueue.size());
  }
  
  if (var == "QUEUE_MAX") {
    return String(config.maxQueueSize);
  }
  
  if (var == "QUEUE_STATUS") {
    if (messageQueue.size() >= config.maxQueueSize * 0.8) {
      return "<div class='status status-warn'>Queue nearly full!</div>";
    }
    return "";
  }
  
  if (var == "MESSAGE_LIST") {
    String html = "";
    if (messageQueue.empty()) {
      html = "<p>No messages in queue.</p>";
    } else {
      html = "<table><tr><th>Priority</th><th>Text</th><th>Source</th></tr>";
      for (const auto& msg : messageQueue) {
        html += "<tr>";
        html += "<td>" + String(msg.priority == 0 ? "High" : msg.priority == 1 ? "Normal" : "Low") + "</td>";
        html += "<td>" + msg.text.substring(0, 40) + (msg.text.length() > 40 ? "..." : "") + "</td>";
        html += "<td>" + msg.source + "</td>";
        html += "</tr>";
      }
      html += "</table>";
      html += "<form method='POST' action='/messages/clear' style='margin-top:10px'>";
      html += "<button type='submit' class='btn btn-danger' onclick='return confirm(\"Clear all?\")'>Clear All</button></form>";
    }
    return html;
  }
  
  if (var == "SYSTEM_INFO") {
    String html = "<table>";
    html += "<tr><td><strong>Uptime:</strong></td><td>" + formatUptime(millis()) + "</td></tr>";
    html += "<tr><td><strong>Free Memory:</strong></td><td>" + String(ESP.getFreeHeap()) + " bytes</td></tr>";
    html += "<tr><td><strong>Chip ID:</strong></td><td>" + String(ESP.getChipId(), HEX) + "</td></tr>";
    html += "</table>";
    return html;
  }
  
  if (var == "NETWORK_INFO") {
    String html = "<table>";
    html += "<tr><td><strong>Hotspot SSID:</strong></td><td>" + ssid + "</td></tr>";
    html += "<tr><td><strong>AP IP:</strong></td><td>" + WiFi.softAPIP().toString() + "</td></tr>";
    html += "<tr><td><strong>Connected Clients:</strong></td><td>" + String(WiFi.softAPgetStationNum()) + "</td></tr>";
    if (WiFi.status() == WL_CONNECTED) {
      html += "<tr><td><strong>Connected to:</strong></td><td>" + WiFi.SSID() + "</td></tr>";
      html += "<tr><td><strong>Station IP:</strong></td><td>" + WiFi.localIP().toString() + "</td></tr>";
    }
    html += "</table>";
    return html;
  }
  
  if (var == "HARDWARE_INFO") {
    String html = "<table>";
    html += "<tr><td><strong>RTC DS3231:</strong></td><td>" + String(rtcAvailable ? "Connected" : "Not Found") + "</td></tr>";
    html += "<tr><td><strong>NTP Sync:</strong></td><td>" + String(ntpAvailable ? "Synced" : "No Internet") + "</td></tr>";
    html += "<tr><td><strong>Display Panels:</strong></td><td>" + String(config.numPanels) + " x P10</td></tr>";
    html += "<tr><td><strong>Brightness:</strong></td><td>" + String(config.brightness) + "/255</td></tr>";
    html += "</table>";
    return html;
  }
  
  return String(); // Return empty string for unknown variables
}

/*
// Helper function for uptime formatting
String formatUptime(unsigned long milliseconds) {
  unsigned long seconds = milliseconds / 1000;
  unsigned long minutes = seconds / 60;
  unsigned long hours = minutes / 60;
  unsigned long days = hours / 24;
  
  String result = "";
  if (days > 0) result += String(days) + "d ";
  if (hours % 24 > 0) result += String(hours % 24) + "h ";
  if (minutes % 60 > 0) result += String(minutes % 60) + "m ";
  result += String(seconds % 60) + "s";
  
  return result;
}
*/
// Setup function to call from main setup()
void initializeOptimizedWebServer() {
  // This should be called from your main setup() function
  if (!LittleFS.begin()) {
    Serial.println("LittleFS Mount Failed");
    return;
  }
  
  // Setup optimized web server
  setupOptimizedWebServer();
  
  Serial.println("Web server initialized with LittleFS storage");
  Serial.println("Available endpoints:");
  Serial.println("  / - Main dashboard");
  Serial.println("  /alarms - Alarm management");
  Serial.println("  /timer - Timer and stopwatch");
  Serial.println("  /messages - Message queue");
  Serial.println("  /system - System information");
}

// Add these missing API endpoints that were referenced in the templates
void setupMissingAPIEndpoints() {
  // Timer control APIs
  server.on("/api/timer/stop", HTTP_POST, [](AsyncWebServerRequest *request) {
    currentTimer.active = false;
    currentDisplayMode = 0; // Return to clock mode
    request->redirect("/timer");
  });
  
  // Stopwatch control APIs
  server.on("/api/stopwatch/start", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (!currentStopwatch.running) {
      currentStopwatch.running = true;
      currentStopwatch.startTime = millis();
      currentDisplayMode = 3; // Switch to stopwatch display
    }
    request->redirect("/timer");
  });
  
  server.on("/api/stopwatch/stop", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (currentStopwatch.running) {
      currentStopwatch.elapsedTime += (millis() - currentStopwatch.startTime);
      currentStopwatch.running = false;
    }
    request->redirect("/timer");
  });
  
  server.on("/api/stopwatch/reset", HTTP_POST, [](AsyncWebServerRequest *request) {
    currentStopwatch.running = false;
    currentStopwatch.elapsedTime = 0;
    currentStopwatch.startTime = 0;
    currentDisplayMode = 0; // Return to clock mode
    request->redirect("/timer");
  });
  
  // JSON API for AJAX requests (lightweight)
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest *request) {
    DynamicJsonDocument doc(512);
    
    doc["time"] = getCurrentTime().timestamp();
    doc["mode"] = currentDisplayMode;
    doc["wifi_connected"] = (WiFi.status() == WL_CONNECTED);
    doc["free_memory"] = ESP.getFreeHeap();
    doc["queue_size"] = messageQueue.size();
    doc["active_alarms"] = getActiveAlarmCount();
    
    if (currentTimer.active) {
      uint32_t elapsed = (millis() - currentTimer.startTime) / 1000;
      uint32_t remaining = currentTimer.duration > elapsed ? currentTimer.duration - elapsed : 0;
      doc["timer_remaining"] = remaining;
    }
    
    if (currentStopwatch.running) {
      uint32_t totalElapsed = currentStopwatch.elapsedTime + (millis() - currentStopwatch.startTime);
      doc["stopwatch_elapsed"] = totalElapsed / 1000;
    }
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
}

// Optimized file serving with compression support
void setupOptimizedFileServing() {
  // Enable GZIP compression for text files if supported
  server.serveStatic("/web/", LittleFS, "/web/").setDefaultFile("index.html");
  
  // Custom 404 handler
  server.onNotFound([](AsyncWebServerRequest *request) {
    if (request->url().startsWith("/api/")) {
      request->send(404, "application/json", "{\"error\":\"API endpoint not found\"}");
    } else {
      // Redirect to main page for unknown paths
      request->redirect("/");
    }
  });
}

// Memory monitoring function
void logMemoryUsage(const char* location) {
  Serial.print("Free heap at ");
  Serial.print(location);
  Serial.print(": ");
  Serial.println(ESP.getFreeHeap());
}

// File system utilities
bool checkWebFilesExist() {
  const char* requiredFiles[] = {
    "/web/style.css",
    "/web/index.html",
    "/web/alarms.html",
    "/web/timer.html",
    "/web/messages.html",
    "/web/system.html"
  };
  
  for (int i = 0; i < 6; i++) {
    if (!LittleFS.exists(requiredFiles[i])) {
      Serial.print("Missing file: ");
      Serial.println(requiredFiles[i]);
      return false;
    }
  }
  return true;
}

// Clean up old or corrupted web files
void cleanupWebFiles() {
  if (LittleFS.exists("/web")) {
    // Remove old web directory
    LittleFS.rmdir("/web");
  }
  // Recreate fresh files
  createWebFiles();
}

// Complete setup function - call this instead of setupOptimizedWebServer
void setupCompleteWebServer() {
  Serial.println("Setting up optimized web server...");
  logMemoryUsage("start");
  
  // Initialize LittleFS
  if (!LittleFS.begin()) {
    Serial.println("LittleFS Mount Failed - formatting...");
    LittleFS.format();
    if (!LittleFS.begin()) {
      Serial.println("LittleFS format failed!");
      return;
    }
  }
  
  logMemoryUsage("after LittleFS init");
  
  // Check if web files exist and are valid
  if (!checkWebFilesExist()) {
    Serial.println("Web files missing or corrupted, recreating...");
    createWebFiles();
  }
  
  logMemoryUsage("after file creation");
  
  // Setup all routes
  setupWebRoutes();
  setupMissingAPIEndpoints();
  setupOptimizedFileServing();
  
  logMemoryUsage("after route setup");
  
  Serial.println("Web server setup complete!");
  Serial.print("Access the interface at: http://");
  Serial.println(WiFi.softAPIP());
  
  // List files for debugging
  Serial.println("Web files created:");
  Dir dir = LittleFS.openDir("/web");
  while (dir.next()) {
    Serial.print("  ");
    Serial.print(dir.fileName());
    Serial.print(" (");
    Serial.print(dir.fileSize());
    Serial.println(" bytes)");
  }
}

/*
// External function declarations that need to be implemented in main file
extern DateTime getCurrentTime();
extern void startTimer(uint32_t seconds, String label);
extern void addMessage(String text, uint8_t priority, DateTime fromTime, DateTime toTime, uint16_t iterations, String source);
extern void saveAlarmsToFile();
extern int getActiveAlarmCount();

*/
