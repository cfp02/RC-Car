#include <Arduino.h>

// ==========================
// Pin Definitions
// ==========================
const int DRIVE_RPWM = 0;   // Drive motor forward PWM
const int DRIVE_LPWM = 1;   // Drive motor reverse PWM
const int DRIVE_EN    = 3;   // Drive motor enable

const int STEER_PWMA = 21;  // Steering motor PWM
const int STEER_AIN1 = 10;   // Steering direction pin 1
const int STEER_AIN2 = 20;   // Steering direction pin 2

// Unused TB6612FNG Channel B (set low to prevent floating)
const int STEER_BIN1 = 9;
const int STEER_BIN2 = 8;
const int STEER_PWMB = 7;

// ==========================
// Constants
// ==========================
const int PWM_MAX = 255;
const int PERCENT_MIN = -100;
const int PERCENT_MAX = 100;
const float RAMP_RATE_PERCENT_PER_MS = 0.1;  // 10% per 0.1s
const unsigned long RAMP_UPDATE_INTERVAL = 10;  // Update every 10ms

// Max speed limits (for future web interface configuration)
int maxDrivePercent = 100;   // Max drive speed percentage
int maxSteerPercent = 100;   // Max steering speed percentage

// Test mode configuration
const bool ENABLE_TEST_MODE = true;
const int TEST_DELAY = 1500;
const int TEST_DRIVE_PERCENT = 30;
const int TEST_STEER_PERCENT = 50;

// ==========================
// Global State
// ==========================
int driveTargetPercent = 0;
float driveCurrentPercent = 0.0;
unsigned long lastRampUpdate = 0;

// ==========================
// Function Declarations
// ==========================
void initializeMotors();
void updateDriveMotorRamp();
void setDriveMotor(int percent);
void setSteerMotor(int percent);
void stopAllMotors();
void delayWithRamp(unsigned long ms);
void runTestSequence();

// ==========================
// Setup
// ==========================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("RC Car Initializing...");

  initializeMotors();
  
  driveTargetPercent = 0;
  driveCurrentPercent = 0.0;
  lastRampUpdate = millis();
  
  Serial.println("RC Car Ready!\n");
}

// ==========================
// Main Loop
// ==========================
void loop() {
  updateDriveMotorRamp();
  
  if (ENABLE_TEST_MODE) {
    runTestSequence();
  }
  // Future: WiFi/web control will go here
}

// ==========================
// Motor Initialization
// ==========================
void initializeMotors() {
  // Drive motor (BTS7960)
  pinMode(DRIVE_RPWM, OUTPUT);
  pinMode(DRIVE_LPWM, OUTPUT);
  pinMode(DRIVE_EN, OUTPUT);
  digitalWrite(DRIVE_EN, HIGH);

  // Steering motor (TB6612FNG Channel A)
  pinMode(STEER_PWMA, OUTPUT);
  pinMode(STEER_AIN1, OUTPUT);
  pinMode(STEER_AIN2, OUTPUT);

  // Unused Channel B (prevent floating)
  pinMode(STEER_BIN1, OUTPUT);
  pinMode(STEER_BIN2, OUTPUT);
  pinMode(STEER_PWMB, OUTPUT);
  digitalWrite(STEER_BIN1, LOW);
  digitalWrite(STEER_BIN2, LOW);
  digitalWrite(STEER_PWMB, LOW);

  stopAllMotors();
}

// ==========================
// Motor Control
// ==========================

// Set drive motor target speed (percent: -100 to 100)
// Speed is limited by maxDrivePercent and ramped smoothly
void setDriveMotor(int percent) {
  percent = constrain(percent, -maxDrivePercent, maxDrivePercent);
  driveTargetPercent = constrain(percent, PERCENT_MIN, PERCENT_MAX);
}

// Set steering motor speed (percent: -100 to 100)
// Speed is limited by maxSteerPercent
void setSteerMotor(int percent) {
  percent = constrain(percent, -maxSteerPercent, maxSteerPercent);
  percent = constrain(percent, PERCENT_MIN, PERCENT_MAX);
  
  int pwmValue = percentToPWM(abs(percent));
  
  if (percent > 0) {
    digitalWrite(STEER_AIN1, HIGH);
    digitalWrite(STEER_AIN2, LOW);
    analogWrite(STEER_PWMA, pwmValue);
  } else if (percent < 0) {
    digitalWrite(STEER_AIN1, LOW);
    digitalWrite(STEER_AIN2, HIGH);
    analogWrite(STEER_PWMA, pwmValue);
  } else {
    digitalWrite(STEER_AIN1, LOW);
    digitalWrite(STEER_AIN2, LOW);
    analogWrite(STEER_PWMA, 0);
  }
}

// Update drive motor with smooth ramping (call frequently in loop)
void updateDriveMotorRamp() {
  unsigned long currentTime = millis();
  
  if (currentTime - lastRampUpdate < RAMP_UPDATE_INTERVAL) {
    return;
  }
  
  unsigned long elapsed = currentTime - lastRampUpdate;
  lastRampUpdate = currentTime;
  
  // Calculate ramp step
  float changeAmount = RAMP_RATE_PERCENT_PER_MS * elapsed;
  
  // Ramp toward target
  if (driveCurrentPercent < driveTargetPercent) {
    driveCurrentPercent = min(driveCurrentPercent + changeAmount, (float)driveTargetPercent);
  } else if (driveCurrentPercent > driveTargetPercent) {
    driveCurrentPercent = max(driveCurrentPercent - changeAmount, (float)driveTargetPercent);
  }
  
  driveCurrentPercent = constrain(driveCurrentPercent, PERCENT_MIN, PERCENT_MAX);
  
  // Apply to motor
  int currentPercentInt = (int)round(driveCurrentPercent);
  int pwmValue = percentToPWM(abs(currentPercentInt));
  
  if (currentPercentInt > 0) {
    analogWrite(DRIVE_RPWM, pwmValue);
    analogWrite(DRIVE_LPWM, 0);
  } else if (currentPercentInt < 0) {
    analogWrite(DRIVE_RPWM, 0);
    analogWrite(DRIVE_LPWM, pwmValue);
  } else {
    analogWrite(DRIVE_RPWM, 0);
    analogWrite(DRIVE_LPWM, 0);
  }
}

// Convert percentage (0-100) to PWM value (0-255)
int percentToPWM(int percent) {
  return map(percent, 0, 100, 0, PWM_MAX);
}

// Stop all motors
void stopAllMotors() {
  setDriveMotor(0);
  setSteerMotor(0);
}

// ==========================
// Utility Functions
// ==========================

// Non-blocking delay that continues updating motor ramp
void delayWithRamp(unsigned long ms) {
  unsigned long startTime = millis();
  while (millis() - startTime < ms) {
    updateDriveMotorRamp();
    delay(1);
  }
}

// ==========================
// Test Sequence (for development)
// ==========================
void runTestSequence() {
  Serial.println("Test 1: Steering LEFT");
  setSteerMotor(TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  setSteerMotor(0);
  delayWithRamp(500);

  Serial.println("Test 2: Steering RIGHT");
  setSteerMotor(-TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  setSteerMotor(0);
  delayWithRamp(500);

  Serial.println("Test 3: Steering CENTER");
  setSteerMotor(0);
  delayWithRamp(500);

  Serial.println("Test 4: Drive motor FORWARD");
  setDriveMotor(TEST_DRIVE_PERCENT);
  delayWithRamp(TEST_DELAY);
  setDriveMotor(0);
  delayWithRamp(500);

  Serial.println("Test 5: Drive motor REVERSE");
  setDriveMotor(-TEST_DRIVE_PERCENT);
  delayWithRamp(TEST_DELAY);
  setDriveMotor(0);
  delayWithRamp(500);

  Serial.println("Test 6: Forward + Left turn");
  setDriveMotor(TEST_DRIVE_PERCENT);
  setSteerMotor(TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  stopAllMotors();
  delayWithRamp(1000);

  Serial.println("Test 7: Forward + Right turn");
  setDriveMotor(TEST_DRIVE_PERCENT);
  setSteerMotor(-TEST_STEER_PERCENT);
  delayWithRamp(TEST_DELAY);
  stopAllMotors();
  delayWithRamp(1000);

  Serial.println("\nTest sequence complete. Restarting...\n");
  delayWithRamp(2000);
}
