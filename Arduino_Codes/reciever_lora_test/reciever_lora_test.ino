#include <SPI.h>
#include <LoRa.h>

// LoRa pins (for ESP32 DevKit)
#define SS    5
#define RST   14
#define DIO0  2

void setup() {
  Serial.begin(115200);
  while (!Serial);

  Serial.println("LoRa Receiver (ESP32 DevKit)");

  // Use default VSPI pins
  SPI.begin(18, 19, 23, SS);  
  // SCK=18, MISO=19, MOSI=23

  LoRa.setPins(SS, RST, DIO0);

  // SX1278 → 433 MHz
  while (!LoRa.begin(433E6)) {
    Serial.println("LoRa init failed. Retrying...");
    delay(1000);
  }

  LoRa.setSyncWord(0xF3);

  Serial.println("LoRa Initializing OK!");
}

void loop() {
  int packetSize = LoRa.parsePacket();

  if (packetSize) {
    Serial.print("Received: ");

    String data = "";
    while (LoRa.available()) {
      data += (char)LoRa.read();
    }

    Serial.print(data);

    Serial.print(" | RSSI: ");
    Serial.println(LoRa.packetRssi());
  }
}