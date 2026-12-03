#include <Arduino.h>

// For standard ESP-WROOM-32 / 2A53N-ESP32 DevKit boards, onboard LED is usually GPIO 2.
// If using an ESP32-C3 Super Mini, change this to GPIO 8.
#ifndef LED_PIN
#define LED_PIN 2
#endif

void setup()
{
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n--- ESP32 Blink Started ---");
  Serial.printf("Blinking on GPIO: %d\n", LED_PIN);

  pinMode(LED_PIN, OUTPUT);
}

void loop()
{
  // Turn LED ON
  digitalWrite(LED_PIN, HIGH);
  Serial.println("LED State: HIGH (ON)");
  delay(1000);

  // Turn LED OFF
  digitalWrite(LED_PIN, LOW);
  Serial.println("LED State: LOW (OFF)");
  delay(1000);
}
