#include <SPI.h>
#include <LoRa.h>

// LoRa Pins (ESP32-C5)
#define SS        10
#define RST       14
#define DIO0      3

// SPI Pins
#define SCK       6
#define MISO      2
#define MOSI      7

// Sensors & Components
#define GAS_PIN       4
#define TEMP_PIN      1
#define BUTTON_PIN    0
#define LED_PIN       9

#define GAS_ALERT_THRESHOLD   800     // Smoke/CO ppm equivalent (normal air ~200-300)
#define TEMP_ALERT_THRESHOLD  80.0    // Celsius — early fire detection point

// GAS danger levels
#define GAS_DANGER            800     // Smoke detected, evacuate
#define GAS_CRITICAL          2000    // Heavy smoke, loss of consciousness risk

// TEMP danger levels  
#define TEMP_WARM             40.0    // Slightly warm — monitor
#define TEMP_HOT              80.0    // Hot — alert, possible fire nearby
#define TEMP_FIRE             120.0   // Definite fire in vicinity
// =========================================

#define LORA_INIT_RETRIES     10
#define TX_INTERVAL_MS        2000    // 2s interval — faster in emergency

// LED Blink Speeds
#define LED_SLOW_BLINK_MS     1000    // Normal — slow heartbeat
#define LED_WARN_BLINK_MS     400     // Warning
#define LED_FAST_BLINK_MS     100     // Fire / SOS — rapid flash

// Globals
int  counter        = 0;
bool sosTriggered   = false;
bool buttonWasHeld  = false;

unsigned long lastTxTime    = 0;
unsigned long lastLedToggle = 0;
bool ledState               = false;
bool isAlert                = false;
bool isCritical             = false;

// -----------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Serial.println("=================================");
  Serial.println("   FIRE EMERGENCY SENDER");
  Serial.println("   Gas | Temp | SOS");
  Serial.println("=================================");
  Serial.println("Thresholds:");
  Serial.print("   Gas Alert : >"); Serial.println(GAS_ALERT_THRESHOLD);
  Serial.print("   Temp Alert: >"); Serial.print(TEMP_ALERT_THRESHOLD); Serial.println(" C");
  Serial.println("=================================\n");

  SPI.begin(SCK, MISO, MOSI, SS);
  LoRa.setPins(SS, RST, DIO0);

  int retries = 0;
  while (!LoRa.begin(433E6)) {
    Serial.print("LoRa init failed. Retry ");
    Serial.print(retries + 1);
    Serial.print("/");
    Serial.println(LORA_INIT_RETRIES);
    delay(1000);
    retries++;
    if (retries >= LORA_INIT_RETRIES) {
      Serial.println("ERROR: LoRa failed. Halting.");
      while (true) {
        digitalWrite(LED_PIN, HIGH); delay(100);
        digitalWrite(LED_PIN, LOW);  delay(100);
      }
    }
  }

  LoRa.setSyncWord(0xF3);
  LoRa.setTxPower(17);
  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);

  Serial.println("LoRa Initialized Successfully!");
  Serial.println("Monitoring for fire conditions...\n");
}

// -----------------------------------------------
int readGas() {
  // Average 5 reads for stability
  long sum = 0;
  for (int i = 0; i < 5; i++) {
    sum += analogRead(GAS_PIN);
    delay(5);
  }
  return sum / 5;
}

// -----------------------------------------------
float readTemperature() {
  // LM35: 10mV per degree C
  // ESP32 ADC: 12-bit (0-4095) at 3.3V
  long sum = 0;
  for (int i = 0; i < 5; i++) {
    sum += analogRead(TEMP_PIN);
    delay(5);
  }
  int raw = sum / 5;
  float voltage = raw * (3.3 / 4095.0);
  return voltage * 100.0;
}

// -----------------------------------------------
void checkSOSButton() {
  bool buttonPressed = (digitalRead(BUTTON_PIN) == LOW);

  if (buttonPressed && !buttonWasHeld) {
    buttonWasHeld = true;
  }

  if (!buttonPressed && buttonWasHeld) {
    buttonWasHeld = false;
    sosTriggered  = true;
    Serial.println("!!!!!!!!!!!!!!!!!!!!!!");
    Serial.println("!! SOS BUTTON HIT  !!");
    Serial.println("!!!!!!!!!!!!!!!!!!!!!!");
  }
}

// -----------------------------------------------
void handleLED() {
  unsigned long now = millis();
  unsigned long interval;

  if (sosTriggered || isCritical) {
    interval = LED_FAST_BLINK_MS;   // 100ms — fire/SOS
  } else if (isAlert) {
    interval = LED_WARN_BLINK_MS;   // 400ms — warning
  } else {
    interval = LED_SLOW_BLINK_MS;   // 1000ms — normal heartbeat
  }

  if (now - lastLedToggle >= interval) {
    lastLedToggle = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState);
  }
}

String buildMessage(int gasValue, float temperature) {
  String prefix = "";

  bool gasWarn     = (gasValue > 300  && gasValue <= GAS_DANGER);
  bool gasDanger   = (gasValue > GAS_DANGER && gasValue <= GAS_CRITICAL);
  bool gasCritical = (gasValue > GAS_CRITICAL);

  bool tempWarm    = (temperature > TEMP_WARM  && temperature <= TEMP_HOT);
  bool tempHot     = (temperature > TEMP_HOT   && temperature <= TEMP_FIRE);
  bool tempFire    = (temperature > TEMP_FIRE);

  isCritical = gasCritical || tempFire || (gasDanger && tempHot);
  isAlert    = gasDanger   || tempHot  || isCritical;

  if (sosTriggered) {
    prefix = "SOS";
    sosTriggered = false;

  } else if (isCritical || (gasDanger && tempHot)) {
    prefix = "FIRE";           // Confirmed fire — maximum alert

  } else if (gasDanger && tempWarm) {
    prefix = "ALERT_BOTH";

  } else if (gasDanger) {
    prefix = "ALERT_GAS";

  } else if (tempHot) {
    prefix = "ALERT_TEMP";

  } else if (gasWarn && tempWarm) {
    prefix = "WARN_BOTH";

  } else if (gasWarn) {
    prefix = "WARN_GAS";

  } else if (tempWarm) {
    prefix = "WARN_TEMP";

  } else {
    prefix  = "DATA";
    isAlert    = false;
    isCritical = false;
  }

  String msg = prefix;
  msg += ",";
  msg += gasValue;
  msg += ",";
  msg += String(temperature, 1);
  msg += ",";
  msg += counter;

  return msg;
}

// -----------------------------------------------
bool transmitMessage(const String& message) {
  digitalWrite(LED_PIN, HIGH);

  LoRa.beginPacket();
  LoRa.print(message);
  bool success = LoRa.endPacket();

  ledState = false;
  digitalWrite(LED_PIN, LOW);
  lastLedToggle = millis();

  return success;
}

// -----------------------------------------------
void loop() {
  checkSOSButton();
  handleLED();

  unsigned long now = millis();
  if (now - lastTxTime >= TX_INTERVAL_MS) {
    lastTxTime = now;

    int   gasValue   = readGas();
    float temperature = readTemperature();
    String message   = buildMessage(gasValue, temperature);
    bool  txSuccess  = transmitMessage(message);

    if (txSuccess) {
      Serial.print("[TX OK]  ");
      Serial.println(message);
      counter++;
    } else {
      Serial.println("[TX FAIL] Retrying next cycle.");
      if (message.startsWith("SOS") || message.startsWith("FIRE")) {
        sosTriggered = true;
        Serial.println(">> Critical message re-armed for retry.");
      }
    }

    // Detailed serial log
    Serial.print("   Gas  : "); Serial.print(gasValue);
    if      (gasValue > GAS_CRITICAL)    Serial.println("  !! CRITICAL - Heavy smoke!");
    else if (gasValue > GAS_DANGER)      Serial.println("  ! DANGER - Smoke detected!");
    else if (gasValue > 300)             Serial.println("  ~ WARNING - Slight smoke");
    else                                 Serial.println("  OK");

    Serial.print("   Temp : "); Serial.print(temperature, 1); Serial.print("C");
    if      (temperature > TEMP_FIRE)    Serial.println("  !! FIRE CONFIRMED!");
    else if (temperature > TEMP_HOT)     Serial.println("  ! DANGER - Very hot!");
    else if (temperature > TEMP_WARM)    Serial.println("  ~ WARNING - Getting warm");
    else                                 Serial.println("  OK");

    Serial.print("   Count: "); Serial.println(counter);
    Serial.println("---");
  }
}