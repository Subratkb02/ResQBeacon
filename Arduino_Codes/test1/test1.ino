#include <SPI.h>
#include <LoRa.h>

// Define ESP32-C3 SPI Pins
#define SCK_PIN 4
#define MISO_PIN 5
#define MOSI_PIN 6
#define NSS_PIN 7

// Define LoRa Module Pins
#define RST_PIN 3
#define DIO0_PIN 10  // MOVED FROM GPIO 2 TO AVOID BOOT LOOP

int counter = 0;

void setup() {
  // Start Serial Monitor
  Serial.begin(115200);

  // Give the serial port a brief moment to catch up (ESP32-C3 native USB quirk)
  delay(2000);

  Serial.println("\n--- ESP32-C3 LoRa Transmitter Test ---");

  // Initialize custom SPI pins for ESP32-C3
  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, NSS_PIN);

  // Configure LoRa pins
  LoRa.setPins(NSS_PIN, RST_PIN, DIO0_PIN);

  // Initialize LoRa at 433 MHz (RA-02 operates at 433MHz)
  Serial.print("Initializing LoRa RA-02... ");
  if (!LoRa.begin(433E6)) {
    Serial.println("FAILED!");
    Serial.println("Check your wiring. The ESP32-C3 cannot communicate with the RA-02.");
    while (1)
      ;  // Stop execution here if initialization fails
  }

  Serial.println("SUCCESS!");
  Serial.println("LoRa module is alive and ready to transmit.");

  // Set TX power to max (20dBm) for testing
  LoRa.setTxPower(20);
}

void loop() {
  Serial.print("Sending packet: ");
  Serial.println(counter);

  // Begin packet
  LoRa.beginPacket();

  // Send the payload
  LoRa.print("Hello from ESP32-C3 Transmitter! Packet #");
  LoRa.print(counter);

  // End packet and trigger transmission
  LoRa.endPacket();

  counter++;

  // Wait 2 seconds before sending the next packet
  delay(2000);
}