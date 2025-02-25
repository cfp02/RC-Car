#include <Arduino.h>
#include <Adafruit_NeoPixel.h>

// Define pins for user RGB LED
#define PIN_LED_R    17  // Red
#define PIN_LED_G    16  // Green
#define PIN_LED_B    25  // Blue

// Define pins for NeoPixel
#define RGB_POWER_PIN  11
#define RGB_DATA_PIN   12
#define NUM_PIXELS     1

// Define pins for TB6612FNG Motor Driver
#define PWMA    29  // D3 (P29)
#define AIN1    6   // D4 (P6)
#define AIN2    7   // D5 (P7)
#define BIN1    27  // D1 (P27)
#define BIN2    28  // D2 (P28)
#define PWMB    26  // D0 (P26)
#define STBY    0   // D6 (P0)

// Motor speed constants
#define MOTOR_MIN 0
#define MOTOR_MAX 255
#define PWM_FREQ 20000  // 20kHz PWM frequency

// Create NeoPixel object
Adafruit_NeoPixel pixels(NUM_PIXELS, RGB_DATA_PIN, NEO_GRB + NEO_KHZ800);

// Function to set user RGB LED color (values from 0-255)
void rgb(uint8_t r, uint8_t g, uint8_t b) {
  // Convert 0-255 to PWM values (inverted because LEDs are active LOW)
  analogWrite(PIN_LED_R, 255 - r);
  analogWrite(PIN_LED_G, 255 - g);
  analogWrite(PIN_LED_B, 255 - b);
}

// Function to set NeoPixel color (values from 0-255)
void neo(uint8_t r, uint8_t g, uint8_t b) {
  pixels.setPixelColor(0, pixels.Color(r, g, b));
  pixels.show();
}

// Function to control motor A (left motor)
void motorA(int speed) {
  speed = constrain(speed, -MOTOR_MAX, MOTOR_MAX);
  if (speed > 0) {
    digitalWrite(AIN1, HIGH);
    digitalWrite(AIN2, LOW);
  } else if (speed < 0) {
    digitalWrite(AIN1, LOW);
    digitalWrite(AIN2, HIGH);
  } else {
    digitalWrite(AIN1, LOW);
    digitalWrite(AIN2, LOW);
  }
  analogWrite(PWMA, abs(speed));
}

// Function to control motor B (right motor)
void motorB(int speed) {
  speed = constrain(speed, -MOTOR_MAX, MOTOR_MAX);
  if (speed > 0) {
    digitalWrite(BIN1, HIGH);
    digitalWrite(BIN2, LOW);
  } else if (speed < 0) {
    digitalWrite(BIN1, LOW);
    digitalWrite(BIN2, HIGH);
  } else {
    digitalWrite(BIN1, LOW);
    digitalWrite(BIN2, LOW);
  }
  analogWrite(PWMB, abs(speed));
}

// Combined function to control both motors
void motors_setspeed(int speedLeft, int speedRight) {
  motorA(speedLeft);
  motorB(speedRight);
}

void setup() {
  // Initialize serial communication
  Serial.begin(115200);
  Serial.println("XIAO RP2040 Motor Test");
  
  // Set PWM frequency for motor control pins
  analogWriteFreq(PWM_FREQ);
  
  // Initialize motor control pins
  pinMode(PWMA, OUTPUT);
  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);
  pinMode(PWMB, OUTPUT);
  pinMode(STBY, OUTPUT);
  
  // Enable motor driver
  digitalWrite(STBY, HIGH);
  
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  pinMode(RGB_POWER_PIN, OUTPUT);
  digitalWrite(RGB_POWER_PIN, HIGH);
  pixels.begin();
  
  // Stop motors initially
  motors_setspeed(0, 0);
  
  Serial.println("Setup complete - Setting motors to half speed forward");
}

void loop() {
  // Set both motors to half speed forward
  motors_setspeed(128, 128);
  
  // Print status every second
  Serial.println("Motors running at half speed forward");
  delay(1000);
} 