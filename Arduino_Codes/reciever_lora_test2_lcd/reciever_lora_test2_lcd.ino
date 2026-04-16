#include <SPI.h>
#include <LoRa.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ---------------- LoRa ----------------
#define SS 5
#define RST 14
#define DIO0 2

// ---------------- LED ----------------
#define LED_PIN 25

// ---------------- OLED ----------------
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_ADDR 0x3C

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

void setup() {
  Serial.begin(115200);
  while (!Serial);

  // LED
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // OLED init
  Wire.begin(21, 22);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    Serial.println("OLED not found!");
    while (true);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(WHITE);

  display.setCursor(0, 0);
  display.println("LoRa Receiver");
  display.display();

  // LoRa init
  SPI.begin(18, 19, 23, SS);
  LoRa.setPins(SS, RST, DIO0);

  while (!LoRa.begin(433E6)) {
    Serial.println("LoRa init failed...");
    display.setCursor(0, 20);
    display.println("LoRa Failed");
    display.display();
    delay(1000);
  }

  LoRa.setSyncWord(0xF3);

  Serial.println("LoRa OK");
  display.setCursor(0, 20);
  display.println("LoRa OK");
  display.display();
}

void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    String data = "";

    while (LoRa.available()) {
      data += (char)LoRa.read();
    }

    int rssi = LoRa.packetRssi();

    // Serial
    Serial.print("Received: ");
    Serial.print(data);
    Serial.print(" | RSSI: ");
    Serial.println(rssi);

    // OLED display
    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("Received:");

    display.setCursor(0, 15);
    display.println(data);

    display.setCursor(0, 35);
    display.print("RSSI: ");
    display.println(rssi);

    display.display();

    // LED blink
    digitalWrite(LED_PIN, HIGH);
    delay(200);
    digitalWrite(LED_PIN, LOW);
  }
}