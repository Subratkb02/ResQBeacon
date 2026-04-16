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
#define LED_SLOW_MS    1000   // Normal heartbeat
#define LED_WARN_MS    400    // Warning
#define LED_FAST_MS    100    // Fire / SOS

// ---------------- Fire Thresholds (same as sender) ----------------
#define GAS_DANGER     800
#define GAS_CRITICAL   2000
#define TEMP_WARM      40.0
#define TEMP_HOT       80.0
#define TEMP_FIRE      120.0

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
unsigned long fastBlinkUntil   = 0;   // fast blink for N ms after packet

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
  display.setCursor(20, 5);
  display.println("FIRE MONITOR");
  display.setCursor(15, 20);
  display.println("LoRa Receiver");
  display.setCursor(20, 40);
  display.println("Starting...");
  display.display();
  delay(1500);

  // LoRa init
  SPI.begin(18, 19, 23, SS);
  LoRa.setPins(SS, RST, DIO0);

  int retries = 0;
  while (!LoRa.begin(433E6)) {
    Serial.print("LoRa init failed... retry ");
    Serial.println(++retries);
    display.clearDisplay();
    display.setCursor(0, 0);
    display.print("LoRa Failed #");
    display.println(retries);
    display.display();
    delay(1000);
  }

  LoRa.setSyncWord(0xF3);

  Serial.println("=================================");
  Serial.println("   FIRE MONITOR RECEIVER READY");
  Serial.println("=================================\n");

  display.clearDisplay();
  display.setCursor(20, 10);
  display.println("FIRE MONITOR");
  display.setCursor(25, 28);
  display.println("LoRa  Ready!");
  display.setCursor(10, 46);
  display.println("Waiting for data...");
  display.display();
}

// -----------------------------------------------
void parseMessage(const String& msg) {
  int i0 = msg.indexOf(',');
  if (i0 < 0) return;
  int i1 = msg.indexOf(',', i0 + 1);
  if (i1 < 0) return;
  int i2 = msg.indexOf(',', i1 + 1);
  if (i2 < 0) return;

  lastPrefix  = msg.substring(0, i0);
  lastGas     = msg.substring(i0 + 1, i1).toInt();
  lastTemp    = msg.substring(i1 + 1, i2).toFloat();
  lastCounter = msg.substring(i2 + 1).toInt();
}

// -----------------------------------------------
// Returns a short 4-char danger bar for gas/temp
// e.g.  OK  /  LOW  /  MED  /  HI!  / CRIT
// -----------------------------------------------
String gasLevel(int gas) {
  if (gas > GAS_CRITICAL) return "CRIT";
  if (gas > GAS_DANGER)   return "HIGH";
  if (gas > 300)          return "WARN";
  return "OK  ";
}

String tempLevel(float t) {
  if (t > TEMP_FIRE) return "FIRE";
  if (t > TEMP_HOT)  return "HOT!";
  if (t > TEMP_WARM) return "WARM";
  return "OK  ";
}

// -----------------------------------------------
void updateDisplay() {
  display.clearDisplay();
  display.setTextColor(WHITE);

  // ---- Row 0: Big status banner ----
  display.setTextSize(1);
  display.setCursor(0, 0);

  if (lastPrefix == "FIRE") {
    // Invert block for maximum attention
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(22, 2);
    display.print("!! FIRE DETECTED !!");
    display.setTextColor(WHITE);

  } else if (lastPrefix == "SOS") {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(25, 2);
    display.print("!!! SOS / HELP !!!");
    display.setTextColor(WHITE);

  } else if (lastPrefix.startsWith("ALERT")) {
    display.fillRect(0, 0, 128, 12, WHITE);
    display.setTextColor(BLACK);
    display.setCursor(18, 2);
    display.print("! ALERT: ");
    display.print(lastPrefix.substring(6));  // GAS / TEMP / BOTH
    display.print(" !");
    display.setTextColor(WHITE);

  } else if (lastPrefix.startsWith("WARN")) {
    display.setCursor(0, 2);
    display.print("WARN: ");
    display.print(lastPrefix.substring(5));

  } else {
    display.setCursor(0, 2);
    display.print("Status: ");
    display.print(lastPrefix);
  }

  // ---- Row 1: Gas ----
  display.setTextSize(1);
  display.setCursor(0, 16);
  display.print("Gas :");
  display.print(lastGas);
  display.print(" [");
  display.print(gasLevel(lastGas));
  display.print("]");

  // ---- Row 2: Temperature ----
  display.setCursor(0, 28);
  display.print("Temp:");
  display.print(lastTemp, 1);
  display.print("C [");
  display.print(tempLevel(lastTemp));
  display.print("]");

  // ---- Row 3: RSSI ----
  display.setCursor(0, 40);
  display.print("RSSI:");
  display.print(lastRSSI);
  display.print("dBm");

  // ---- Row 4: Packet counter ----
  display.setCursor(0, 52);
  display.print("Pkt#:");
  display.print(lastCounter);

  display.display();
}

// -----------------------------------------------
void handleLED() {
  unsigned long now = millis();

  // Determine blink speed from prefix
  if (lastPrefix == "FIRE" || lastPrefix == "SOS") {
    ledBlinkInterval = LED_FAST_MS;          // 100ms — confirmed fire or SOS

  } else if (now < fastBlinkUntil) {
    ledBlinkInterval = LED_FAST_MS;          // still in fast window after packet

  } else if (lastPrefix.startsWith("ALERT")) {
    ledBlinkInterval = LED_WARN_MS;          // 400ms — alert

  } else if (lastPrefix.startsWith("WARN")) {
    ledBlinkInterval = LED_WARN_MS;

  } else {
    ledBlinkInterval = LED_SLOW_MS;          // 1000ms — normal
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
  Serial.print  ("[RX] Raw   : "); Serial.println(raw);
  Serial.print  ("     Status: "); Serial.println(lastPrefix);
  Serial.print  ("     Gas   : "); Serial.print(lastGas);
  Serial.print  (" ("); Serial.print(gasLevel(lastGas)); Serial.println(")");
  Serial.print  ("     Temp  : "); Serial.print(lastTemp, 1);
  Serial.print  ("C ("); Serial.print(tempLevel(lastTemp)); Serial.println(")");
  Serial.print  ("     RSSI  : "); Serial.print(lastRSSI); Serial.println(" dBm");
  Serial.print  ("     Pkt # : "); Serial.println(lastCounter);
  Serial.println("================================\n");
}

// -----------------------------------------------
void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    String data = "";
    while (LoRa.available()) {
      data += (char)LoRa.read();
    }

    lastRSSI = LoRa.packetRssi();
    parseMessage(data);
    updateDisplay();
    printSerial(data);

    // Trigger fast blink burst on any packet (200ms window)
    fastBlinkUntil = millis() + 200;

    // For FIRE or SOS — extend fast blink for 5 seconds
    if (lastPrefix == "FIRE" || lastPrefix == "SOS") {
      fastBlinkUntil = millis() + 5000;
    }
  }

  handleLED();
}