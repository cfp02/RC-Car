#include <Arduino.h>

// Define the built-in LED pin

void setup() {
  // Initialize the LED pin as an output
  pinMode(LED_BUILTIN, OUTPUT);
  
  // Start Serial communication for debugging
  // Serial.begin(115200);
  // Serial.println("Xiao ESP32-S3 LED Blink Test");
}

void loop() {
  // Turn LED on
  digitalWrite(LED_BUILTIN, HIGH);
  delay(1000);  // Wait for 1 second
  
  // Turn LED off
  digitalWrite(LED_BUILTIN, LOW);
  delay(1000);  // Wait for 1 second
}