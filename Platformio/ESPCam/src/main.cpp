#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <ESP32QRCodeReader.h>
#include <WebServer.h>

// Wi-Fi credentials
const char* ssid = "Silly Signal";
const char* password = "tharushatharusha";

// API endpoints
const char* forkUrl = "http://192.168.8.171:3000/api/fork";
const char* beltUrl = "http://192.168.8.171:3000/api/belt";
const char* boxAvailabilityUrl = "http://192.168.8.171:3000/api/box/available-slots";
const char* beltCountUrl = "http://192.168.8.171:3000/esp/belt-count";
const char* modeApiUrl = "http://192.168.8.171:3000/api/mode";
const char* boxesUrl = "http://192.168.8.171:3000/api/boxes";

#define LED_PIN 4  // Onboard LED

ESP32QRCodeReader reader(CAMERA_MODEL_AI_THINKER);

// Variables to store QR data temporarily
String qrName = "";
String qrAddress = "";
String qrStored = "";
String qrShip = "";
bool hasQRData = false;

String currentMode = "store"; // Default mode on startup
unsigned long lastModePollTime = 0;
const unsigned long modePollInterval = 2000;
unsigned long lastBeltPollTime = 0;
const unsigned long beltPollInterval = 2000; // 2 seconds

String lastSlotSent = "";
String retrievalSlotId = "";

int beltCount = 0;
int availableSlotCount = 0;

WebServer server(80); // create server on port 80


// Flash LED for visual feedback
void flashLED(int times, int duration = 100) {
  for (int i = 0; i < times; i++) {
    digitalWrite(LED_PIN, HIGH);
    delay(duration);
    digitalWrite(LED_PIN, LOW);
    delay(duration);
  }
}

// Fetch the lowest available slot from the server
int fetchLowestAvailableSlot() {
  HTTPClient http;
  http.begin(boxAvailabilityUrl);
  int httpCode = http.GET();

  if (httpCode == 200) {
    String response = http.getString();
    StaticJsonDocument<256> doc;
    DeserializationError err = deserializeJson(doc, response);
    if (!err) {
      JsonArray slots = doc["availableSlots"];
      if (slots.size() > 0) {
        int lowestSlot = slots[0]; // Assuming server sends sorted slots
        //Serial.println("✅ Lowest Slot: " + String(lowestSlot));
        http.end();
        return lowestSlot;
      } else {
        Serial.println("❌ No available slots received.");
      }
    } else {
      Serial.println("❌ JSON parse error while fetching slots.");
    }
  } else {
    Serial.println("❌ Failed to GET slots. HTTP code: " + String(httpCode));
  }
  http.end();
  return -1; // Signal failure or no slots
}

void fetchAvailableSlotCount() {
  HTTPClient http;
  http.begin(boxAvailabilityUrl);  // Example: http://yourserver/api/box/available-slots
  int httpCode = http.GET();

  if (httpCode == 200) {
    String response = http.getString();
    StaticJsonDocument<256> doc;
    DeserializationError err = deserializeJson(doc, response);

    if (!err) {
      JsonArray slots = doc["availableSlots"];
      availableSlotCount = slots.size();  // ✅ Store in global variable
      Serial.println("🔢 Available Slot Count: " + String(availableSlotCount));
    } else {
      Serial.println("❌ JSON parse error while fetching slot count.");
    }
  } else {
    Serial.println("❌ Failed to GET slots. HTTP code: " + String(httpCode));
  }

  http.end();
}


void handleSlotPost() {
  Serial1.println("📩 handleSlotPost called");  // ✅ Debug first
  if (server.hasArg("plain")) {
    StaticJsonDocument<200> doc;
    DeserializationError error = deserializeJson(doc, server.arg("plain"));

    if (!error) {
      String slotId = doc["slotId"];
      retrievalSlotId = slotId;
      Serial.println("📥 Received slotId from Web: " + slotId);

      // You can forward it to Arduino Mega or store it
      Serial1.println("slot:" + slotId);
      server.sendHeader("Access-Control-Allow-Origin", "*");
      server.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
      server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
      server.send(200, "application/json", "{\"status\":\"received\"}");

      return;
    }
  }
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
  server.send(400, "application/json", "{\"error\":\"Invalid JSON\"}");

}

void setup() {
  Serial.begin(9600);  // Communication with Arduino Mega
  delay(1000);
  flashLED(1, 1000);


  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Wi-Fi
  Serial1.printf("📡 Connecting to Wi-Fi...");
  WiFi.begin(ssid, password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\n✅ Wi-Fi connected!");
    flashLED(3,100);
    Serial.println("IP Address: " + WiFi.localIP().toString());
  } else {
    Serial.printf("\n❌ Failed to connect to Wi-Fi.");
  }

  // QR Reader
  reader.setup();
  reader.beginOnCore(1);
  Serial.println("📷 QRCode Reader ready.");

  Serial1.printf("📡 Pinging server...");

  WiFiClient testClient;
  if (testClient.connect("192.168.8.171", 3000)) {
    Serial1.println("✅ Server reachable on port 3000!");
    testClient.stop();
  } else {
    Serial.printf("❌ Server NOT reachable on port 3000.");
  }

    // Register /slot POST
  server.on("/slot", HTTP_POST, handleSlotPost);

    // Register /slot OPTIONS
  server.on("/slot", HTTP_OPTIONS, []() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "POST, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    server.send(204);  // No Content
  });

  // Register /slot GET (for browser check)
  server.on("/slot", HTTP_GET, []() {
    server.send(200, "text/plain", "Slot endpoint is alive!");
  });

  server.begin();
  Serial.println("🌐 Web server started to receive slotId");
}

// --- GET current belt count ---
int getBeltCount() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    Serial.println("Connecting to: " + String(beltUrl));
    http.begin(beltUrl);
    Serial.println("📥 Sending GET request to get belt count...");
    int httpCode = http.GET();
    if (httpCode == 200) {
      String payload = http.getString();
      Serial.println("📬 GET Response: " + payload);
      http.end();

      StaticJsonDocument<200> doc;
      DeserializationError error = deserializeJson(doc, payload);
      if (error) {
        Serial.println("❌ Failed to parse JSON: " + String(error.c_str()));
        return -1;
      }
      return doc["boxCount"];
    } else {
      Serial.println("❌ GET request failed. HTTP code: " + String(httpCode));
      http.end();
    }
  } else {
    Serial.println("❌ Wi-Fi not connected for GET");
  }
  return -1;
}

// --- POST new belt count ---
bool postBeltCount(int newCount) {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("🌐 Wi-Fi connected. Starting POST...");

    HTTPClient http;
    http.begin(beltUrl);
    http.addHeader("Content-Type", "application/json");

    String json = "{\"boxCount\":" + String(newCount) + "}";
    Serial.println("📤 POSTing JSON: " + json);

    int httpCode = http.POST(json);
    String response = http.getString();
    Serial.println("📨 HTTP code: " + String(httpCode));
    Serial.println("📬 Response: " + response);

    http.end();
    return httpCode == 200;
  } else {
    Serial.println("❌ Wi-Fi not connected during POST");
  }
  return false;
}

// --- Send stored QR data to server ---
void sendQRToServer() {
  if (!hasQRData) {
    Serial.println("❌ No QR data to send");
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("❌ Wi-Fi not connected, cannot send QR data");
    return;
  }

  int slot = fetchLowestAvailableSlot();
  if (slot == -1) {
    Serial.println("❌ Cannot send QR data - no valid slot found");
    return;
  }
  if(slot >= 0 && slot<= 12){
    Serial.println("slot:" + String(slot));
  }

  HTTPClient http;
  http.begin(forkUrl);
  http.addHeader("Content-Type", "application/json");

  String json = "{\"name\":\"" + qrName + "\"," +
              "\"address\":\"" + qrAddress + "\"," +
              "\"stored\":\"" + qrStored + "\"," +
              "\"ship\":\"" + qrShip + "\"," +
              "\"slot\":" + String(slot) + "," +
              "\"operation\":\"store\"," +
              "\"carrying\":true}";

  Serial.println("📤 Sending stored QR data to server...");
  Serial.println(json);
  Serial.flush();
  lastSlotSent = json;

  int httpCode = http.POST(json);
  String response = http.getString();

  Serial.println("📨 HTTP code: " + String(httpCode));
  Serial.println("📬 Response: " + response);
  http.end();

  if (httpCode == 200) {
    hasQRData = false;
    qrName = "";
    qrAddress = "";
    qrStored = "";
    qrShip = "";
    flashLED(3, 100);
    // Here send slot number to Arduino
    Serial1.println("slot:" + String(slot));

  } else {
    Serial.println("❌ Failed to send QR data");
  }
}

void LEDon(bool status) {
  if(status == true){
    digitalWrite(LED_PIN, HIGH);
  }
  else{
    digitalWrite(LED_PIN, LOW);
  }
}

void handleQrScan() {
  LEDon(true);
  Serial.println("Starting QR scan...");

  struct QRCodeData dummyData;
  while (reader.receiveQrCode(&dummyData, 100)) {
    Serial.println("Flushing old QR data...");
    delay(50);
  }

  struct QRCodeData qrCodeData;
  unsigned long startTime = millis();
  bool found = false;

  while (millis() - startTime < 5000) {
    if (reader.receiveQrCode(&qrCodeData, 100)) {
      if (qrCodeData.valid) {
        String payload = (const char*)qrCodeData.payload;
        payload.trim();
        Serial.println("Found QRCode: " + payload);
        Serial.println("QR:" + payload);
        Serial.flush();

        // Parse using '|' delimiter
        String parts[4];
        int partIndex = 0;
        int startIdx = 0;

        for (int i = 0; i < payload.length(); i++) {
          if (payload[i] == '|') {
            parts[partIndex++] = payload.substring(startIdx, i);
            startIdx = i + 1;
            if (partIndex >= 4) break;
          }
        }
        parts[partIndex] = payload.substring(startIdx); // last part

        if (partIndex != 3) {
          Serial.println("Invalid QR data format, skipping.");
          continue;
        }

        // Save QR data to global variables
        qrName = parts[0];
        qrAddress = parts[1];
        qrStored = parts[2];
        qrShip = parts[3];
        hasQRData = true;

        found = true;

        Serial.println("Extracted QR Data:");
        Serial.println("   Name: " + qrName);
        Serial.println("   Address: " + qrAddress);
        Serial.println("   Stored Date: " + qrStored);
        Serial.println("   Shipping Date: " + qrShip);
        Serial.flush();
        LEDon(false);
        break; // exit loop early
      } else {
        Serial.println("Received non-valid QR code data");
      }
    }
    delay(50); // prevent CPU hogging
  }

  if (!found) {
    Serial.println("QR scan timeout — no valid QR data found.");
    Serial.println("QR:NULL");
    Serial.flush();
    LEDon(false); // also turn off after timeout
  }
}

void handleConfirmBoxStore() {
 if (WiFi.status() != WL_CONNECTED) {
  Serial.println("❌ Wi-Fi not connected. Cannot store box.");
  return;
 }

 HTTPClient http;
 http.begin("http://192.168.8.171:3000/api/fork");
 int httpCode = http.GET();

 if (httpCode == 200) {
  String payload = http.getString();
  http.end();

  // Parse the Fork data
  DynamicJsonDocument doc(1024);
  deserializeJson(doc, payload);
  
  // Check for deserialization error
  if (doc.isNull()) {
   Serial.println("❌ Failed to parse JSON from /api/fork");
   return;
  }

  String name = doc["name"];
  String address = doc["address"];
  String stored = doc["stored"];
  String ship = doc["ship"];
  
  Serial.println("✅ Got fork data: " + name + ", " + address + ", " + stored + ", " + ship);

  // Prepare new box data
  DynamicJsonDocument boxDoc(1024);
  boxDoc["name"] = name;
  boxDoc["address"] = address;
  boxDoc["stored"] = stored;
  boxDoc["ship"] = ship;

  String boxJson;
  serializeJson(boxDoc, boxJson);

  HTTPClient postHttp;
  postHttp.begin(boxesUrl); // Send to Boxes collection
  postHttp.addHeader("Content-Type", "application/json");

  int postCode = postHttp.POST(boxJson);
  String postResponse = postHttp.getString();

  Serial.println("--- BOX POST DEBUG INFO ---");
  Serial.println("URL: " + String(boxesUrl));
  Serial.println("Payload: " + boxJson);
  Serial.println("HTTP Code: " + String(postCode));
  if (postCode != 200) {
   Serial.println("Response Body: " + postResponse);
  }
  Serial.println("---------------------------");
  
  postHttp.end();

  if (postCode == 200 || postCode == 201) {
    Serial.println("✅ Box data sent to Boxes collection");

    // Clear QR data to allow next scan
    hasQRData = false;
    qrName = "";
    qrAddress = "";
    qrStored = "";
    qrShip = "";
  } 
  else {
    Serial.print("❌ Box POST failed. Code: ");
    Serial.println(postCode);
  }
 }
 else {
  Serial.print("❌ Failed to get fork data. Code: ");
  Serial.println(httpCode);
  http.end();
 }
}

void handleDeleteForkBox() {
  Serial.println("🗑️ Attempting to delete fork box...");

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("❌ Wi-Fi not connected.");
    return;
  }

  HTTPClient http;
  http.begin("http://192.168.8.171:3000/esp/delete-fork-box");
  http.addHeader("Content-Type", "application/json");  // not strictly needed unless body is sent

  int httpCode = http.sendRequest("DELETE", "");


  Serial.println("--- DELETE FORK BOX DEBUG INFO ---");
  Serial.print("HTTP Code: ");
  Serial.println(httpCode);

  if (httpCode > 0) {
    String response = http.getString();
    Serial.println("Response: " + response);

    if (httpCode == 200) {
      Serial.println("✅ Fork box deleted and fork cleared successfully.");
    } else {
      Serial.println("⚠️ Server responded with error.");
    }
  } else {
    Serial.print("❌ HTTP request failed. Error: ");
    Serial.println(http.errorToString(httpCode));
  }

  Serial.println("---------------------------------");

  http.end();
}

// Example handler for mode change (customize as needed)
void onModeChanged(const String &mode) {
  Serial.print("MODE:" + mode);  // A prefix to identify mode messages
  if (mode == "store") {
    // Add your store mode logic here
  } else if (mode == "retrieve") {
    // Add your retrieve mode logic here
  } 
}

// New function to poll mode from server
void pollModeFromServer() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(modeApiUrl);
    int httpResponseCode = http.GET();
    if (httpResponseCode == 200) {
      String payload = http.getString();

      DynamicJsonDocument doc(256);
      DeserializationError error = deserializeJson(doc, payload);
      if (!error) {
        String newMode = doc["mode"].as<String>();
        if (newMode != currentMode) {
          Serial.printf("⚙️ Mode changed from %s to %s\n", currentMode.c_str(), newMode.c_str());
          currentMode = newMode;

          // ✅ Call mode change handler
          onModeChanged(currentMode); // <- ADD THIS LINE
        }
      } else {
        Serial.println("❌ JSON parse error");
      }
    } else {
      Serial.printf("❌ Failed to GET mode, HTTP code: %d\n", httpResponseCode);
    }
    http.end();
  } else {
    Serial.println("❌ WiFi not connected");
  }
}

void pollBeltCountFromServer() {
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  http.begin(beltCountUrl);

  int httpCode = http.GET();

  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();

    StaticJsonDocument<128> doc;
    DeserializationError error = deserializeJson(doc, payload);

    if (!error && doc.containsKey("count")) {
      int newCount = doc["count"].as<int>();

      if (newCount != beltCount) {
        beltCount = newCount;
        Serial.println("🔄 Updated belt count: " + String(beltCount));
      }
    } else {
      Serial.println("❌ JSON parse failed or 'count' not found");
    }

  } else {
    Serial.println("❌ Failed to poll belt count. HTTP code: " + String(httpCode));
  }

  http.end();
}

String fetchForkFromBackend() {
  HTTPClient http;
  String result = "";

  http.begin(forkUrl);
  int httpCode = http.GET();

  if (httpCode == 200) {
    result = http.getString(); // raw JSON string from backend
    Serial.println("✅ Fork data fetched: " + result);
  } 
  else {
    Serial.printf("❌ HTTP GET failed, code: %d\n", httpCode);
  }

  http.end();
  return result;
}

void handleClearFork() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("❌ Wi-Fi not connected. Cannot clear fork.");
    return;
  }

  HTTPClient http;
  http.begin("http://192.168.8.171:3000/api/fork/drop");
  int httpCode = http.POST("");
  String response = http.getString();

  Serial.println("--- CLEAR FORK DEBUG INFO ---");
  Serial.println("HTTP Code: " + String(httpCode));
  Serial.println("Response Body: " + response);
  Serial.println("-----------------------------");

  if (httpCode == 200) {
    Serial.println("✅ Fork cleared successfully");
  } else {
    Serial.println("❌ Failed to clear fork");
  }

  http.end();
}

void fetchBoxAndSendToFork(int slotId) {
  HTTPClient http;
  String url = "http://192.168.8.171:3000/api/boxes/slot/" + String(slotId);
  Serial.println("🔍 Fetching box from slot: " + String(slotId));

  http.begin(url);
  int httpCode = http.GET();

  if (httpCode == 200) {
    String payload = http.getString();
    Serial.println("📦 Box Data: " + payload);

    // Parse JSON
    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, payload);
    if (error) {
      Serial.println("❌ JSON parse error");
      http.end();
    }

    String name = doc["name"] | "";
    String address = doc["address"] | "";
    String stored = doc["stored"] | "";
    String ship = doc["ship"] | "";
    int slotIndex = doc["slotIndex"] | -1;

    http.end();

    // Now POST to /api/fork
    HTTPClient httpPost;
    httpPost.begin(forkUrl);
    httpPost.addHeader("Content-Type", "application/json");

    StaticJsonDocument<512> postDoc;
    postDoc["name"] = name;
    postDoc["address"] = address;
    postDoc["stored"] = stored;
    postDoc["ship"] = ship;
    postDoc["slot"] = slotIndex;
    postDoc["carrying"] = true;
    postDoc["operation"] = "retrieve";

    String jsonString;
    serializeJson(postDoc, jsonString);

    int postCode = httpPost.POST(jsonString);
    if (postCode > 0) {
      Serial.printf("✅ Fork update response: %d\n", postCode);
      String resp = httpPost.getString();
      Serial.println(resp);
      httpPost.end();
    } else {
      Serial.printf("❌ POST error: %d\n", postCode);
    }
    httpPost.end();
  } else {
    Serial.printf("❌ Failed to fetch box: %d\n", httpCode);
  }
  http.end();
}

void sendForkModelToArduino() {
    // Fetch fork data from backend
    String forkData = fetchForkFromBackend();

    // Parse JSON safely
    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, forkData);
    if (error) {
        Serial.println("❌ Failed to parse fork JSON, sending empty defaults");
        // Send default/fallback string to Arduino
        Serial1.println("[FORK_MODEL]|0|-1|null|null|null|null|null");
        return;
    }

    // Extract fields with default values
    bool carrying = doc["carrying"] | false;
    int slot      = doc["slot"] | -1;
    const char* operation = doc["operation"] | "null";
    const char* name      = doc["name"]      | "null";
    const char* address   = doc["address"]   | "null";
    const char* stored    = doc["stored"]    | "null";
    const char* ship      = doc["ship"]      | "null";

    // Build a single string separated by |
    String message = "[FORK_MODEL]|";
    message += carrying ? "1" : "0";
    message += "|";
    message += slot;
    message += "|";
    message += operation;
    message += "|";
    message += name;
    message += "|";
    message += address;
    message += "|";
    message += stored;
    message += "|";
    message += ship;

    // Send to Arduino
    Serial.println(message);
}

void loop() {
  server.handleClient(); // check for incoming web requests

  // Poll server for mode every 2 seconds (non-blocking)
  unsigned long now = millis();
  if (now - lastModePollTime >= modePollInterval) {
    lastModePollTime = now;
    pollModeFromServer();
  }

  if (now - lastBeltPollTime >= beltPollInterval) {
  lastBeltPollTime = now;
  pollBeltCountFromServer();
}

  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();

    const String prefix = "RETRIEVE_SLOT_ID:";

    if (cmd.startsWith(prefix)) {
      flashLED(1,1000);
      String numStr = cmd.substring(prefix.length());
      numStr.trim();
      int slotId = numStr.toInt();
      if (slotId >= 0) {
        Serial.printf("📥 Received slotId: %d\n", slotId);
        fetchBoxAndSendToFork(slotId);
      }
    } else {
      Serial.println("⚠️ Unknown command: " + cmd);
    }

    int lowestSlot = fetchLowestAvailableSlot();

    if (cmd == "CLEAR_FORK") {
      Serial.println("🔔 Fork Cleared");
      handleDeleteForkBox();
      handleClearFork();
    }

    else if (cmd == "GetBeltCount") {
      int count = getBeltCount();
      Serial.println("BELT_COUNT:" + String(count));
    } 
    else if (cmd == "CONFIRM_FORK_STORE") {
      Serial.println("🔔 CONFIRM_STORE command received");
      sendQRToServer();
    }
    else if (cmd == "CONFIRM_FORK_STORE_FOR_RETRIEVE") {
      Serial.println("🔔 CONFIRM_FORK_STORE_FOR_RETRIEVE command received");
    }

    else if (cmd == "INC_BELT") {
      Serial.println("🔄 INC_BELT command received");
      int currentCount = getBeltCount();
      if (currentCount != -1) {
        int newCount = currentCount + 1;
        if (postBeltCount(newCount)) {
          Serial.println("✅ Belt Count updated to " + String(newCount));
        } else {
          Serial.println("❌ Failed to POST new belt count");
        }
      }
    }
    else if (cmd == "DEC_BELT") {
      Serial.println("🔄 DEC_BELT command received");
      int currentCount = getBeltCount();
      if (currentCount > 0) {
        int newCount = currentCount - 1;
        if (postBeltCount(newCount)) {
          Serial.println("✅ Belt Count updated to " + String(newCount));
        } else {
          Serial.println("❌ Failed to POST new belt count");
        }
      } else {
        Serial.println("⚠️ Belt count already 0. Not decrementing.");
      }
    }

    else if (cmd == "GET_FORK_SLOT") {
      Serial1.println("slot:" + lowestSlot);
    }
    else if (cmd == "SCAN_QR") {
      if (!hasQRData) {
        handleQrScan();
      } else {
        //Serial.println("📛 Skipping scan - QR data already exists.");
      }
    }
    else if (cmd == "READY_FOR_RETRIEVE") {
      if (retrievalSlotId.length() > 0) {
        Serial.println("Retrieve Slot:" + retrievalSlotId);
        Serial1.println("Retrieve Slot:" + retrievalSlotId);
        retrievalSlotId = "";
      } else {
        // Don’t send anything if no slot is ready
        Serial.println("❌ No slot to send");
      }
    }
    else if (cmd == "SCAN_QR") {
      // Force clear cached data so it always rescans
      hasQRData = false;
      qrName = "";
      qrAddress = "";
      qrStored = "";
      qrShip = "";

      handleQrScan(); // Always rescan
    }
    else if (cmd == "CONFIRM_BOX_STORE") {
      handleConfirmBoxStore();
    }
    else if (cmd == "REQUEST_MODE") {
      Serial.println("MODE:" + currentMode);
    }
    else if (cmd == "GET_BELT_COUNT") {
      Serial.println("BELT_COUNT:" + String(beltCount));
    }
    else if (cmd == "GET_SLOT_COUNT") {
      fetchAvailableSlotCount();
      Serial.println("SLOT_COUNT:" + String(availableSlotCount));
    }
    else if (cmd == "GET_FORK_MODEL") {
      sendForkModelToArduino();
    }
  }
}