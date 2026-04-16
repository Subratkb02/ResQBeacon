#include <SPI.h>
#include <LoRa.h>

// LoRa pins (ESP32-C5)
#define SS    10      // GPIO10 → CS
#define RST   14      // Reset pin
#define DIO0  3       // Interrupt pin

// SPI pins
#define SCK   6       // Clock
#define MISO  2       // MISO
#define MOSI  7       // MOSI

int counter = 0;

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("LoRa Sender (SX1278)");

  // Initialize SPI
  SPI.begin(SCK, MISO, MOSI, SS);

  // Setup LoRa pins
  LoRa.setPins(SS, RST, DIO0);

  // Initialize LoRa
  while (!LoRa.begin(433E6)) {
    Serial.println("LoRa init failed. Retrying...");
    delay(1000);
  }

  // Optional settings
  LoRa.setSyncWord(0xF3);
  LoRa.setTxPower(17);       // Max power
  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125E3);

  Serial.println("LoRa Initialized Successfully!");
}

void loop() {
  Serial.print("Sending packet: ");
  Serial.println(counter);

  LoRa.beginPacket();
  LoRa.print("HELLO ");
  LoRa.print(counter);
  LoRa.endPacket();

  counter++;

  delay(5000);
}