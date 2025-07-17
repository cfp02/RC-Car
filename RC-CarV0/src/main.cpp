#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <vector>
#include <algorithm>

// Define pin for built-in LED
#define LED_BUILTIN 21

// Define pins for TB6612FNG Motor Driver (Using D0-D6 pins on ESP32S3)
#define PWMA    6   // (GPIO6)
#define AIN1    4   // (GPIO4)
#define AIN2    5   // (GPIO5)
#define BIN1    3   // (GPIO3)
#define BIN2    2   // (GPIO2)
#define PWMB    1   // (GPIO1)
// #define STBY    6   // (GPIO6)

// Motor speed constants
#define MOTOR_MIN 0
#define MOTOR_MAX 255
#define PWM_FREQ 20000  // 20kHz PWM frequency
#define PWM_RES  8     // 8-bit resolution for PWM

// PWM Channels (ESP32 specific)
#define PWM_CHANNEL_A 0
#define PWM_CHANNEL_B 1

// BLE variables
BLEScan* pBLEScan;
BLEClient* pClient;
bool bleConnected = false;
bool bleScanning = false;
unsigned long scanStartTime = 0;
unsigned long lastReconnectAttempt = 0;
const unsigned long RECONNECT_INTERVAL = 10000; // 10 seconds

// BLE service and characteristic UUIDs (you can customize these)
#define SERVICE_UUID        "12345678-1234-1234-1234-123456789abc"
#define CHARACTERISTIC_UUID "87654321-4321-4321-4321-cba987654321"

// BLE remote service and characteristic pointers
BLERemoteService* pRemoteService = nullptr;
BLERemoteCharacteristic* pRemoteCharacteristic = nullptr;

// Forward declarations
bool discoverServices();
void motors_setspeed(int speedLeft, int speedRight);
void motorA(int speed);
void motorB(int speed);

// Structure to store device information
struct DeviceInfo {
    std::string address;
    int rssi;
    
    // Constructor with parameters
    DeviceInfo(const std::string& addr, int signalStrength)
        : address(addr), rssi(signalStrength) {}
};

// Vector to store found devices
std::vector<DeviceInfo> foundDevices;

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
  ledcWrite(PWM_CHANNEL_A, abs(speed));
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
  ledcWrite(PWM_CHANNEL_B, abs(speed));
}

// Combined function to control both motors
void motors_setspeed(int speedLeft, int speedRight) {
  motorA(speedLeft);
  motorB(speedRight);
}

// Function to discover services and characteristics
bool discoverServices() {
    Serial.println("Discovering services...");
    
    // Get the service
    pRemoteService = pClient->getService(SERVICE_UUID);
    if (pRemoteService == nullptr) {
        Serial.print("Failed to find our service UUID: ");
        Serial.println(SERVICE_UUID);
        return false;
    }
    Serial.println("Found service");
    
    // Get the characteristic
    pRemoteCharacteristic = pRemoteService->getCharacteristic(CHARACTERISTIC_UUID);
    if (pRemoteCharacteristic == nullptr) {
        Serial.print("Failed to find our characteristic UUID: ");
        Serial.println(CHARACTERISTIC_UUID);
        return false;
    }
    Serial.println("Found characteristic");
    
    // Register for notifications
    if (pRemoteCharacteristic->canNotify()) {
        pRemoteCharacteristic->registerForNotify([](BLERemoteCharacteristic* pBLERemoteCharacteristic, 
                                                    uint8_t* pData, 
                                                    size_t length, 
                                                    bool isNotify) {
            Serial.print("Received command: ");
            for (int i = 0; i < length; i++) {
                Serial.print((char)pData[i]);
            }
            Serial.println();
            
            // Parse joystick commands (format: "X:Y" for joystick position)
            std::string command((char*)pData, length);
            
            // Find the colon separator
            size_t colonPos = command.find(":");
            if (colonPos != std::string::npos) {
                try {
                    // Parse X and Y values
                    int x = std::stoi(command.substr(0, colonPos));
                    int y = std::stoi(command.substr(colonPos + 1));
                    
                    // Constrain joystick values to -100 to 100
                    x = constrain(x, -100, 100);
                    y = constrain(y, -100, 100);
                    
                    // Convert joystick to motor speeds
                    // X controls left/right (steering)
                    // Y controls forward/backward (throttle)
                    
                    int leftSpeed = 0;
                    int rightSpeed = 0;
                    
                    // Calculate motor speeds based on joystick position
                    if (abs(x) < 10 && abs(y) < 10) {
                        // Dead zone - stop motors
                        leftSpeed = 0;
                        rightSpeed = 0;
                    } else {
                        // Convert joystick to motor speeds
                        // Y controls forward/backward
                        int throttle = y;
                        
                        // X controls left/right steering
                        int steering = x;
                        
                        // Calculate left and right motor speeds
                        leftSpeed = throttle + steering;
                        rightSpeed = throttle - steering;
                        
                        // Constrain to motor limits
                        leftSpeed = constrain(leftSpeed, -255, 255);
                        rightSpeed = constrain(rightSpeed, -255, 255);
                    }
                    
                    // Apply motor speeds
                    motors_setspeed(leftSpeed, rightSpeed);
                    Serial.printf("Joystick X:%d Y:%d -> Motors L:%d R:%d\n", x, y, leftSpeed, rightSpeed);
                    
                } catch (const std::exception& e) {
                    Serial.println("Error parsing joystick data");
                    motors_setspeed(0, 0); // Stop motors on error
                }
            } else {
                // Fallback for other command formats
                if (command == "STOP") {
                    motors_setspeed(0, 0);
                    Serial.println("Motors stopped");
                } else if (command.find("L:") != std::string::npos && command.find("R:") != std::string::npos) {
                    // Parse left and right speeds (legacy format)
                    size_t lPos = command.find("L:");
                    size_t rPos = command.find("R:");
                    size_t commaPos = command.find(",");
                    
                    if (lPos != std::string::npos && rPos != std::string::npos && commaPos != std::string::npos) {
                        int leftSpeed = std::stoi(command.substr(lPos + 2, commaPos - lPos - 2));
                        int rightSpeed = std::stoi(command.substr(rPos + 2));
                        
                        // Constrain speeds
                        leftSpeed = constrain(leftSpeed, -255, 255);
                        rightSpeed = constrain(rightSpeed, -255, 255);
                        
                        motors_setspeed(leftSpeed, rightSpeed);
                        Serial.printf("Motors: L=%d, R=%d\n", leftSpeed, rightSpeed);
                    }
                }
            }
        });
        Serial.println("Registered for notifications");
    }
    
    return true;
}

// BLE scan callback
class MyAdvertisedDeviceCallbacks: public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice advertisedDevice) {
        // Check if device name contains "ESP32C3" (case insensitive)
        std::string deviceName = advertisedDevice.getName();
        if (deviceName.find("ESP32C3") != std::string::npos || 
            deviceName.find("esp32c3") != std::string::npos) {
            
            // Get RSSI value
            int rssi = advertisedDevice.getRSSI();
            std::string address = advertisedDevice.getAddress().toString();
            
            // Store device information using constructor
            DeviceInfo deviceInfo(address, rssi);
            
            // Check if device already exists in our list
            bool deviceExists = false;
            for (auto& existingDevice : foundDevices) {
                if (existingDevice.address == deviceInfo.address) {
                    // Update RSSI if this is a newer reading
                    existingDevice.rssi = rssi;
                    deviceExists = true;
                    break;
                }
            }
            
            if (!deviceExists) {
                foundDevices.push_back(deviceInfo);
            }
            
            Serial.printf("Found ESP32C3 device: %s (RSSI: %d)\n", 
                         deviceName.c_str(), rssi);
        }
    }
};

// BLE client callback
class MyClientCallbacks : public BLEClientCallbacks {
    void onConnect(BLEClient* pClient) {
        bleConnected = true;
        Serial.println("Connected to controller!");
        digitalWrite(LED_BUILTIN, HIGH); // Solid LED when connected
        
        // Stop advertising since we're now connected
        BLEDevice::stopAdvertising();
        Serial.println("Stopped advertising - now connected to controller");
        
        // Discover services and characteristics
        if (discoverServices()) {
            Serial.println("Successfully discovered services and characteristics");
        } else {
            Serial.println("Failed to discover services - disconnecting");
            pClient->disconnect();
        }
    }
    
    void onDisconnect(BLEClient* pClient) {
        bleConnected = false;
        Serial.println("Disconnected from controller!");
        digitalWrite(LED_BUILTIN, LOW);
        
        // Clear remote pointers
        pRemoteService = nullptr;
        pRemoteCharacteristic = nullptr;
        
        // Restart advertising since we're no longer connected
        BLEDevice::startAdvertising();
        Serial.println("Restarted advertising - waiting for new connection");
    }
};

// Function to find the device with the strongest signal
std::string findStrongestSignal() {
    if (foundDevices.empty()) {
        return ""; // Return empty string for no devices
    }
    
    // Sort devices by RSSI (highest RSSI = strongest signal = closest device)
    std::sort(foundDevices.begin(), foundDevices.end(), 
              [](const DeviceInfo& a, const DeviceInfo& b) {
                  return a.rssi > b.rssi;
              });
    
    // Return the device with the strongest signal
    Serial.printf("Strongest signal: %s (RSSI: %d)\n", 
                 foundDevices[0].address.c_str(), foundDevices[0].rssi);
    
    return foundDevices[0].address;
}

// Function to start BLE scanning
void startBLEScan() {
    if (!bleScanning && !bleConnected) {
        Serial.println("Starting BLE scan for ESP32C3 controllers...");
        foundDevices.clear(); // Clear previous scan results
        pBLEScan->start(5, false); // Scan for 5 seconds
        bleScanning = true;
        scanStartTime = millis();
        digitalWrite(LED_BUILTIN, HIGH);
        delay(100);
        digitalWrite(LED_BUILTIN, LOW);
    }
}

// Function to stop BLE scanning and attempt connection
void stopBLEScan() {
    if (bleScanning) {
        pBLEScan->stop();
        bleScanning = false;
        Serial.println("BLE scan stopped");
        
        // Try to connect to the strongest signal
        std::string strongestAddress = findStrongestSignal();
        if (!strongestAddress.empty() && !bleConnected) {
            Serial.printf("Attempting to connect to: %s\n", strongestAddress.c_str());
            BLEAddress address(strongestAddress);
            pClient->connect(address);
        } else if (strongestAddress.empty()) {
            Serial.println("No ESP32C3 devices found");
        }
    }
}

void setup() {
  // Initialize serial communication
  Serial.begin(115200);
  Serial.println("XIAO ESP32S3 Car with BLE Client - Auto-Connect to Closest ESP32C3");
  
  // Setup PWM channels for motor control (ESP32 specific)
  ledcSetup(PWM_CHANNEL_A, PWM_FREQ, PWM_RES);
  ledcSetup(PWM_CHANNEL_B, PWM_FREQ, PWM_RES);
  ledcAttachPin(PWMA, PWM_CHANNEL_A);
  ledcAttachPin(PWMB, PWM_CHANNEL_B);
  
  // Initialize motor control pins
  pinMode(AIN1, OUTPUT);
  pinMode(AIN2, OUTPUT);
  pinMode(BIN1, OUTPUT);
  pinMode(BIN2, OUTPUT);
  // pinMode(STBY, OUTPUT);
  
  // Enable motor driver
  // digitalWrite(STBY, HIGH);
  
  // Initialize built-in LED
  pinMode(LED_BUILTIN, OUTPUT);
  
  // Stop motors initially
  motors_setspeed(0, 0);
  
  // Initialize BLE
  BLEDevice::init("ESP32S3-Car");
  
  delay(2000);
  
  // Print our own BLE MAC address
  Serial.print("ESP32S3 MAC Address: ");
  Serial.println(BLEDevice::getAddress().toString().c_str());
  
  // Start advertising until we connect to a controller
  BLEDevice::startAdvertising();
  Serial.println("Started advertising as 'ESP32S3-Car'");
  
  pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
  pBLEScan->setActiveScan(true);
  pBLEScan->setInterval(1349);
  pBLEScan->setWindow(449);
  
  pClient = BLEDevice::createClient();
  pClient->setClientCallbacks(new MyClientCallbacks());
  
  Serial.println("Setup complete - Starting BLE scan for closest ESP32C3 controller");
  
  // Start initial BLE scan
  startBLEScan();
}

void loop() {
  unsigned long currentTime = millis();
  
  // Handle BLE scanning completion
  if (bleScanning && (currentTime - scanStartTime >= 5000)) {
    stopBLEScan();
  }
  
  // Auto-reconnect logic
  if (!bleConnected && !bleScanning && (currentTime - lastReconnectAttempt >= RECONNECT_INTERVAL)) {
    lastReconnectAttempt = currentTime;
    startBLEScan();
  }
  
  // Motor control based on BLE connection
  if (bleConnected) {
    // When connected, you can add motor control logic here
    // For now, just keep motors stopped
    motors_setspeed(0, 0);
    
    // Blink LED slowly to show connection
    if (currentTime % 2000 < 1000) {
      digitalWrite(LED_BUILTIN, HIGH);
    } else {
      digitalWrite(LED_BUILTIN, LOW);
    }
  } else {
    // When not connected, stop motors and blink LED rapidly
    motors_setspeed(0, 0);
    if (currentTime % 500 < 250) {
      digitalWrite(LED_BUILTIN, HIGH);
    } else {
      digitalWrite(LED_BUILTIN, LOW);
    }
  }
  
  // Print status every 5 seconds
  static unsigned long lastStatusPrint = 0;
  if (currentTime - lastStatusPrint >= 5000) {
    lastStatusPrint = currentTime;
    if (bleConnected) {
      Serial.println("Status: Connected to controller");
    } else if (bleScanning) {
      Serial.println("Status: Scanning for ESP32C3 controllers...");
    } else {
      Serial.println("Status: Disconnected - will retry in 10s");
    }
  }
  
  delay(10); // Small delay to prevent watchdog issues
} 