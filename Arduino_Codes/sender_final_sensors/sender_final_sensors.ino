#include <SPI.h>
#include <LoRa.h>

//  LoRa Pins (ESP32-C5)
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

// Thresholds 
#define GAS_ALERT_THRESHOLD   2500
#define TEMP_ALERT_THRESHOLD  50.0
#define LORA_INIT_RETRIES     10
#define TX_INTERVAL_MS        5000

// ===== LED Blink Speeds 
#define LED_SLOW_BLINK_MS     1000  
#define LED_FAST_BLINK_MS     150    

// Globals
int counter = 0;
bool sosTriggered    = false;
bool buttonWasHeld   = false;   

unsigned long lastTxTime       = 0;
unsigned long lastLedToggle    = 0;
bool ledState                  = false;


bool isAlert = false;
void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Serial.println("=================================");
  Serial.println(" LoRa Smart Sender");
  Serial.println(" Gas | Temp | SOS");
  Serial.println("=================================");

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
      Serial.println("ERROR: LoRa failed. Check wiring. Halting.");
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
  Serial.println("Starting transmission loop...\n");
}

//    READ GAS SENSOR

int readGas() {
  return analogRead(GAS_PIN);
}

//  READ TEMPERATURE (LM35)

float readTemperature() {
  int raw = analogRead(TEMP_PIN);
  float voltage = raw * (3.3 / 4095.0);
  return voltage * 100.0;
}


//  CHECK SOS BUTTON

void checkSOSButton() {
  bool buttonPressed = (digitalRead(BUTTON_PIN) == LOW);

  if (buttonPressed && !buttonWasHeld) {
    
    buttonWasHeld = true;
  }

  if (!buttonPressed && buttonWasHeld) {
    buttonWasHeld = false;
    sosTriggered  = true;
    Serial.println(">> SOS Button Pressed — Help!");
  }
}

//  LED BLINK 
void handleLED() {
  unsigned long now = millis();
  unsigned long interval = (isAlert || sosTriggered) ? LED_FAST_BLINK_MS : LED_SLOW_BLINK_MS;

  if (now - lastLedToggle >= interval) {
    lastLedToggle = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState);
  }
}


String buildMessage(int gasValue, float temperature) {
  String prefix = "";

  bool gasOver  = (gasValue > GAS_ALERT_THRESHOLD);
  bool tempOver = (temperature > TEMP_ALERT_THRESHOLD);

  isAlert = gasOver || tempOver || sosTriggered;

  if (sosTriggered) {
    prefix = "SOS";
    sosTriggered = false; 
  } else if (gasOver && tempOver) {
    prefix = "ALERT_BOTH";
  } else if (gasOver) {
    prefix = "ALERT_GAS";
  } else if (tempOver) {
    prefix = "ALERT_TEMP";
  } else {
    prefix = "DATA";
    isAlert = false; 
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


//   TRANSMIT VIA LoRa
//   LED solid ON during TX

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


void loop() {

  checkSOSButton();

  handleLED();

  unsigned long now = millis();
  if (now - lastTxTime >= TX_INTERVAL_MS) {
    lastTxTime = now;

    int   gasValue    = readGas();
    float temperature = readTemperature();

    String message = buildMessage(gasValue, temperature);

    bool txSuccess = transmitMessage(message);

    if (txSuccess) {
      Serial.print("[TX OK] ");
      Serial.println(message);
      counter++;
    } else {
      Serial.println("[TX FAILED] Will retry next cycle.");
      if (message.startsWith("SOS")) {
        sosTriggered = true;
        Serial.println(">> SOS re-armed for retry.");
      }
    }

    Serial.print("   Gas: ");
    Serial.print(gasValue);
    Serial.print(" | Temp: ");
    Serial.print(temperature, 1);
    Serial.print("C | Count: ");
    Serial.println(counter);
    Serial.println("---");
  }
}