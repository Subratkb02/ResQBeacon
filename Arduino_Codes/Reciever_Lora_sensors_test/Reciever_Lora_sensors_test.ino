#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- LoRa Pins ----------------
#define SS    5
#define RST   14
#define DIO0  2

// ---------------- LED ----------------
#define LED_PIN 25

// ---------------- OLED ----------------
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define OLED_ADDR     0x3C

// ---------------- Blink speeds ----------------
#define LED_SLOW_MS   1000
#define LED_WARN_MS   400
#define LED_FAST_MS   100

// ---------------- Thresholds (must match sender) ----------------
#define SMOKE_WARN      100
#define SMOKE_DANGER    300
#define SMOKE_CRITICAL  600
#define TEMP_WARM       35.0
#define TEMP_HOT        60.0
#define TEMP_FIRE       100.0

// -RSSI Strength
#define RSSI_EXCELLENT   -60
#define RSSI_GOOD        -85
#define RSSI_FAIR       -105
#define RSSI_WEAK       -120


#define PACKET_TIMEOUT_MS   10000  

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ---------------- Globals ----------------
String  lastPrefix   = "---";
int     lastGas      = 0;
float   lastTemp     = 0.0;
int     lastCounter  = 0;
int     lastRSSI     = 0;

bool          ledState         = false;
unsigned long lastLedToggle    = 0;
unsigned long ledBlinkInterval = LED_SLOW_MS;
unsigned long fastBlinkUntil   = 0;
unsigned long lastPacketTime   = 0;    
bool          signalLost       = false;

// -----------------------------------------------
String gasLevel(int ppm) {
  if (ppm > SMOKE_CRITICAL) return "CRIT";
  if (ppm > SMOKE_DANGER)   return "HIGH";
  if (ppm > SMOKE_WARN)     return "WARN";
  return "OK  ";
}

String tempLevel(float t) {
  if (t > TEMP_FIRE) return "FIRE";
  if (t > TEMP_HOT)  return "HOT!";
  if (t > TEMP_WARM) return "WARM";
  return "OK  ";
}


String rssiLabel(int rssi) {
  if (rssi > RSSI_EXCELLENT) return "EXCL";   // same room
  if (rssi > RSSI_GOOD)      return "GOOD";   // different rooms
  if (rssi > RSSI_FAIR)      return "FAIR";   // different floors
  if (rssi > RSSI_WEAK)      return "WEAK";   // edge of range
  return "LOST";                               // signal lost
}


void drawSignalBars(int x, int y, int rssi) {
  // bar dimensions
  int barW = 5;
  int gap  = 2;
  int heights[4] = {4, 8, 12, 16};

  // how many bars to fill based on RSSI
  int filledBars = 0;
  if      (rssi > RSSI_EXCELLENT) filledBars = 4;
  else if (rssi > RSSI_GOOD)      filledBars = 3;
  else if (rssi > RSSI_FAIR)      filledBars = 2;
  else if (rssi > RSSI_WEAK)      filledBars = 1;
  else                            filledBars = 0;

  for (int i = 0; i < 4; i++) {
    int bx = x + i * (barW + gap);
    int bh = heights[i];
    int by = y + 16 - bh;   

    if (i < filledBars) {
      display.fillRect(bx, by, barW, bh, WHITE);   
    } else {
      display.drawRect(bx, by, barW, bh, WHITE);   
    }
  }
}

// -----------------------------------------------
void parseMessage(const String& msg) {
  int i0 = msg.indexOf(',');          if (i0 < 0) return;
  int i1 = msg.indexOf(',', i0 + 1); if (i1 < 0) return;
  int i2 = msg.indexOf(',', i1 + 1); if (i2 < 0) return;

  lastPrefix  = msg.substring(0, i0);
  lastGas     = msg.substring(i0 + 1, i1).toInt();
  lastTemp    = msg.substring(i1 + 1, i2).toFloat();
  lastCounter = msg.substring(i2 + 1).toInt();
}


void updateDisplay() {
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);

  if (signalLost) {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(22, 2);
    display.print("!! SIGNAL LOST !!");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "FIRE") {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(18, 2);
    display.print("!! FIRE DETECTED !!");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "SOS") {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(22, 2);
    display.print("!!! SOS / HELP !!!");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "ALERT_BOTH") {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(14, 2);
    display.print("! ALERT: GAS+TEMP !");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "ALERT_GAS") {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(20, 2);
    display.print("! ALERT: GAS !");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "ALERT_TEMP") {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(18, 2);
    display.print("! ALERT: TEMP !");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "WARN_BOTH") {
    display.setCursor(0, 2);
    display.print("WARN: GAS + TEMP");

  } else if (lastPrefix == "WARN_GAS") {
    display.setCursor(0, 2);
    display.print("WARN: GAS");

  } else if (lastPrefix == "WARN_TEMP") {
    display.setCursor(0, 2);
    display.print("WARN: TEMP");

  } else {
    display.setCursor(0, 2);
    display.print("Status: ");
    display.print(lastPrefix);
  }

  
  display.setCursor(0, 14);
  display.print("Gas:");
  display.print(lastGas);
  display.print("ppm[");
  display.print(gasLevel(lastGas));
  display.print("]");

  display.setCursor(0, 24);
  display.print("Tmp:");
  display.print(lastTemp, 1);
  display.print("C[");
  display.print(tempLevel(lastTemp));
  display.print("]");

  display.setCursor(0, 34);
  display.print("RSSI:");
  display.print(lastRSSI);
  display.print("dBm");

  drawSignalBars(96, 30, lastRSSI);

  display.setCursor(0, 44);
  display.print("Sig:");
  display.print(rssiLabel(lastRSSI));
  display.print("  Pkt:");
  display.print(lastCounter);

 
  if (signalLost) {
    display.setCursor(0, 54);
    display.print("No packet > 10s!");
  } else {
    display.setCursor(0, 54);
    display.print("Ant:3dBi 433MHz");
  }

  display.display();
}

// -----------------------------------------------
void handleLED() {
  unsigned long now = millis();

  if (signalLost) {
    
    ledBlinkInterval = LED_SLOW_MS;

  } else if (lastPrefix == "FIRE" || lastPrefix == "SOS") {
    ledBlinkInterval = LED_FAST_MS;

  } else if (now < fastBlinkUntil) {
    ledBlinkInterval = LED_FAST_MS;

  } else if (lastPrefix == "ALERT_BOTH" ||
             lastPrefix == "ALERT_GAS"  ||
             lastPrefix == "ALERT_TEMP") {
    ledBlinkInterval = LED_WARN_MS;

  } else if (lastPrefix == "WARN_BOTH" ||
             lastPrefix == "WARN_GAS"  ||
             lastPrefix == "WARN_TEMP") {
    ledBlinkInterval = LED_WARN_MS;

  } else {
    ledBlinkInterval = LED_SLOW_MS;
  }

  if (now - lastLedToggle >= ledBlinkInterval) {
    lastLedToggle = now;
    ledState = !ledState;
    digitalWrite(LED_PIN, ledState);
  }
}

// -----------------------------------------------
void printSerial(const String& raw) {
  Serial.println("================================");
  Serial.print("[RX] Raw   : "); Serial.println(raw);
  Serial.print("     Status: "); Serial.println(lastPrefix);
  Serial.print("     Gas   : "); Serial.print(lastGas);
  Serial.print(" ppm (");        Serial.print(gasLevel(lastGas)); Serial.println(")");
  Serial.print("     Temp  : "); Serial.print(lastTemp, 1);
  Serial.print("C  (");          Serial.print(tempLevel(lastTemp)); Serial.println(")");
  Serial.print("     RSSI  : "); Serial.print(lastRSSI);
  Serial.print(" dBm (");        Serial.print(rssiLabel(lastRSSI)); Serial.println(")");
  Serial.print("     Pkt # : "); Serial.println(lastCounter);
  Serial.println("================================\n");
}

// -----------------------------------------------
void setup() {
  Serial.begin(115200);

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  Wire.begin(21, 22);
  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED not found! Halting.");
    while (true);
  }

  // Boot screen
  display.clearDisplay();
  display.setTextColor(WHITE);
  display.setTextSize(1);
  display.setCursor(20,  5); display.println("FIRE MONITOR");
  display.setCursor(15, 18); display.println("LoRa Receiver");
  display.setCursor(22, 31); display.println("3dBi Antenna");
  display.setCursor(20, 44); display.println("Starting...");
  display.display();
  delay(1500);

  // LoRa init
  SPI.begin(18, 19, 23, SS);
  LoRa.setPins(SS, RST, DIO0);

  int retries = 0;
  while (!LoRa.begin(433E6)) {
    Serial.print("LoRa failed... retry "); Serial.println(++retries);
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print("LoRa Failed #"); display.println(retries);
    display.display();
    delay(1000);
  }

  LoRa.setSyncWord(0xF3);

  Serial.println("=================================");
  Serial.println("   FIRE MONITOR RECEIVER READY");
  Serial.println("   3dBi Antenna 433MHz");
  Serial.println("=================================");
  Serial.println("RSSI Thresholds:");
  Serial.print("   EXCELLENT : > ");  Serial.print(RSSI_EXCELLENT); Serial.println(" dBm  (same room)");
  Serial.print("   GOOD      : > ");  Serial.print(RSSI_GOOD);      Serial.println(" dBm  (diff rooms)");
  Serial.print("   FAIR      : > ");  Serial.print(RSSI_FAIR);      Serial.println(" dBm  (diff floors)");
  Serial.print("   WEAK      : > ");  Serial.print(RSSI_WEAK);      Serial.println(" dBm  (edge of range)");
  Serial.println("   LOST     : below -120 dBm");
  Serial.println("=================================\n");

  display.clearDisplay();
  display.setCursor(20, 10); display.println("FIRE MONITOR");
  display.setCursor(25, 26); display.println("LoRa  Ready!");
  display.setCursor(10, 42); display.println("Waiting for data...");
  display.display();

  lastPacketTime = millis();   // init timeout timer
}

// -----------------------------------------------
void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    String data = "";
    while (LoRa.available()) data += (char)LoRa.read();

    lastRSSI       = LoRa.packetRssi();
    lastPacketTime = millis();     // reset timeout
    signalLost     = false;

    parseMessage(data);
    updateDisplay();
    printSerial(data);


    fastBlinkUntil = millis() + 200;
    if (lastPrefix == "FIRE" || lastPrefix == "SOS") {
      fastBlinkUntil = millis() + 5000;
    }
  }

  if (millis() - lastPacketTime > PACKET_TIMEOUT_MS) {
    if (!signalLost) {
      signalLost = true;
      Serial.println("!! SIGNAL LOST — no packet for 10 seconds !!");
      updateDisplay();
    }
  }

  handleLED();
}