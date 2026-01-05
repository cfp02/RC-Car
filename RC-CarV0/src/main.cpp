#include <Arduino.h>

// ==========================
// Pin Definitions
// ==========================

// BTS7960 Driver - Drive Motor (Back Motor)
const int DRIVE_RPWM = 0;   // Forward PWM
const int DRIVE_LPWM = 1;   // Reverse PWM
const int DRIVE_EN    = 3;   // Enable pin

// TB6612FNG Driver - Steering Motor
const int STEER_PWMA = 21;  // PWM speed control
const int STEER_AIN1 = 10;  // Direction pin 1
const int STEER_AIN2 = 20;  // Direction pin 2

// TB6612FNG Channel B (Unused - set to prevent floating)
const int STEER_BIN1 = 9;
const int STEER_BIN2 = 8;
const int STEER_PWMB = 7;

// ==========================
// Constants
// ==========================
const int PWM_MAX = 255;
const int PERCENT_MIN = -100;
const int PERCENT_MAX = 100;
const int TEST_DELAY = 1500;  // Delay between test movements (ms)
const int TEST_DRIVE_PERCENT = 30;    // Test speed percentage (-100 to 100)
const int TEST_STEER_PERCENT = 50;    // Test speed percentage (-100 to 100)

// Drive motor smooth acceleration constants
const float RAMP_RATE_PERCENT_PER_MS = 0.1;  // 10% per 0.1s = 10% per 100ms = 0.1% per ms
const unsigned long RAMP_UPDATE_INTERVAL = 10;  // Update every 10ms

// ==========================
// Global Variables
// ==========================
int driveTargetPercent = 0;      // Target speed for drive motor
float driveCurrentPercent = 0.0;  // Current speed for drive motor (float for smooth ramping)
unsigned long lastRampUpdate = 0; // Last time we updated the ramp

// ==========================
// Function Declarations
// ==========================
void moveDriveMotor(int percent);
void moveSteerMotor(int percent);
void stopAllMotors();
void updateDriveMotorRamp();
void delayWithRamp(unsigned long ms);

// ==========================
// Setup
// ==========================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("RC Car Motor Test Starting...");

  // Initialize drive motor (BTS7960)
  pinMode(DRIVE_RPWM, OUTPUT);
  pinMode(DRIVE_LPWM, OUTPUT);
  pinMode(DRIVE_EN, OUTPUT);
  digitalWrite(DRIVE_EN, HIGH);  // Enable driver

  // Initialize steering motor (TB6612FNG Channel A)
  pinMode(STEER_PWMA, OUTPUT);
  pinMode(STEER_AIN1, OUTPUT);
  pinMode(STEER_AIN2, OUTPUT);

  // Initialize unused Channel B pins (prevent floating)
  pinMode(STEER_BIN1, OUTPUT);
  pinMode(STEER_BIN2, OUTPUT);
  pinMode(STEER_PWMB, OUTPUT);
  digitalWrite(STEER_BIN1, LOW);
  digitalWrite(STEER_BIN2, LOW);
  digitalWrite(STEER_PWMB, LOW);

  // Start with all motors stopped
  stopAllMotors();
  driveTargetPercent = 0;
  driveCurrentPercent = 0.0;
  lastRampUpdate = millis();
  Serial.println("Motors initialized. Starting test sequence...\n");
}

// ==========================
// Helper: Non-blocking delay that still updates ramp
// ==========================
void delayWithRamp(unsigned long ms) {
  unsigned long startTime = millis();
  while (millis() - startTime < ms) {
    updateDriveMotorRamp();
    delay(1);  // Small delay to prevent CPU spinning
  }
}

// ==========================
// Main Loop - Test Sequence
// ==========================
void loop() {
  // Test 1: Steering motor - Left
  Serial.println("Test 1: Steering LEFT");
  moveSteerMotor(TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  moveSteerMotor(0);
  delayWithRamp(500);

  // Test 2: Steering motor - Right
  Serial.println("Test 2: Steering RIGHT");
  moveSteerMotor(-TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  moveSteerMotor(0);
  delayWithRamp(500);

  // Test 3: Steering motor - Center
  Serial.println("Test 3: Steering CENTER");
  moveSteerMotor(0);
  delayWithRamp(500);

  // Test 4: Drive motor - Forward
  Serial.println("Test 4: Drive motor FORWARD");
  moveDriveMotor(TEST_DRIVE_PERCENT);
  delayWithRamp(TEST_DELAY);
  moveDriveMotor(0);
  delayWithRamp(500);

  // Test 5: Drive motor - Reverse
  Serial.println("Test 5: Drive motor REVERSE");
  moveDriveMotor(-TEST_DRIVE_PERCENT);
  delayWithRamp(TEST_DELAY);
  moveDriveMotor(0);
  delayWithRamp(500);

  // Test 6: Combined - Forward with left turn
  Serial.println("Test 6: Forward + Left turn");
  moveDriveMotor(TEST_DRIVE_PERCENT);
  moveSteerMotor(TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  stopAllMotors();
  delayWithRamp(1000);

  // Test 7: Combined - Forward with right turn
  Serial.println("Test 7: Forward + Right turn");
  moveDriveMotor(TEST_DRIVE_PERCENT);
  moveSteerMotor(-TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  stopAllMotors();
  delayWithRamp(1000);

  Serial.println("\nTest sequence complete. Restarting...\n");
  delayWithRamp(2000);
}

// ==========================
// Motor Control Functions
// ==========================

// Control drive motor (BTS7960) - percent: -100 to 100
// Sets target speed immediately (no queuing), ramping happens in updateDriveMotorRamp()
void moveDriveMotor(int percent) {
  // Immediately update target (no queuing/buffering)
  driveTargetPercent = constrain(percent, PERCENT_MIN, PERCENT_MAX);
}

// Update drive motor with smooth ramping (call this frequently in loop)
void updateDriveMotorRamp() {
  unsigned long currentTime = millis();
  
  // Only update at specified interval
  if (currentTime - lastRampUpdate < RAMP_UPDATE_INTERVAL) {
    return;
  }
  
  unsigned long elapsed = currentTime - lastRampUpdate;
  lastRampUpdate = currentTime;
  
  // Calculate how much to change (percent per ms * elapsed ms)
  float changeAmount = RAMP_RATE_PERCENT_PER_MS * elapsed;
  
  // Ramp toward target
  if (driveCurrentPercent < driveTargetPercent) {
    // Need to increase
    driveCurrentPercent += changeAmount;
    if (driveCurrentPercent > driveTargetPercent) {
      driveCurrentPercent = driveTargetPercent;
    }
  } else if (driveCurrentPercent > driveTargetPercent) {
    // Need to decrease
    driveCurrentPercent -= changeAmount;
    if (driveCurrentPercent < driveTargetPercent) {
      driveCurrentPercent = driveTargetPercent;
    }
  }
  
  // Clamp to valid range
  driveCurrentPercent = constrain(driveCurrentPercent, PERCENT_MIN, PERCENT_MAX);
  
  // Convert current percentage to PWM and apply to motor
  int currentPercentInt = (int)round(driveCurrentPercent);
  int pwmValue = map(abs(currentPercentInt), 0, 100, 0, PWM_MAX);
  
  if (currentPercentInt > 0) {
    // Forward
    analogWrite(DRIVE_RPWM, pwmValue);
    analogWrite(DRIVE_LPWM, 0);
  } else if (currentPercentInt < 0) {
    // Reverse
    analogWrite(DRIVE_RPWM, 0);
    analogWrite(DRIVE_LPWM, pwmValue);
  } else {
    // Stop
    analogWrite(DRIVE_RPWM, 0);
    analogWrite(DRIVE_LPWM, 0);
  }
}

// Control steering motor (TB6612FNG) - percent: -100 to 100
// Positive = one direction, Negative = opposite direction
void moveSteerMotor(int percent) {
  percent = constrain(percent, PERCENT_MIN, PERCENT_MAX);
  
  // Convert percentage to PWM value (0-255)
  int pwmValue = map(abs(percent), 0, 100, 0, PWM_MAX);

  if (percent > 0) {
    // Direction 1: AIN1 HIGH, AIN2 LOW
    digitalWrite(STEER_AIN1, HIGH);
    digitalWrite(STEER_AIN2, LOW);
    analogWrite(STEER_PWMA, pwmValue);
  } else if (percent < 0) {
    // Direction 2: AIN1 LOW, AIN2 HIGH
    digitalWrite(STEER_AIN1, LOW);
    digitalWrite(STEER_AIN2, HIGH);
    analogWrite(STEER_PWMA, pwmValue);
  } else {
    // Stop (short brake)
    digitalWrite(STEER_AIN1, LOW);
    digitalWrite(STEER_AIN2, LOW);
    analogWrite(STEER_PWMA, 0);
  }
}

// Stop all motors
void stopAllMotors() {
  moveDriveMotor(0);
  moveSteerMotor(0);
}