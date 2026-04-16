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


#define MQ2_CLEAN_AIR_RAW    920   
#define MQ2_MAX_RAW          3600 
#define MQ2_MAX_PPM          1000  
#define MQ2_WARMUP_MS        30000 


#define TEMP_OFFSET   -80.0   /


#define SMOKE_WARN          100    // ppm — slight smoke
#define SMOKE_DANGER        300    // ppm — heavy smoke, evacuate
#define SMOKE_CRITICAL      600    // ppm — fire confirmed

#define TEMP_WARM           35.0   // °C — above normal
#define TEMP_HOT            60.0   // °C — danger
#define TEMP_FIRE           100.0  // °C — confirmed fire

// =========================================
#define LORA_INIT_RETRIES   10
#define TX_INTERVAL_MS      2000

#define LED_SLOW_MS         1000
#define LED_WARN_MS         400
#define LED_FAST_MS         100

// Globals
int  counter       = 0;
bool sosTriggered  = false;
bool buttonWasHeld = false;
bool sensorReady   = false;

unsigned long lastTxTime    = 0;
unsigned long lastLedToggle = 0;
bool ledState               = false;
bool isAlert                = false;
bool isCritical             = false;


int readGas() {
  long sum = 0;
  for (int i = 0; i < 10; i++) {
    sum += analogRead(GAS_PIN);
    delay(3);
  }
  int raw = sum / 10;

  // Subtract your clean air baseline of 920
  int adjusted = raw - MQ2_CLEAN_AIR_RAW;
  if (adjusted < 0) adjusted = 0;

  int ppm = map(adjusted, 0, (MQ2_MAX_RAW - MQ2_CLEAN_AIR_RAW), 0, MQ2_MAX_PPM);
  if (ppm < 0)    ppm = 0;
  if (ppm > 9999) ppm = 9999;

  return ppm;
}

float readTemperature() {
  long sum = 0;
  for (int i = 0; i < 10; i++) {
    sum += analogRead(TEMP_PIN);
    delay(3);
  }
  int   raw     = sum / 10;
  float voltage = raw * (3.3 / 4095.0);
  float tempC   = (voltage * 100.0) + TEMP_OFFSET;

  // Sanity clamp
  if (tempC < 0.0 || tempC > 150.0) {
    Serial.print("   [WARN] Temp out of range after offset: ");
    Serial.print(tempC, 1);
    Serial.println("C");
    return 0.0;
  }
  return tempC;
}

// -----------------------------------------------
void checkSOSButton() {
  bool pressed = (digitalRead(BUTTON_PIN) == LOW);

  if (pressed && !buttonWasHeld)  buttonWasHeld = true;

  if (!pressed && buttonWasHeld) {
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

  if (!sensorReady) {
    interval = 200;
  } else if (sosTriggered || isCritical) {
    interval = LED_FAST_MS;
  } else if (isAlert) {
    interval = LED_WARN_MS;
  } else {
    interval = LED_SLOW_MS;
  }

  if (now - lastLedToggle >= interval) {
    lastLedToggle = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState);
  }
}

String buildMessage(int gasPPM, float temperature) {
  bool gasWarn     = (gasPPM > SMOKE_WARN    && gasPPM <= SMOKE_DANGER);
  bool gasDanger   = (gasPPM > SMOKE_DANGER  && gasPPM <= SMOKE_CRITICAL);
  bool gasCritical = (gasPPM > SMOKE_CRITICAL);

  bool tempWarm = (temperature > TEMP_WARM && temperature <= TEMP_HOT);
  bool tempHot  = (temperature > TEMP_HOT  && temperature <= TEMP_FIRE);
  bool tempFire = (temperature > TEMP_FIRE);

  isCritical = gasCritical || tempFire || (gasDanger && tempHot);
  isAlert    = gasDanger   || tempHot  || isCritical;

  String prefix;

  if (sosTriggered) {
    prefix = "SOS";
    sosTriggered = false;
  } else if (isCritical) {
    prefix = "FIRE";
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
    prefix     = "DATA";
    isAlert    = false;
    isCritical = false;
  }

  return prefix + "," + gasPPM + "," + String(temperature, 1) + "," + counter;
}

// -----------------------------------------------
bool transmitMessage(const String& message) {
  digitalWrite(LED_PIN, HIGH);
  LoRa.beginPacket();
  LoRa.print(message);
  bool ok = LoRa.endPacket();
  ledState = false;
  digitalWrite(LED_PIN, LOW);
  lastLedToggle = millis();
  return ok;
}

// -----------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  analogSetPinAttenuation(GAS_PIN,  ADC_11db);
  analogSetPinAttenuation(TEMP_PIN, ADC_11db);

  Serial.println("=================================");
  Serial.println("   FIRE EMERGENCY SENDER");
  Serial.println("=================================");
  Serial.println("Calibration:");
  Serial.print("   MQ2 baseline : "); Serial.println(MQ2_CLEAN_AIR_RAW);
  Serial.print("   Temp offset  : "); Serial.println(TEMP_OFFSET);
  Serial.println("Thresholds:");
  Serial.print("   Smoke WARN   : >"); Serial.print(SMOKE_WARN);    Serial.println(" ppm");
  Serial.print("   Smoke DANGER : >"); Serial.print(SMOKE_DANGER);  Serial.println(" ppm");
  Serial.print("   Smoke CRIT   : >"); Serial.print(SMOKE_CRITICAL);Serial.println(" ppm");
  Serial.print("   Temp HOT     : >"); Serial.print(TEMP_HOT);      Serial.println(" C");
  Serial.print("   Temp FIRE    : >"); Serial.print(TEMP_FIRE);     Serial.println(" C");
  Serial.println("=================================\n");

  // LoRa init
  SPI.begin(SCK, MISO, MOSI, SS);
  LoRa.setPins(SS, RST, DIO0);

  int retries = 0;
  while (!LoRa.begin(433E6)) {
    Serial.print("LoRa init failed. Retry ");
    Serial.print(retries + 1); Serial.print("/");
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
  Serial.println("LoRa OK\n");

  Serial.println("MQ-2 warming up — keep in CLEAN OPEN AIR...");
  unsigned long warmupStart = millis();
  unsigned long lastPrint   = 0;

  while (millis() - warmupStart < MQ2_WARMUP_MS) {
    handleLED();
    unsigned long now       = millis();
    unsigned long remaining = MQ2_WARMUP_MS - (now - warmupStart);
    if (now - lastPrint >= 5000) {
      lastPrint = now;
      Serial.print("   Warmup: ");
      Serial.print(remaining / 1000);
      Serial.println("s remaining...");
    }
  }

  sensorReady = true;
  digitalWrite(LED_PIN, LOW);
  Serial.println("Sensors ready!\n");
  Serial.println("Starting transmission loop...\n");
}

// -----------------------------------------------
void loop() {
  checkSOSButton();
  handleLED();

  unsigned long now = millis();
  if (now - lastTxTime >= TX_INTERVAL_MS) {
    lastTxTime = now;

    int   gasPPM      = readGas();
    float temperature = readTemperature();
    String message    = buildMessage(gasPPM, temperature);
    bool  ok          = transmitMessage(message);

    if (ok) {
      Serial.print("[TX OK]  "); Serial.println(message);
      counter++;
    } else {
      Serial.println("[TX FAIL] Retrying next cycle.");
      if (message.startsWith("SOS") || message.startsWith("FIRE")) {
        sosTriggered = true;
        Serial.println(">> Critical message re-armed for retry.");
      }
    }

    Serial.print("   Gas  : "); Serial.print(gasPPM); Serial.print(" ppm");
    if      (gasPPM > SMOKE_CRITICAL) Serial.println("  !! CRITICAL - Heavy smoke!");
    else if (gasPPM > SMOKE_DANGER)   Serial.println("  !  DANGER - Smoke detected!");
    else if (gasPPM > SMOKE_WARN)     Serial.println("  ~  WARNING - Slight smoke");
    else                              Serial.println("  OK");

    Serial.print("   Temp : "); Serial.print(temperature, 1); Serial.print("C");
    if      (temperature > TEMP_FIRE) Serial.println("  !! FIRE CONFIRMED!");
    else if (temperature > TEMP_HOT)  Serial.println("  !  DANGER - Very hot!");
    else if (temperature > TEMP_WARM) Serial.println("  ~  WARNING - Getting warm");
    else                              Serial.println("  OK");

    Serial.print("   Count: "); Serial.println(counter);
    Serial.println("---");
  }
}