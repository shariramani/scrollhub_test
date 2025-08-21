// Additional Web Pages and Enhanced Features for ESP8266 Clock Hub
// This extends the main code with specialized management pages



/////////////////////////////////////////////////////////
/*
// Additional web server routes for specialized management
void setupAdditionalWebPages() {
  
  // ============================================================================
  // ALARM MANAGEMENT PAGE
  // ============================================================================
  server.on("/alarms", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateAlarmPage();
    request->send(200, "text/html", html);
  });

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
                      request->getParam("label", true)->value() : "Alarm " + String(newAlarm.id + 1);
      newAlarm.snoozed = false;
      newAlarm.soundPattern = request->hasParam("sound_pattern", true) ? 
                             request->getParam("sound_pattern", true)->value().toInt() : 0;
      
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
          alarm.snoozed = false; // Clear snooze when toggling
          break;
        }
      }
      saveAlarmsToFile();
    }
    request->redirect("/alarms");
  });

  // ============================================================================
  // TIMER & STOPWATCH PAGE  
  // ============================================================================
  server.on("/timer", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateTimerPage();
    request->send(200, "text/html", html);
  });

  server.on("/timer/start", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("minutes", true)) {
      uint32_t minutes = request->getParam("minutes", true)->value().toInt();
      uint32_t seconds = request->hasParam("seconds", true) ? 
                        request->getParam("seconds", true)->value().toInt() : 0;
      String label = request->hasParam("label", true) ? 
                    request->getParam("label", true)->value() : "Timer";
      
      startTimer(minutes * 60 + seconds, label);
      currentDisplayMode = 2; // Switch to timer display
    }
    request->redirect("/timer");
  });

  server.on("/stopwatch", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateStopwatchPage();
    request->send(200, "text/html", html);
  });

  // ============================================================================
  // MESSAGE QUEUE MANAGEMENT
  // ============================================================================
  server.on("/messages", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateMessageQueuePage();
    request->send(200, "text/html", html);
  });

  server.on("/messages/add", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("text", true)) {
      String text = request->getParam("text", true)->value();
      uint8_t priority = request->hasParam("priority", true) ? 
                        request->getParam("priority", true)->value().toInt() : 1;
      uint16_t iterations = request->hasParam("iterations", true) ? 
                           request->getParam("iterations", true)->value().toInt() : 3;
      
      DateTime fromTime, toTime;
      if (request->hasParam("from_time", true) && request->getParam("from_time", true)->value().length() > 0) {
        // Parse datetime-local format: YYYY-MM-DDTHH:mm
        String timeStr = request->getParam("from_time", true)->value();
        fromTime = parseDateTimeString(timeStr);
      }
      if (request->hasParam("to_time", true) && request->getParam("to_time", true)->value().length() > 0) {
        String timeStr = request->getParam("to_time", true)->value();
        toTime = parseDateTimeString(timeStr);
      }
      
      addMessage(text, priority, fromTime, toTime, iterations, "webui");
    }
    request->redirect("/messages");
  });

  server.on("/messages/clear", HTTP_POST, [](AsyncWebServerRequest *request) {
    messageQueue.clear();
    request->redirect("/messages");
  });

  // ============================================================================
  // IR REMOTE LEARNING PAGE
  // ============================================================================
  server.on("/ir", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateIRLearningPage();
    request->send(200, "text/html", html);
  });

  server.on("/ir/learn", HTTP_POST, [](AsyncWebServerRequest *request) {
    config.debugIR = true; // Enable learning mode
    addMessage("IR Learning Mode ON - Press remote buttons", 1, DateTime(), DateTime(), 1, "system");
    request->send(200, "application/json", "{\"status\":\"ok\",\"message\":\"Learning mode enabled\"}");
  });

  server.on("/ir/save", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("function", true) && request->hasParam("code", true)) {
      String function = request->getParam("function", true)->value();
      uint32_t code = strtoul(request->getParam("code", true)->value().c_str(), NULL, 16);
      
      // Map function name to code (simplified mapping)
      saveIRMapping(function, code);
      
      config.debugIR = false; // Disable learning mode
    }
    request->redirect("/ir");
  });

  // ============================================================================
  // SYSTEM SETTINGS & INFO PAGE
  // ============================================================================
  server.on("/system", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateSystemPage();
    request->send(200, "text/html", html);
  });

  server.on("/system/reset", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("confirm", true) && request->getParam("confirm", true)->value() == "yes") {
      // Reset to factory defaults
      LittleFS.format();
      ESP.restart();
    }
    request->redirect("/system");
  });

  server.on("/system/restart", HTTP_POST, [](AsyncWebServerRequest *request) {
    request->send(200, "text/plain", "Restarting in 3 seconds...");
    delay(3000);
    ESP.restart();
  });

  // ============================================================================
  // DISPLAY LAYOUT PREVIEW
  // ============================================================================
  server.on("/preview", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateDisplayPreviewPage();
    request->send(200, "text/html", html);
  });

  // ============================================================================
  // WIFI CONFIGURATION PAGE
  // ============================================================================
  server.on("/wifi", HTTP_GET, [](AsyncWebServerRequest *request) {
    String html = generateWiFiPage();
    request->send(200, "text/html", html);
  });

  server.on("/wifi/connect", HTTP_POST, [](AsyncWebServerRequest *request) {
    if (request->hasParam("ssid", true) && request->hasParam("password", true)) {
      String ssid = request->getParam("ssid", true)->value();
      String password = request->getParam("password", true)->value();
      
      // Save credentials and attempt connection
      WiFi.begin(ssid.c_str(), password.c_str());
      
      // Save to persistent storage
      saveWiFiCredentials(ssid, password);
      
      String html = "<html><head><meta http-equiv='refresh' content='10;url=/'></head>";
      html += "<body><h1>Connecting to WiFi...</h1>";
      html += "<p>SSID: " + ssid + "</p>";
      html += "<p>Please wait while connecting. You will be redirected automatically.</p>";
      html += "<p>If connection fails, the device will continue as hotspot.</p>";
      html += "</body></html>";
      
      request->send(200, "text/html", html);
    } else {
      request->redirect("/wifi");
    }
  });
}

// ============================================================================
// PAGE GENERATORS
// ============================================================================

String generateAlarmPage() {
  String html = generatePageHeader("Alarm Management");
  
  html += "<div class='container'>";
  html += "<h1>Alarm Management</h1>";
  
  // Current alarms list
  html += "<div class='section'>";
  html += "<h3>Current Alarms</h3>";
  
  if (alarms.empty()) {
    html += "<p>No alarms configured.</p>";
  } else {
    html += "<table>";
    html += "<tr><th>Time</th><th>Label</th><th>Days</th><th>Status</th><th>Actions</th></tr>";
    
    for (const auto& alarm : alarms) {
      html += "<tr>";
      html += "<td>" + String(alarm.hour) + ":" + (alarm.minute < 10 ? "0" : "") + String(alarm.minute) + "</td>";
      html += "<td>" + alarm.label + "</td>";
      html += "<td>" + getRepeatDaysText(alarm.repeatDays) + "</td>";
      html += "<td>" + String(alarm.enabled ? (alarm.snoozed ? "Snoozed" : "Enabled") : "Disabled") + "</td>";
      html += "<td>";
      html += "<form style='display:inline' method='POST' action='/alarms/toggle'>";
      html += "<input type='hidden' name='id' value='" + String(alarm.id) + "'>";
      html += "<button type='submit' class='btn btn-sm'>" + String(alarm.enabled ? "Disable" : "Enable") + "</button>";
      html += "</form> ";
      html += "<form style='display:inline' method='POST' action='/alarms/delete'>";
      html += "<input type='hidden' name='id' value='" + String(alarm.id) + "'>";
      html += "<button type='submit' class='btn btn-danger btn-sm' onclick='return confirm(\"Delete this alarm?\")'>Delete</button>";
      html += "</form>";
      html += "</td>";
      html += "</tr>";
    }
    html += "</table>";
  }
  html += "</div>";
  
  // Add new alarm form
  html += "<div class='section'>";
  html += "<h3>Add New Alarm</h3>";
  html += "<form method='POST' action='/alarms/add'>";
  html += "<div class='form-row'>";
  html += "<label>Time:</label>";
  html += "<input type='number' name='hour' min='0' max='23' placeholder='Hour' required> : ";
  html += "<input type='number' name='minute' min='0' max='59' placeholder='Min' required>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Label:</label>";
  html += "<input type='text' name='label' placeholder='Alarm description' maxlength='50'>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Repeat:</label>";
  html += "<select name='repeat_days'>";
  html += "<option value='0'>One time only</option>";
  html += "<option value='255' selected>Every day</option>";
  html += "<option value='62'>Weekdays (Mon-Fri)</option>";
  html += "<option value='3'>Weekends (Sat-Sun)</option>";
  html += "</select>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Sound Pattern:</label>";
  html += "<select name='sound_pattern'>";
  html += "<option value='0'>Standard</option>";
  html += "<option value='1'>Gentle</option>";
  html += "<option value='2'>Urgent</option>";
  html += "</select>";
  html += "</div>";
  html += "<button type='submit' class='btn btn-success'>Add Alarm</button>";
  html += "</form>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  html += generatePageFooter();
  return html;
}

String generateTimerPage() {
  String html = generatePageHeader("Timer & Stopwatch");
  
  html += "<div class='container'>";
  html += "<h1>Timer & Stopwatch</h1>";
  
  // Timer section
  html += "<div class='section'>";
  html += "<h3>Timer</h3>";
  
  if (currentTimer.active) {
    uint32_t elapsed = (millis() - currentTimer.startTime) / 1000;
    uint32_t remaining = currentTimer.duration > elapsed ? currentTimer.duration - elapsed : 0;
    uint16_t minutes = remaining / 60;
    uint16_t seconds = remaining % 60;
    
    html += "<div class='timer-display'>";
    html += "<h2>" + String(minutes) + ":" + (seconds < 10 ? "0" : "") + String(seconds) + "</h2>";
    html += "<p>Label: " + currentTimer.label + "</p>";
    html += "</div>";
    
    html += "<form method='POST' action='/api/timer/stop'>";
    html += "<button type='submit' class='btn btn-danger'>Stop Timer</button>";
    html += "</form>";
  } else {
    html += "<form method='POST' action='/timer/start'>";
    html += "<div class='form-row'>";
    html += "<label>Duration:</label>";
    html += "<input type='number' name='minutes' min='0' max='999' placeholder='Minutes' value='5'> : ";
    html += "<input type='number' name='seconds' min='0' max='59' placeholder='Seconds' value='0'>";
    html += "</div>";
    html += "<div class='form-row'>";
    html += "<label>Label:</label>";
    html += "<input type='text' name='label' placeholder='Timer description' maxlength='30'>";
    html += "</div>";
    html += "<button type='submit' class='btn btn-success'>Start Timer</button>";
    html += "</form>";
  }
  html += "</div>";
  
  // Stopwatch section
  html += "<div class='section'>";
  html += "<h3>Stopwatch</h3>";
  
  uint32_t totalElapsed = currentStopwatch.elapsedTime;
  if (currentStopwatch.running) {
    totalElapsed += (millis() - currentStopwatch.startTime);
  }
  uint32_t seconds = totalElapsed / 1000;
  uint16_t minutes = seconds / 60;
  seconds %= 60;
  
  html += "<div class='timer-display'>";
  html += "<h2>" + String(minutes) + ":" + (seconds < 10 ? "0" : "") + String(seconds) + "</h2>";
  html += "<p>Status: " + String(currentStopwatch.running ? "Running" : "Stopped") + "</p>";
  html += "</div>";
  
  html += "<div class='button-row'>";
  if (currentStopwatch.running) {
    html += "<form style='display:inline' method='POST' action='/api/stopwatch/stop'>";
    html += "<button type='submit' class='btn btn-warning'>Pause</button>";
    html += "</form>";
  } else {
    html += "<form style='display:inline' method='POST' action='/api/stopwatch/start'>";
    html += "<button type='submit' class='btn btn-success'>" + String(totalElapsed > 0 ? "Resume" : "Start") + "</button>";
    html += "</form>";
  }
  html += "<form style='display:inline' method='POST' action='/api/stopwatch/reset'>";
  html += "<button type='submit' class='btn btn-danger'>Reset</button>";
  html += "</form>";
  html += "</div>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  
  // Auto-refresh for active timers
  html += "<script>";
  html += "if (" + String(currentTimer.active || currentStopwatch.running ? "true" : "false") + ") {";
  html += "  setTimeout(() => location.reload(), 1000);";
  html += "}";
  html += "</script>";
  
  html += generatePageFooter();
  return html;
}

String generateStopwatchPage() {
  // This function was referenced but not defined in the original
  return generateTimerPage(); // Reuse timer page for now
}

String generateMessageQueuePage() {
  String html = generatePageHeader("Message Queue");
  
  html += "<div class='container'>";
  html += "<h1>Message Queue Management</h1>";
  
  // Queue status
  html += "<div class='section'>";
  html += "<h3>Queue Status</h3>";
  html += "<p>Messages in queue: " + String(messageQueue.size()) + " / " + String(config.maxQueueSize) + "</p>";
  
  if (messageQueue.size() >= config.maxQueueSize * 0.8) {
    html += "<div class='status status-warn'>Queue is nearly full!</div>";
  }
  html += "</div>";
  
  // Current messages
  html += "<div class='section'>";
  html += "<h3>Current Messages</h3>";
  
  if (messageQueue.empty()) {
    html += "<p>No messages in queue.</p>";
  } else {
    html += "<table>";
    html += "<tr><th>Priority</th><th>Text</th><th>Source</th><th>Progress</th><th>Time Constraints</th></tr>";
    
    for (const auto& msg : messageQueue) {
      html += "<tr class='priority-" + String(msg.priority) + "'>";
      html += "<td>" + getPriorityText(msg.priority) + "</td>";
      html += "<td>" + msg.text.substring(0, 50) + (msg.text.length() > 50 ? "..." : "") + "</td>";
      html += "<td>" + msg.source + "</td>";
      html += "<td>" + String(msg.scrolledCount) + "/" + String(msg.iterations) + "</td>";
      html += "<td>";
      if (msg.hasTimeConstraints) {
        if (msg.fromTime.isValid()) html += "From: " + msg.fromTime.timestamp() + "<br>";
        if (msg.toTime.isValid()) html += "Until: " + msg.toTime.timestamp();
      } else {
        html += "None";
      }
      html += "</td>";
      html += "</tr>";
    }
    html += "</table>";
  }
  
  html += "<form method='POST' action='/messages/clear' style='margin-top: 10px;'>";
  html += "<button type='submit' class='btn btn-danger' onclick='return confirm(\"Clear all messages?\")'>Clear Queue</button>";
  html += "</form>";
  html += "</div>";
  
  // Add message form
  html += "<div class='section'>";
  html += "<h3>Add Message</h3>";
  html += "<form method='POST' action='/messages/add'>";
  html += "<div class='form-row'>";
  html += "<label>Message Text:</label>";
  html += "<textarea name='text' rows='3' cols='50' placeholder='Enter your message here...' required></textarea>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Priority:</label>";
  html += "<select name='priority'>";
  html += "<option value='3'>Info (Low)</option>";
  html += "<option value='2'>External Feed</option>";
  html += "<option value='1' selected>User Message</option>";
  html += "<option value='0'>System Alert</option>";
  html += "</select>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Iterations:</label>";
  html += "<input type='number' name='iterations' min='1' max='20' value='3'>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Start Time (optional):</label>";
  html += "<input type='datetime-local' name='from_time'>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>End Time (optional):</label>";
  html += "<input type='datetime-local' name='to_time'>";
  html += "</div>";
  html += "<button type='submit' class='btn btn-success'>Add Message</button>";
  html += "</form>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  html += generatePageFooter();
  return html;
}

String generateIRLearningPage() {
  String html = generatePageHeader("IR Remote Learning");
  
  html += "<div class='container'>";
  html += "<h1>IR Remote Learning</h1>";
  
  html += "<div class='section'>";
  html += "<h3>Learn IR Codes</h3>";
  html += "<p>Click 'Start Learning' below, then press buttons on your remote control. The received codes will appear here.</p>";
  
  html += "<div id='learned-codes'>";
  html += "<p>No codes learned yet.</p>";
  html += "</div>";
  
  html += "<button id='learn-btn' class='btn btn-success' onclick='startLearning()'>Start Learning</button>";
  html += "<button id='stop-btn' class='btn btn-danger' onclick='stopLearning()' style='display:none'>Stop Learning</button>";
  html += "</div>";
  
  html += "<div class='section'>";
  html += "<h3>Function Mapping</h3>";
  html += "<table>";
  html += "<tr><th>Function</th><th>Current Code</th><th>Action</th></tr>";
  html += "<tr><td>Power Toggle</td><td>0x40</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "<tr><td>Brightness Up</td><td>0x41</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "<tr><td>Brightness Down</td><td>0x42</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "<tr><td>Scroll Speed Up</td><td>0x43</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "<tr><td>Scroll Speed Down</td><td>0x44</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "<tr><td>Mode Switch</td><td>0x45</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "<tr><td>Alarm Snooze</td><td>0x46</td><td><button class='btn btn-sm'>Remap</button></td></tr>";
  html += "</table>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  
  // JavaScript for IR learning - keeping it simple for Arduino IDE
  html += "<script>";
  html += "var learningActive = false;";
  html += "var learnedCodes = [];";
  html += "function startLearning() {";
  html += "  learningActive = true;";
  html += "  document.getElementById('learn-btn').style.display = 'none';";
  html += "  document.getElementById('stop-btn').style.display = 'inline-block';";
  html += "  fetch('/ir/learn', {method: 'POST'});";
  html += "}";
  html += "function stopLearning() {";
  html += "  learningActive = false;";
  html += "  document.getElementById('learn-btn').style.display = 'inline-block';";
  html += "  document.getElementById('stop-btn').style.display = 'none';";
  html += "}";
  html += "</script>";
  
  html += generatePageFooter();
  return html;
}

// Helper functions for page generation
String generatePageHeader(String title) {
  String html = "<!DOCTYPE html>";
  html += "<html>";
  html += "<head>";
  html += "<title>" + title + " - Clock Hub</title>";
  html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
  html += "<style>";
  html += "body { font-family: Arial, sans-serif; margin: 0; padding: 20px; background: #f0f0f0; }";
  html += ".container { max-width: 1000px; margin: 0 auto; background: white; padding: 20px; border-radius: 10px; box-shadow: 0 2px 10px rgba(0,0,0,0.1); }";
  html += ".section { margin: 20px 0; padding: 15px; border: 1px solid #ddd; border-radius: 5px; background: #fafafa; }";
  html += ".btn { background: #007bff; color: white; padding: 8px 16px; border: none; border-radius: 4px; cursor: pointer; margin: 3px; text-decoration: none; display: inline-block; }";
  html += ".btn:hover { background: #0056b3; }";
  html += ".btn-danger { background: #dc3545; }";
  html += ".btn-success { background: #28a745; }";
  html += ".btn-warning { background: #ffc107; color: #212529; }";
  html += ".btn-sm { padding: 4px 8px; font-size: 12px; }";
  html += "input, select, textarea { padding: 8px; margin: 5px; border: 1px solid #ccc; border-radius: 3px; }";
  html += ".form-row { margin: 10px 0; }";
  html += ".form-row label { display: inline-block; width: 150px; font-weight: bold; }";
  html += "table { width: 100%; border-collapse: collapse; margin: 10px 0; }";
  html += "th, td { padding: 8px; text-align: left; border-bottom: 1px solid #ddd; }";
  html += "th { background: #f8f9fa; font-weight: bold; }";
  html += ".status { padding: 10px; margin: 10px 0; border-radius: 5px; }";
  html += ".status-ok { background: #d4edda; color: #155724; }";
  html += ".status-warn { background: #fff3cd; color: #856404; }";
  html += ".status-error { background: #f8d7da; color: #721c24; }";
  html += ".timer-display { text-align: center; margin: 20px 0; padding: 20px; background: #e9ecef; border-radius: 8px; }";
  html += ".timer-display h2 { font-size: 48px; margin: 10px 0; color: #495057; }";
  html += ".button-row { text-align: center; margin: 15px 0; }";
  html += ".navigation { margin: 30px 0; padding: 20px; text-align: center; border-top: 2px solid #dee2e6; }";
  html += ".priority-0 { background-color: #ffebee; }";
  html += ".priority-1 { background-color: #f3e5f5; }";
  html += ".priority-2 { background-color: #e8f5e8; }";
  html += ".priority-3 { background-color: #fff3e0; }";
  html += "</style>";
  html += "</head>";
  html += "<body>";
  
  return html;
}

String generatePageFooter() {
  return "</body></html>";
}

String generateSystemPage() {
  String html = generatePageHeader("System Information");
  
  html += "<div class='container'>";
  html += "<h1>System Information & Settings</h1>";
  
  // System Status
  html += "<div class='section'>";
  html += "<h3>System Status</h3>";
  html += "<table>";
  html += "<tr><td><strong>Uptime:</strong></td><td>" + formatUptime(millis()) + "</td></tr>";
  html += "<tr><td><strong>Free Memory:</strong></td><td>" + String(ESP.getFreeHeap()) + " bytes</td></tr>";
  html += "<tr><td><strong>Flash Size:</strong></td><td>" + String(ESP.getFlashChipRealSize()) + " bytes</td></tr>";
  html += "<tr><td><strong>Sketch Size:</strong></td><td>" + String(ESP.getSketchSize()) + " bytes</td></tr>";
  html += "<tr><td><strong>Free Sketch Space:</strong></td><td>" + String(ESP.getFreeSketchSpace()) + " bytes</td></tr>";
  html += "<tr><td><strong>Chip ID:</strong></td><td>" + String(ESP.getChipId(), HEX) + "</td></tr>";
  html += "<tr><td><strong>SDK Version:</strong></td><td>" + String(ESP.getSdkVersion()) + "</td></tr>";
  html += "</table>";
  html += "</div>";
  
  // Network Status
  html += "<div class='section'>";
  html += "<h3>Network Status</h3>";
  html += "<table>";
  html += "<tr><td><strong>WiFi Mode:</strong></td><td>AP + STA</td></tr>";
  html += "<tr><td><strong>Hotspot SSID:</strong></td><td>" + ssid + "</td></tr>";
  html += "<tr><td><strong>AP IP:</strong></td><td>" + WiFi.softAPIP().toString() + "</td></tr>";
  html += "<tr><td><strong>Connected Clients:</strong></td><td>" + String(WiFi.softAPgetStationNum()) + "</td></tr>";
  
  if (WiFi.status() == WL_CONNECTED) {
    html += "<tr><td><strong>Connected to:</strong></td><td>" + WiFi.SSID() + "</td></tr>";
    html += "<tr><td><strong>Station IP:</strong></td><td>" + WiFi.localIP().toString() + "</td></tr>";
    html += "<tr><td><strong>Signal Strength:</strong></td><td>" + String(WiFi.RSSI()) + " dBm</td></tr>";
  } else {
    html += "<tr><td><strong>WiFi Station:</strong></td><td>Not connected</td></tr>";
  }
  html += "</table>";
  html += "</div>";
  
  // Hardware Status
  html += "<div class='section'>";
  html += "<h3>Hardware Status</h3>";
  html += "<table>";
  html += "<tr><td><strong>RTC DS3231:</strong></td><td>" + String(rtcAvailable ? "Connected" : "Not Found") + "</td></tr>";
  html += "<tr><td><strong>NTP Sync:</strong></td><td>" + String(ntpAvailable ? "Synced" : "No Internet") + "</td></tr>";
  html += "<tr><td><strong>IR Receiver:</strong></td><td>Pin D6</td></tr>";
  html += "<tr><td><strong>Buzzer:</strong></td><td>Pin D1</td></tr>";
  html += "<tr><td><strong>Display Panels:</strong></td><td>" + String(config.numPanels) + "x P10 32x16</td></tr>";
  html += "<tr><td><strong>Current Brightness:</strong></td><td>" + String(config.brightness) + " / 255</td></tr>";
  html += "</table>";
  html += "</div>";
  
  // File System Status
  html += "<div class='section'>";
  html += "<h3>File System</h3>";
  FSInfo fs_info;
  LittleFS.info(fs_info);
  html += "<table>";
  html += "<tr><td><strong>Total Space:</strong></td><td>" + String(fs_info.totalBytes) + " bytes</td></tr>";
  html += "<tr><td><strong>Used Space:</strong></td><td>" + String(fs_info.usedBytes) + " bytes</td></tr>";
  html += "<tr><td><strong>Free Space:</strong></td><td>" + String(fs_info.totalBytes - fs_info.usedBytes) + " bytes</td></tr>";
  html += "<tr><td><strong>Usage:</strong></td><td>" + String((fs_info.usedBytes * 100) / fs_info.totalBytes) + "%</td></tr>";
  html += "</table>";
  html += "</div>";
  
  // Queue & Message Stats
  html += "<div class='section'>";
  html += "<h3>Statistics</h3>";
  html += "<table>";
  html += "<tr><td><strong>Messages in Queue:</strong></td><td>" + String(messageQueue.size()) + " / " + String(config.maxQueueSize) + "</td></tr>";
  html += "<tr><td><strong>Active Alarms:</strong></td><td>" + String(getActiveAlarmCount()) + " / " + String(alarms.size()) + "</td></tr>";
  html += "<tr><td><strong>Timer Status:</strong></td><td>" + String(currentTimer.active ? "Active" : "Inactive") + "</td></tr>";
  html += "<tr><td><strong>Stopwatch Status:</strong></td><td>" + String(currentStopwatch.running ? "Running" : "Stopped") + "</td></tr>";
  html += "<tr><td><strong>Display Mode:</strong></td><td>" + getDisplayModeText() + "</td></tr>";
  html += "<tr><td><strong>Current Time Source:</strong></td><td>" + getCurrentTimeSource() + "</td></tr>";
  html += "</table>";
  html += "</div>";
  
  // System Actions
  html += "<div class='section'>";
  html += "<h3>System Actions</h3>";
  html += "<div class='button-row'>";
  html += "<form method='POST' action='/system/restart' style='display:inline'>";
  html += "<button type='submit' class='btn btn-warning' onclick='return confirm(\"Restart the system?\")'>Restart System</button>";
  html += "</form>";
  html += "<form method='POST' action='/system/reset' style='display:inline'>";
  html += "<input type='hidden' name='confirm' value='yes'>";
  html += "<button type='submit' class='btn btn-danger' onclick='return confirm(\"FACTORY RESET: This will erase ALL settings and restart the device. Are you sure?\")'>Factory Reset</button>";
  html += "</form>";
  html += "</div>";
  html += "</div>";
  
  // External Links
  html += "<div class='section'>";
  html += "<h3>External Links</h3>";
  html += "<p><a href='/update' target='_blank' class='btn'>OTA Firmware Update</a></p>";
  html += "<p><strong>REST API Base URL:</strong> http://" + WiFi.softAPIP().toString() + "/api/</p>";
  html += "<p><strong>Documentation:</strong> Available endpoints include /time, /scroll, /queue, /alarm, /timer, /stopwatch</p>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  
  // Auto-refresh every 30 seconds
  html += "<script>setTimeout(function() { location.reload(); }, 30000);</script>";
  
  html += generatePageFooter();
  return html;
}

String generateDisplayPreviewPage() {
  String html = generatePageHeader("Display Layout Preview");
  
  html += "<div class='container'>";
  html += "<h1>Display Layout Preview</h1>";
  
  html += "<div class='section'>";
  html += "<h3>Current Configuration</h3>";
  html += "<p><strong>Panels:</strong> " + String(config.numPanels) + " (Total resolution: " + String(config.numPanels * 32) + "x16)</p>";
  html += "<p><strong>Time Format:</strong> " + String(config.use24Hour ? "24-hour" : "12-hour") + "</p>";
  html += "<p><strong>Show Seconds:</strong> " + String(config.showSeconds ? "Yes" : "No") + "</p>";
  html += "<p><strong>Show Date:</strong> " + String(config.showDate ? "Yes" : "No") + "</p>";
  html += "</div>";
  
  // Layout recommendations
  html += "<div class='section'>";
  html += "<h3>Layout Recommendations</h3>";
  
  html += "<h4>1 Panel (32x16):</h4>";
  html += "<ul>";
  html += "<li><strong>Clock Only:</strong> Large time display fills most of the panel</li>";
  html += "<li><strong>Clock + Messages:</strong> Time on top row, scrolling messages on bottom</li>";
  html += "<li><strong>Recommended:</strong> Use 24h format for more space, limit message length</li>";
  html += "</ul>";
  
  if (config.numPanels >= 2) {
    html += "<h4>2 Panels (64x16):</h4>";
    html += "<ul>";
    html += "<li><strong>Large Clock:</strong> Big digits spanning both panels</li>";
    html += "<li><strong>Clock + Date:</strong> Time and date side by side</li>";
    html += "<li><strong>Mixed Mode:</strong> Clock static, messages scroll in dedicated area</li>";
    html += "</ul>";
  }
  
  if (config.numPanels >= 3) {
    html += "<h4>3+ Panels (96x16+):</h4>";
    html += "<ul>";
    html += "<li><strong>Dedicated Areas:</strong> Clock panel + message panels</li>";
    html += "<li><strong>Rich Display:</strong> Time, date, day of week, and scrolling content</li>";
    html += "<li><strong>Multiple Messages:</strong> Can show multiple message streams</li>";
    html += "</ul>";
  }
  html += "</div>";
  
  // Visual mockup
  html += "<div class='section'>";
  html += "<h3>Visual Mockup</h3>";
  html += "<div class='display-mockup'>";
  
  // Generate a simple visual representation
  DateTime now = getCurrentTime();
  String timeStr = config.use24Hour ? 
                   String(now.hour()) + ":" + (now.minute() < 10 ? "0" : "") + String(now.minute()) :
                   String(now.hour() % 12 == 0 ? 12 : now.hour() % 12) + ":" + (now.minute() < 10 ? "0" : "") + String(now.minute()) + (now.hour() >= 12 ? "PM" : "AM");
  
  for (int panel = 0; panel < config.numPanels; panel++) {
    html += "<div class='panel-mockup'>";
    html += "<div class='panel-header'>Panel " + String(panel + 1) + "</div>";
    
    if (panel == 0) {
      // First panel always shows time
      html += "<div class='mockup-time'>" + timeStr + "</div>";
      if (config.numPanels == 1 && !messageQueue.empty()) {
        html += "<div class='mockup-scroll'>MSG " + messageQueue[0].text.substring(0, 20) + "...</div>";
      }
    } else if (panel == 1 && config.showDate) {
      // Second panel can show date
      html += "<div class='mockup-date'>" + now.timestamp(DateTime::TIMESTAMP_DATE) + "</div>";
    } else {
      // Additional panels for messages
      if (!messageQueue.empty()) {
        int msgIndex = (panel - 1) % messageQueue.size();
        html += "<div class='mockup-scroll'>MSG " + messageQueue[msgIndex].text.substring(0, 15) + "...</div>";
      } else {
        html += "<div class='mockup-empty'>Ready for messages</div>";
      }
    }
    
    html += "</div>";
  }
  html += "</div>";
  html += "</div>";
  
  // Display settings test
  html += "<div class='section'>";
  html += "<h3>Test Display Settings</h3>";
  html += "<form method='POST' action='/api/scroll'>";
  html += "<input type='hidden' name='source' value='preview'>";
  html += "<input type='hidden' name='priority' value='1'>";
  html += "<input type='hidden' name='iterations' value='2'>";
  html += "<input type='text' name='text' placeholder='Test message...' required>";
  html += "<button type='submit' class='btn btn-success'>Send Test Message</button>";
  html += "</form>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  
  // CSS for mockup - using basic CSS compatible with older browsers
  html += "<style>";
  html += ".display-mockup { text-align: center; margin: 20px 0; padding: 20px; background: #000; border-radius: 8px; }";
  html += ".panel-mockup { display: inline-block; width: 120px; height: 60px; background: #222; border: 2px solid #444; border-radius: 4px; margin: 5px; position: relative; vertical-align: top; }";
  html += ".panel-header { position: absolute; top: -20px; left: 0; right: 0; font-size: 10px; color: #666; }";
  html += ".mockup-time { color: #ff0000; font-family: monospace; font-weight: bold; font-size: 14px; margin-top: 15px; }";
  html += ".mockup-date { color: #ff6600; font-family: monospace; font-size: 10px; margin-top: 20px; }";
  html += ".mockup-scroll { color: #00ff00; font-size: 8px; margin-top: 20px; }";
  html += ".mockup-empty { color: #666; font-size: 8px; margin-top: 20px; }";
  html += "</style>";
  
  html += generatePageFooter();
  return html;
}

String generateWiFiPage() {
  String html = generatePageHeader("WiFi Configuration");
  
  html += "<div class='container'>";
  html += "<h1>WiFi Configuration</h1>";
  
  // Current status
  html += "<div class='section'>";
  html += "<h3>Current Status</h3>";
  if (WiFi.status() == WL_CONNECTED) {
    html += "<div class='status status-ok'>";
    html += "Connected to: <strong>" + WiFi.SSID() + "</strong><br>";
    html += "IP Address: " + WiFi.localIP().toString() + "<br>";
    html += "Signal Strength: " + String(WiFi.RSSI()) + " dBm";
    html += "</div>";
  } else {
    html += "<div class='status status-warn'>";
    html += "Not connected to any network<br>";
    html += "Running in hotspot mode only";
    html += "</div>";
  }
  html += "</div>";
  
  // Scan for networks
  html += "<div class='section'>";
  html += "<h3>Available Networks</h3>";
  html += "<button onclick='scanNetworks()' class='btn'>Scan for Networks</button>";
  html += "<div id='network-list'><p>Click 'Scan for Networks' to see available WiFi networks.</p></div>";
  html += "</div>";
  
  // Manual connection form
  html += "<div class='section'>";
  html += "<h3>Connect to Network</h3>";
  html += "<form method='POST' action='/wifi/connect'>";
  html += "<div class='form-row'>";
  html += "<label>Network Name (SSID):</label>";
  html += "<input type='text' name='ssid' placeholder='Enter WiFi name' required>";
  html += "</div>";
  html += "<div class='form-row'>";
  html += "<label>Password:</label>";
  html += "<input type='password' name='password' placeholder='Enter password'>";
  html += "</div>";
  html += "<button type='submit' class='btn btn-success'>Connect</button>";
  html += "</form>";
  html += "</div>";
  
  // Hotspot settings
  html += "<div class='section'>";
  html += "<h3>Hotspot Settings</h3>";
  html += "<table>";
  html += "<tr><td><strong>Hotspot SSID:</strong></td><td>" + ssid + "</td></tr>";
  html += "<tr><td><strong>Password:</strong></td><td>" + String(password) + "</td></tr>";
  html += "<tr><td><strong>IP Address:</strong></td><td>" + WiFi.softAPIP().toString() + "</td></tr>";
  html += "<tr><td><strong>Connected Devices:</strong></td><td>" + String(WiFi.softAPgetStationNum()) + "</td></tr>";
  html += "</table>";
  html += "<p><em>Note: The hotspot remains active even when connected to another network.</em></p>";
  html += "</div>";
  
  html += "<div class='navigation'>";
  html += "<a href='/' class='btn'>Back to Home</a>";
  html += "</div>";
  
  html += "</div>";
  
  // JavaScript for network scanning - simplified for Arduino IDE
  html += "<script>";
  html += "function scanNetworks() {";
  html += "  document.getElementById('network-list').innerHTML = '<p>Scanning...</p>';";
  html += "  var xhr = new XMLHttpRequest();";
  html += "  xhr.open('GET', '/wifi/scan', true);";
  html += "  xhr.onreadystatechange = function() {";
  html += "    if (xhr.readyState == 4 && xhr.status == 200) {";
  html += "      var data = JSON.parse(xhr.responseText);";
  html += "      var html = '<h4>Found Networks:</h4>';";
  html += "      if (data.networks && data.networks.length > 0) {";
  html += "        html += '<ul>';";
  html += "        for (var i = 0; i < data.networks.length; i++) {";
  html += "          var network = data.networks[i];";
  html += "          html += '<li><strong>' + network.ssid + '</strong> (' + network.rssi + ' dBm, ' + network.encryption + ') ';";
  html += "          html += '<button onclick=\"fillSSID(\\'' + network.ssid + '\\')\" class=\"btn btn-sm\">Select</button></li>';";
  html += "        }";
  html += "        html += '</ul>';";
  html += "      } else {";
  html += "        html += '<p>No networks found.</p>';";
  html += "      }";
  html += "      document.getElementById('network-list').innerHTML = html;";
  html += "    }";
  html += "  };";
  html += "  xhr.send();";
  html += "}";
  html += "function fillSSID(ssid) {";
  html += "  document.querySelector('input[name=\"ssid\"]').value = ssid;";
  html += "}";
  html += "</script>";
  
  html += generatePageFooter();
  return html;
}

*/
/////////////////////////////////////

// ============================================================================
// HELPER FUNCTIONS
// ============================================================================

String getRepeatDaysText(uint8_t days) {
  if (days == 0) return "One-time";
  if (days == 255) return "Daily";
  if (days == 62) return "Weekdays";
  if (days == 3) return "Weekends";
  
  String result = "";
  const char* dayNames[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
  for (int i = 0; i < 7; i++) {
    if (days & (1 << i)) {
      if (result.length() > 0) result += ",";
      result += dayNames[i];
    }
  }
  return result;
}

String getPriorityText(uint8_t priority) {
  switch (priority) {
    case 0: return "System";
    case 1: return "User";
    case 2: return "External";
    case 3: return "Info";
    default: return "Unknown";
  }
}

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

int getActiveAlarmCount() {
  int count = 0;
  for (const auto& alarm : alarms) {
    if (alarm.enabled) count++;
  }
  return count;
}

String getDisplayModeText() {
  switch (currentDisplayMode) {
    case 0: return "Clock";
    case 1: return "Messages";
    case 2: return "Timer";
    case 3: return "Stopwatch";
    default: return "Unknown";
  }
}

String getCurrentTimeSource() {
  if (ntpAvailable && WiFi.status() == WL_CONNECTED) {
    return "NTP (Internet)";
  } else if (rtcAvailable) {
    return "RTC DS3231";
  } else {
    return "ESP8266 Internal";
  }
}

DateTime parseDateTimeString(const String& timeStr) {
  // Parse datetime-local format: YYYY-MM-DDTHH:mm
  if (timeStr.length() < 16) return DateTime();
  
  int year = timeStr.substring(0, 4).toInt();
  int month = timeStr.substring(5, 7).toInt();
  int day = timeStr.substring(8, 10).toInt();
  int hour = timeStr.substring(11, 13).toInt();
  int minute = timeStr.substring(14, 16).toInt();
  
  return DateTime(year, month, day, hour, minute, 0);
}

// ============================================================================
// ADDITIONAL PERSISTENCE FUNCTIONS
// ============================================================================

void saveAlarmsToFile() {
  File file = LittleFS.open("/alarms.json", "w");
  if (!file) return;
  
  DynamicJsonDocument doc(2048);
  JsonArray alarmArray = doc.createNestedArray("alarms");
  
  for (const auto& alarm : alarms) {
    JsonObject alarmObj = alarmArray.createNestedObject();
    alarmObj["id"] = alarm.id;
    alarmObj["hour"] = alarm.hour;
    alarmObj["minute"] = alarm.minute;
    alarmObj["enabled"] = alarm.enabled;
    alarmObj["repeat_days"] = alarm.repeatDays;
    alarmObj["label"] = alarm.label;
    alarmObj["sound_pattern"] = alarm.soundPattern;
  }
  
  serializeJson(doc, file);
  file.close();
}

void loadAlarmsFromFile() {
  File file = LittleFS.open("/alarms.json", "r");
  if (!file) return;
  
  DynamicJsonDocument doc(2048);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  
  if (error) return;
  
  alarms.clear();
  JsonArray alarmArray = doc["alarms"];
  for (JsonObject alarmObj : alarmArray) {
    Alarm alarm;
    alarm.id = alarmObj["id"];
    alarm.hour = alarmObj["hour"];
    alarm.minute = alarmObj["minute"];
    alarm.enabled = alarmObj["enabled"];
    alarm.repeatDays = alarmObj["repeat_days"];
    alarm.label = alarmObj["label"].as<String>();
    alarm.soundPattern = alarmObj["sound_pattern"] | 0;
    alarm.snoozed = false;
    
    alarms.push_back(alarm);
  }
}

void saveWiFiCredentials(const String& ssid, const String& password) {
  File file = LittleFS.open("/wifi.json", "w");
  if (!file) return;
  
  DynamicJsonDocument doc(256);
  doc["ssid"] = ssid;
  doc["password"] = password;
  
  serializeJson(doc, file);
  file.close();
}

void loadWiFiCredentials() {
  File file = LittleFS.open("/wifi.json", "r");
  if (!file) return;
  
  DynamicJsonDocument doc(256);
  DeserializationError error = deserializeJson(doc, file);
  file.close();
  
  if (error) return;
  
  String savedSSID = doc["ssid"];
  String savedPassword = doc["password"];
  
  if (savedSSID.length() > 0) {
    WiFi.begin(savedSSID.c_str(), savedPassword.c_str());
  }
}

void saveIRMapping(const String& function, uint32_t code) {
  // Simple IR code mapping - in a full implementation, 
  // you'd want a more sophisticated mapping system
  File file = LittleFS.open("/ir_mappings.json", "w");
  if (!file) return;
  
  DynamicJsonDocument doc(512);
  doc[function] = String(code, HEX);
  
  serializeJson(doc, file);
  file.close();
}

// ============================================================================
// NETWORK SCANNING ENDPOINT
// ============================================================================

void setupWiFiScanEndpoint() {
  server.on("/wifi/scan", HTTP_GET, [](AsyncWebServerRequest *request) {
    int networksFound = WiFi.scanNetworks();
    
    DynamicJsonDocument doc(2048);
    JsonArray networks = doc.createNestedArray("networks");
    
    for (int i = 0; i < networksFound; i++) {
      JsonObject network = networks.createNestedObject();
      network["ssid"] = WiFi.SSID(i);
      network["rssi"] = WiFi.RSSI(i);
      network["encryption"] = getEncryptionType(WiFi.encryptionType(i));
    }
    
    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
  });
}

String getEncryptionType(uint8_t encType) {
  switch (encType) {
    case ENC_TYPE_WEP: return "WEP";
    case ENC_TYPE_TKIP: return "WPA";
    case ENC_TYPE_CCMP: return "WPA2";
    case ENC_TYPE_AUTO: return "WPA/WPA2";
    case ENC_TYPE_NONE: return "Open";
    default: return "Unknown";
  }
}

// ============================================================================
// ENHANCED SETUP FUNCTION ADDITIONS
// ============================================================================

void setupEnhancedFeatures() {
  // Load additional configuration files
  loadAlarmsFromFile();
  loadWiFiCredentials();
  
  // Setup additional web pages
  ////setupAdditionalWebPages();
  
  // Setup WiFi scanning
  setupWiFiScanEndpoint();
  
  // Initialize any additional hardware
  // (Add any specific initialization for your hardware here)
}
