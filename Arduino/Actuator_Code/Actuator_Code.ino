#include <AccelStepper.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <ArduinoJson.h>

LiquidCrystal_I2C lcd(0x27, 16, 2); // (address, columns, rows)

// Motor driver pins for homing and picking
#define X_STEP 2
#define X_DIR 5
#define Y_STEP 3
#define Y_DIR 6
#define Z_STEP 4
#define Z_DIR 7
#define EN_PIN 8

// Limit switches
#define X_LIMIT 9
#define Y_LIMIT 10
#define Z_LIMIT 11

// Belt stepper pins
#define BELT_STEP_PIN 53
#define BELT_DIR_PIN 51

#define MS1 22
#define MS2 25
#define MS3 23

// Ultrasonic Sensor A (Box Counter)
#define TRIG_A 47
#define ECHO_A 49

// Ultrasonic Sensor B (Motor Stopper)
#define TRIG_B 45
#define ECHO_B 43

// Homing steppers
AccelStepper stepperX(AccelStepper::DRIVER, X_STEP, X_DIR);
AccelStepper stepperY(AccelStepper::DRIVER, Y_STEP, Y_DIR);
AccelStepper stepperZ(AccelStepper::DRIVER, Z_STEP, Z_DIR);

// Belt stepper
AccelStepper beltStepper(AccelStepper::DRIVER, BELT_STEP_PIN, BELT_DIR_PIN);

// Homing speed
const int HOME_SPEED = 1500;
bool beltStopped = false;

bool xHomed = false;
bool yHomed = false;
bool zHomed = false;
bool homingCompleted = false;

bool readyForNextBox = false;
String systemMode = "store";
bool firstForkCheck = true;

struct Slot {
  long x;
  long z;
};

Slot slots[13] = {
  {21.3 * 400 , 0},      
  {21.3 * 400, (8.5 * 400)},  
  {21.3 * 400, (8.5 * 400) + (8.0 * 400)}, 
  {21.3 * 400, (8.5 * 400) + (8.0 * 400) + (7.2 * 400)},
  {(21.3 * 400) + (17.3 * 400), 0},  
  {(21.3 * 400) + (17.3 * 400), (8.5 * 400)},  
  {(21.3 * 400) + (17.3 * 400), (8.5 * 400) + (8.0 * 400)},  
  {(21.3 * 400) + (17.3 * 400), (8.5 * 400) + (8.0 * 25) + (7.2 * 400)},  
  {(21.3 * 400) + (17.3 * 400) + (18.2 * 400), 0},  
  {(21.3 * 400) + (17.3 * 400) + (18.2 * 400), (8.5 * 400)},  
  {(21.3 * 400) + (17.3 * 400) + (18.2 * 400), (8.5 * 400) + (8.0 * 400)}, 
  {(21.3 * 400) + (17.3 * 400) + (18.2 * 400), (8.5 * 400) + (8.0 * 400) + (7.2 * 400)},
  {(21.3 * 400) + (17.3 * 400) + (18.2 * 400) + (18.2 * 400), 0}
};

bool carrying = false;
int slotIndex = -1;
String operation = "";

float beltSpeed = 10000;
const int stopDistanceCM = 4;
bool boxInFront = false;
int beltCount = 0;
int availableRackCount = 12;

int requestBeltCountFromESP() {
  Serial1.println("GetBeltCount");

  const unsigned long timeout = 2000;
  unsigned long startTime = millis();

  while (millis() - startTime < timeout) {
    if (Serial1.available()) {
      String response = Serial1.readStringUntil('\n');
      response.trim();

      if (response.startsWith("BELT_COUNT:")) {
        int count = response.substring(11).toInt();
        Serial.println("✅ Belt Count received: " + String(count));
        return count;
      }
    }
  }

  Serial.println("❌ Belt Count request timed out.");
  return -1;
}

int requestAvailableRackCountFromESP() {
  Serial1.println("GET_SLOT_COUNT");  // Ask ESP32 for slot count

  const unsigned long timeout = 2000;
  unsigned long startTime = millis();

  while (millis() - startTime < timeout) {
    if (Serial1.available()) {
      String response = Serial1.readStringUntil('\n');
      response.trim();

      if (response.startsWith("SLOT_COUNT:")) {
        int count = response.substring(11).toInt(); // Extract number
        Serial.println("✅ Slot count received: " + String(count));
        return count;
      }
    }
  }

  Serial.println("❌ Timeout waiting for slot count");
  return -1; // Indicate failure
}

void requestModeFromESPBlocking() {
    Serial1.println("REQUEST_MODE");  // Send request
    unsigned long startTime = millis();
    const unsigned long timeout = 10000; // 10 seconds timeout just in case
    String response;

    while (true) {
        // Check if data is available
        while (Serial1.available()) {
            char c = Serial1.read();
            if (c == '\n') {
                response.trim();
                if (response.startsWith("MODE:")) {
                    systemMode = response.substring(5);
                    systemMode.trim();
                    updateLCD();
                    Serial.println("✅ Mode received at setup: " + systemMode);
                    return; // Exit function
                }
                response = ""; // Reset buffer for next line
            } else {
                response += c;
            }
        }

        // Optional: timeout to avoid infinite loop if ESP32 never responds
        if (millis() - startTime > timeout) {
            Serial.println("❌ Timeout waiting for mode during setup");
            return;
        }
    }
}


unsigned long modeRequestStart = 0;
bool waitingForMode = false;

void requestModeFromESP() {
    // Start the request only if not already waiting
    if (!waitingForMode) {
        Serial1.println("REQUEST_MODE");
        modeRequestStart = millis();
        waitingForMode = true;
    }

    // Check if any data is available
    while (Serial1.available()) {
        String response = Serial1.readStringUntil('\n');
        response.trim();
        if (response.startsWith("MODE:")) {
            systemMode = response.substring(5);
            systemMode.trim();
            updateLCD();
            waitingForMode = false; // mode received
            Serial.println("✅ Mode updated: " + systemMode);
        }
    }

    // Timeout handling
    if (waitingForMode && millis() - modeRequestStart > 4000) {
        Serial.println("❌ Mode request timed out. Keeping previous mode: " + systemMode);
        waitingForMode = false;
    }
}

// Function to request fork model and process it
void checkForkModel() {
    // This blocks until the ESP32 sends valid fork data
    requestForkModel();

    Serial.println("---- Fork Model ----");
    Serial.print("📦 Carrying: "); Serial.println(carrying ? "true" : "false");
    Serial.print("📍 Slot Index: "); Serial.println(slotIndex);
    Serial.print("⚙️ Operation: "); Serial.println(operation);
    Serial.println("--------------------");

    // Act based on fork data
    if (carrying) {
        if (operation == "store") {
            Serial.println("➡️ Store request detected");
            store(slots[slotIndex].x, slots[slotIndex].z); // Adjust if you pass coordinates
        } else if (operation == "retrieve") {
            Serial.println("⬅️ Retrieve request detected");
            retrieve(slotIndex);
        } else {
            Serial.println("⚠️ Unknown operation");
        }
    } else {
        Serial.println("🛑 Fork is empty, nothing to do");
    }
}



String requestForkModel() {
    Serial1.println("GET_FORK_MODEL"); // Request fork data from ESP32

    while (true) { // Block until valid data is received
        if (Serial1.available()) {
            String incoming = Serial1.readStringUntil('\n');
            incoming.trim();
            if (incoming.length() == 0) continue;

            // Check for fork model prefix
            if (incoming.startsWith("[FORK_MODEL]|")) {
                // Remove prefix
                incoming = incoming.substring(strlen("[FORK_MODEL]|"));

                // Split the string by '|'
                int index = 0;
                int from = 0;
                int to = incoming.indexOf('|');

                while (to >= 0 && index < 3) { // Only first three fields
                    String token = incoming.substring(from, to);
                    switch (index) {
                        case 0: carrying = (token == "1"); break;
                        case 1: slotIndex = token.toInt(); break;
                        case 2: operation = token; break;
                    }
                    index++;
                    from = to + 1;
                    to = incoming.indexOf('|', from);
                }

                // Last field (operation) if not already set
                if (index == 2 && from < incoming.length()) {
                    operation = incoming.substring(from);
                }

                // Print debug info
                Serial.println("---- Fork Model ----");
                Serial.print("📦 Carrying: "); Serial.println(carrying ? "true" : "false");
                Serial.print("📍 Slot Index: "); Serial.println(slotIndex);
                Serial.print("⚙️ Operation: "); Serial.println(operation);
                Serial.println("--------------------");

                return incoming; // Raw string if needed
            }

            // Unexpected message
            Serial.println("⚠️ Unexpected message: " + incoming);
        }
    }
}

void returnToOrigin() {
  stepperX.moveTo(0);
  stepperY.moveTo(0);
  stepperZ.moveTo(0);
  while (stepperX.distanceToGo() != 0 || stepperY.distanceToGo() != 0 || stepperZ.distanceToGo() != 0) {
    stepperX.run();
    stepperY.run();
    stepperZ.run();
  }
  Serial.println("✅ Returned to Origin");
}

void updateLCD() {
  lcd.clear();
  lcd.setCursor(0, 0);

  // Belt status
  if (beltCount >= 6) {
    lcd.print("Belt:FULL");
  } else if (beltCount >= 0) {
    lcd.print("Belt:" + String(beltCount));
  } else {
    lcd.print("Belt:0");
  }

  lcd.print("  "); // spacing between belt and rack

  // Rack status
  if (availableRackCount <= 0) {
    lcd.print("Rack:FULL");
  } else {
    lcd.print("Rack:" + String(12 - availableRackCount));
  }

  // Second row - Mode
  lcd.setCursor(0, 1);
  lcd.print("Mode: ");
  lcd.print(systemMode);
}

int askForRetrievalSlot() {
  Serial1.println("READY_FOR_RETRIEVE"); // Ask ESP32 for slot
  const unsigned long timeout = 2000;
  unsigned long startTime = millis();

  while (millis() - startTime < timeout) {
    if (Serial1.available()) {
      String incoming = Serial1.readStringUntil('\n');
      incoming.trim();

      if (incoming.length() == 0) continue;

      // ✅ Handle valid slot message
      if (incoming.startsWith("Retrieve Slot:")) {
        String slotStr = incoming.substring(14);
        slotStr.trim();

        // Clean digits from the string
        String cleaned = "";
        for (int i = 0; i < slotStr.length(); i++) {
          if (isDigit(slotStr[i])) {
            cleaned += slotStr[i];
          }
        }

        int slotIndex = cleaned.toInt();

        if (slotIndex >= 0 && slotIndex <= 12) {
          Serial.print("✅ Parsed slot index: ");
          Serial.println(slotIndex);
          return slotIndex;
        } else {
          Serial.println("⚠️ Invalid slot number received.");
          return -1;
        }
      }

      // ❌ Handle "no slot" message
      if (incoming.startsWith("❌ No slot to send")) {
        return -1;
      }
    }
  }

  Serial.println("❌ Retrieval slot request timed out.");
  return -1;
}

void store(long x_target, long z_target) {
  // 1. Move X and Z to box location (same as store)
  stepperX.moveTo(x_target);
  stepperZ.moveTo(z_target + 50 * 16);
  while (stepperX.distanceToGo() != 0 || stepperZ.distanceToGo() != 0) {
    stepperX.run();
    stepperZ.run();
  }

  delay(300);

  // 2. Move Y forward to grab the box (e.g., 10cm or ~350 steps)
  stepperY.moveTo(350 * 16);
  while (stepperY.distanceToGo() != 0) stepperY.run();

  stepperZ.move(-50 * 16); // Move 50 steps upward from current position
  while (stepperZ.distanceToGo() != 0) {
    stepperZ.run();
  }

  stepperY.moveTo(0);
  while (stepperY.distanceToGo() != 0){
    stepperY.run();
  }

  Serial1.println("CONFIRM_BOX_STORE");
  Serial.println("✅ Storing complete.");
  availableRackCount = requestAvailableRackCountFromESP();
  updateLCD();

  returnToOrigin();

  delay(300);

  requestModeFromESP();
  if(systemMode == "retrieve"){
    int retrieveSlot = askForRetrievalSlot();
    if (retrieveSlot >= 0 && retrieveSlot <= 12) {
      Serial.print("📦 Retrieved valid slot from ESP32: ");
      Serial.println(retrieveSlot);
      retrieve(retrieveSlot);
    }
    else {
      Serial.println("⏳ No retrieval slot received.");
      beltStepper.setSpeed(beltSpeed);
    }
  }
}

void retrieve(int slot) {
  if (slot < 0 || slot >= 13) {
    Serial.println("❌ Invalid slot index for retrieval.");
    return;
  }

  long x_target = slots[slot].x;
  long z_target = slots[slot].z;

  Serial.print("🎯 Retrieving from Slot ");
  Serial.print(slot);
  Serial.print(" at X=");
  Serial.print(x_target);
  Serial.print(", Z=");
  Serial.println(z_target);

  // 1. Move X and Z to box location (same as store)
  stepperX.moveTo(x_target);
  stepperZ.moveTo(z_target);
  while (stepperX.distanceToGo() != 0 || stepperZ.distanceToGo() != 0) {
    stepperX.run();
    stepperZ.run();
  }

  delay(300);

  // 2. Move Y forward to grab the box (e.g., 10cm or ~350 steps)
  stepperY.moveTo(350 * 16);
  while (stepperY.distanceToGo() != 0) stepperY.run();

  stepperZ.move(50 * 16); // Move 50 steps upward from current position
  while (stepperZ.distanceToGo() != 0) {
    stepperZ.run();
  }

  Serial1.println("RETRIEVE_SLOT_ID:" + String(slot));
  Serial.print("Retrieve command slot : " + String(slot));

  stepperY.moveTo(0);
  while (stepperY.distanceToGo() != 0) stepperY.run();

  stepperX.moveTo(slots[12].x);
  stepperZ.moveTo(slots[12].z + 50 * 16);
  while (stepperX.distanceToGo() != 0 || stepperZ.distanceToGo() != 0) {
    stepperX.run();
    stepperZ.run();
  }
  
  stepperY.moveTo(350 * 16);
  while (stepperY.distanceToGo() != 0) stepperY.run();

  stepperZ.move(-50 * 16);
  while (stepperZ.distanceToGo() != 0) {
    stepperZ.run();
  }

  Serial1.println("CLEAR_FORK");
  Serial.println("CLEAR_FORK Command sent");

  stepperY.moveTo(0);
  while (stepperY.distanceToGo() != 0) stepperY.run();

  delay(300);

  Serial.println("✅ Retrieval complete.");
  availableRackCount = requestAvailableRackCountFromESP();
  String prevMode = systemMode;
  requestModeFromESPBlocking();
  returnToOrigin();
  updateLCD();
}

// ---- HOMING ----
void handleHoming() {
  // Start moving towards home if not already moving
  if (!xHomed && stepperX.distanceToGo() == 0) {
    Serial.println("Moving X");
    stepperX.moveTo(-100000); // Simulate infinite move in negative direction
    stepperX.setMaxSpeed(HOME_SPEED);
    stepperX.setAcceleration(1200); // Or adjust as needed
  }

  if (!yHomed && stepperY.distanceToGo() == 0) {
    Serial.println("Moving Y");
    stepperY.moveTo(-100000);
    stepperY.setMaxSpeed(HOME_SPEED);
    stepperY.setAcceleration(1200);
  }

  if (!zHomed && stepperZ.distanceToGo() == 0) {
    Serial.println("Moving Z");
    stepperZ.moveTo(-100000);
    stepperZ.setMaxSpeed(HOME_SPEED);
    stepperZ.setAcceleration(1200);
  }

  // Stop when limit switches are hit
  if (!xHomed && digitalRead(X_LIMIT) == LOW) {
    stepperX.stop();
    stepperX.setCurrentPosition(0);
    xHomed = true;
    Serial.println("✅ X homed");
  }

  if (!yHomed && digitalRead(Y_LIMIT) == LOW) {
    stepperY.stop();
    stepperY.setCurrentPosition(0);
    yHomed = true;
    Serial.println("✅ Y homed");
  }

  if (!zHomed && digitalRead(Z_LIMIT) == LOW) {
    stepperZ.stop();
    stepperZ.setCurrentPosition(0);
    zHomed = true;
    Serial.println("✅ Z homed");
  }

  // Keep running each axis
  if (!xHomed) stepperX.run();
  if (!yHomed) stepperY.run();
  if (!zHomed) stepperZ.run();

  // Check if homing is done
  if (xHomed && yHomed && zHomed && !homingCompleted) {
    homingCompleted = true;
    Serial.println("🎯 Homing complete. Belt motor enabled.");
    requestModeFromESP();
  }
}

unsigned long lastBoxCheckTime = 0;
const unsigned long boxCheckInterval = 1000;

unsigned long lastStepTime = 0;
const unsigned long stepInterval = 400; // microseconds delay equivalent

void handleBeltMotor() {
    long stopDistance = getDistanceCM(TRIG_B, ECHO_B);

    if (stopDistance > 0 && stopDistance < stopDistanceCM && !beltStopped) {
        beltStopped = true;
        Serial.println("🛑 Obstacle detected! Belt stopped.");
        pickUpBox();
        return;
    }

    if (systemMode == "retrieve"){
        beltStopped = true;
        Serial.print("beltStopped = true");
        int retrieveSlot = askForRetrievalSlot();
        if (retrieveSlot >= 0 && retrieveSlot <= 12) {
            Serial.print("📦 Retrieved valid slot: ");
            Serial.println(retrieveSlot);
            retrieve(retrieveSlot);
            return;
        } else {
            Serial.println("⏳ No retrieval slot received.");
        }
    }

    // Stepper rotation without blocking
    if(beltCount < 6 && availableRackCount > 0){
      if (!beltStopped && micros() - lastStepTime >= stepInterval) {
        lastStepTime = micros();
        digitalWrite(BELT_STEP_PIN, HIGH);
        delayMicroseconds(200);
        digitalWrite(BELT_STEP_PIN, LOW);
      }
    }
}

unsigned long lastBoxDetectedTime = 0;
const unsigned long boxCooldown = 2000;

void handleBoxCounting() {
  static unsigned long lastCheckTime = 0;
  const unsigned long checkInterval = 100;

  if (millis() - lastCheckTime < checkInterval) return;
  lastCheckTime = millis();

  long boxDistance = getDistanceCM(TRIG_A, ECHO_A);

  if (boxDistance > 0 && boxDistance <= 8) {
    if (readyForNextBox) {
      readyForNextBox = false;  // Only trigger once until box exits
      lastBoxDetectedTime = millis();

      Serial.println("📦 Box detected!");
      Serial1.println("INC_BELT");
      beltCount = requestBeltCountFromESP();
      updateLCD();
    }
  }
  else if (boxDistance >= 10) {
    if (!readyForNextBox) {
      Serial.println("📭 Box moved away, ready for next");
    }
    readyForNextBox = true;
  }
}

void pickUpBox() {
  Serial.println("🔄 Starting QR scan...");

  String qrResult = "";
  while (true) {
    Serial1.println("SCAN_QR");  // Request scan
    Serial.println("📷 Sent SCAN_QR to ESP32");

    unsigned long startTime = millis();
    while (millis() - startTime < 6000) {
      if (Serial1.available()) {
        qrResult = Serial1.readStringUntil('\n');
        qrResult.trim();
        Serial.println("📥 From ESP32: " + qrResult);

        if (qrResult.startsWith("QR:")) {
          String qrData = qrResult.substring(3);  // Remove "QR:"
          if (qrData != "NULL") {
            Serial.println("✅ QR Data: " + qrData);
            goto proceed;
          } else {
            Serial.println("❌ QR scan failed. Retrying...");
            break;  // Break inner loop and try again
          }
        }
      }
    }
  }

proceed:
  Serial.println("📦 Picking up box...");

  // Move Y forward 10cm
  stepperY.moveTo(350 * 16);
  while (stepperY.distanceToGo() != 0) stepperY.run();
  delay(300);

  // Lift Z 2cm
  stepperZ.moveTo(50 * 16);
  while (stepperZ.distanceToGo() != 0) stepperZ.run();
  delay(300);

  // Send confirmation to ESP32 to trigger slot selection + data send
  Serial1.println("CONFIRM_FORK_STORE");
  Serial1.println("DEC_BELT");
  beltCount = requestBeltCountFromESP();
  
  Serial.println("📤 Sent CONFIRM_FORK_STORE to ESP32");
  updateLCD();

  // Wait indefinitely for "slot:" message
  String slotLine = "";
  long x_coord;
  long z_coord;
  while (true) {
    if (Serial1.available()) {
      slotLine = Serial1.readStringUntil('\n');
      slotLine.trim();
      Serial.println("📥 From ESP32: " + slotLine);

      if (slotLine.startsWith("slot:")) {
        int slotNumber = slotLine.substring(5).toInt();
        Serial.print("📦 Slot number is: ");
        Serial.println(slotNumber);
          x_coord = slots[slotNumber].x;
          z_coord = slots[slotNumber].z;

        break;  // Exit loop once valid slot received
      }
    }
  }
    // Move Y forward 10cm
    stepperY.moveTo(0);
    while (stepperY.distanceToGo() != 0) stepperY.run();
    beltStopped = false;
    delay(300);
    store(x_coord, z_coord);
}

// ---- ULTRASONIC SENSOR FUNCTION ----
long getDistanceCM(int trigPin, int echoPin) {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  long duration = pulseIn(echoPin, HIGH, 30000); // 30ms timeout
  if (duration == 0) return -1;
  return duration * 0.034 / 2;
}

void setup() {
  Serial.begin(9600);
  Serial1.begin(9600);

  delay(5000);

  Serial.println("Starting system...");

  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Initializing");

  lcd.setCursor(0, 1);
  lcd.print("Please Wait...");
  
  // Enable steppers for homing and picking
  pinMode(EN_PIN, OUTPUT);
  digitalWrite(EN_PIN, LOW);

  pinMode(X_LIMIT, INPUT_PULLUP);
  pinMode(Y_LIMIT, INPUT_PULLUP);
  pinMode(Z_LIMIT, INPUT_PULLUP);

  // Ultrasonic pins
  pinMode(TRIG_A, OUTPUT);
  pinMode(ECHO_A, INPUT);
  pinMode(TRIG_B, OUTPUT);
  pinMode(ECHO_B, INPUT);

  pinMode(BELT_STEP_PIN, OUTPUT);
  pinMode(BELT_DIR_PIN, OUTPUT);
  digitalWrite(BELT_DIR_PIN, LOW);

  
  stepperX.setMaxSpeed(5000 * 16);
  stepperX.setAcceleration(800 * 16);
  stepperY.setMaxSpeed(800 * 16);
  stepperY.setAcceleration(800 * 16);
  stepperZ.setMaxSpeed(100 * 16);
  stepperZ.setAcceleration(100 * 16);

  // Move to a very large value to simulate infinite motion
  beltStepper.moveTo(-1000000L);
  beltStepper.setMaxSpeed(1000);
  beltStepper.setAcceleration(1000);

  beltCount = requestBeltCountFromESP();
  availableRackCount = requestAvailableRackCountFromESP();
  updateLCD();

  requestModeFromESPBlocking();
  updateLCD();
}

void loop() {

  handleHoming();
  handleBoxCounting();

  if(homingCompleted) {
    if(firstForkCheck == true){
      checkForkModel();
      firstForkCheck = false;
    }
    requestModeFromESP();
    if (systemMode == "store") {
      handleBeltMotor();
    } 
    else if (systemMode == "retrieve") {
      int retrieveSlot = askForRetrievalSlot();
      updateLCD();

      if (retrieveSlot >= 0 && retrieveSlot <= 12) {
        Serial.print("📦 Retrieved valid slot from ESP32: ");
        Serial.println(retrieveSlot);
        retrieve(retrieveSlot);
      }
      else {
        Serial.println("⏳Mode: Retrieve - No retrieval slot received.");
        requestModeFromESP();
        if(systemMode == "store"){
          returnToOrigin();
        }
      }
    }
  }
}