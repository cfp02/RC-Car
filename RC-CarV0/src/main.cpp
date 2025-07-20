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

// Motor speed constants
#define MOTOR_MIN 0
#define MOTOR_MAX 255
#define PWM_FREQ 20000  // 20kHz PWM frequency
#define PWM_RES  8     // 8-bit resolution for PWM

// PWM Channels (ESP32 specific)
#define PWM_CHANNEL_A 0
#define PWM_CHANNEL_B 1

// BLE service and characteristic UUIDs (you can customize these)
#define SERVICE_UUID        "12345678-1234-1234-1234-123456789abc"
#define CHARACTERISTIC_UUID "87654321-4321-4321-4321-cba987654321"

// Flag to enable/disable service discovery
#define ENABLE_SERVICE_DISCOVERY true   // Set to true to try service discovery

// Logging levels
enum LogLevel {
    LOG_NONE = 0,
    LOG_ERROR = 1,
    LOG_WARN = 2,
    LOG_INFO = 3,
    LOG_DEBUG = 4,
    LOG_VERBOSE = 5
};

// Set your desired log level here
#define CURRENT_LOG_LEVEL LOG_INFO  // Change this to control logging

// Logging macros
#define LOG_ERROR(fmt, ...) if (CURRENT_LOG_LEVEL >= LOG_ERROR) { Serial.printf("[ERROR] " fmt "\n", ##__VA_ARGS__); }
#define LOG_WARN(fmt, ...)  if (CURRENT_LOG_LEVEL >= LOG_WARN)  { Serial.printf("[WARN]  " fmt "\n", ##__VA_ARGS__); }
#define LOG_INFO(fmt, ...)  if (CURRENT_LOG_LEVEL >= LOG_INFO)  { Serial.printf("[INFO]  " fmt "\n", ##__VA_ARGS__); }
#define LOG_DEBUG(fmt, ...) if (CURRENT_LOG_LEVEL >= LOG_DEBUG) { Serial.printf("[DEBUG] " fmt "\n", ##__VA_ARGS__); }
#define LOG_VERBOSE(fmt, ...) if (CURRENT_LOG_LEVEL >= LOG_VERBOSE) { Serial.printf("[VERBOSE] " fmt "\n", ##__VA_ARGS__); }

// BLE state management
enum BLEState {
    BLE_IDLE,
    BLE_SCANNING,
    BLE_CONNECTING,
    BLE_CONNECTED,
    BLE_DISCOVERING_SERVICES,
    BLE_READY
};

BLEState bleState = BLE_IDLE;
BLEScan* pBLEScan = nullptr;
BLEClient* pClient = nullptr;
BLERemoteService* pRemoteService = nullptr;
BLERemoteCharacteristic* pRemoteCharacteristic = nullptr;

unsigned long scanStartTime = 0;
unsigned long connectionStartTime = 0;
unsigned long lastReconnectAttempt = 0;
int connectionRetryCount = 0;
bool serviceDiscoveryStarted = false;
const unsigned long RECONNECT_INTERVAL = 10000; // 10 seconds
const unsigned long SCAN_DURATION = 5000; // 5 seconds
const unsigned long CONNECTION_TIMEOUT = 30000; // 30 seconds (increased)
const unsigned long SERVICE_DISCOVERY_TIMEOUT = 10000; // 10 seconds
const int MAX_CONNECTION_RETRIES = 3;

// Structure to store device information
struct DeviceInfo {
    std::string address;
    std::string name;
    int rssi;
    esp_ble_addr_type_t addressType;
    
    DeviceInfo(const std::string& addr, const std::string& devName, int signalStrength)
        : address(addr), name(devName), rssi(signalStrength), addressType(BLE_ADDR_TYPE_PUBLIC) {}
};

// Vector to store found devices
std::vector<DeviceInfo> foundDevices;

// Forward declarations
void motors_setspeed(int speedLeft, int speedRight);
void motorA(int speed);
void motorB(int speed);
void handleBLEState();
void startBLEScan();
void stopBLEScan();
void attemptConnection(const std::string& address);
bool discoverServices();
void cleanupBLEResources();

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

// Clean up BLE resources
void cleanupBLEResources() {
    // Clear remote pointers (these are managed by the BLE stack)
    pRemoteCharacteristic = nullptr;
    pRemoteService = nullptr;
    
    // Disconnect client if connected (as suggested)
    if (pClient != nullptr) {
        pClient->disconnect();
        delay(100); // Give time for disconnect to complete
        pClient = nullptr;
    }
    
    // Stop scan if active (don't delete - managed by BLE stack)
    if (pBLEScan != nullptr) {
        pBLEScan->stop();
        pBLEScan = nullptr;
    }
}

// Function to discover services and characteristics
bool discoverServices() {
    Serial.println("Starting service discovery...");
    bleState = BLE_DISCOVERING_SERVICES;
    
    // Try to get our specific service directly
    pRemoteService = pClient->getService(SERVICE_UUID);
    if (pRemoteService == nullptr) {
        Serial.printf("Failed to find service UUID: %s\n", SERVICE_UUID);
        // List available services for debugging
        std::map<std::string, BLERemoteService*>* services = pClient->getServices();
        if (services != nullptr) {
            Serial.printf("Available services (%d):\n", services->size());
            for (auto& service : *services) {
                Serial.printf("  %s\n", service.first.c_str());
            }
        }
        return false;
    }
    
    Serial.println("Found target service");
    
    // Try to get our specific characteristic directly
    pRemoteCharacteristic = pRemoteService->getCharacteristic(CHARACTERISTIC_UUID);
    if (pRemoteCharacteristic == nullptr) {
        Serial.printf("Failed to find characteristic UUID: %s\n", CHARACTERISTIC_UUID);
        // List available characteristics for debugging
        std::map<std::string, BLERemoteCharacteristic*>* characteristics = pRemoteService->getCharacteristics();
        if (characteristics != nullptr) {
            Serial.printf("Available characteristics (%d):\n", characteristics->size());
            for (auto& characteristic : *characteristics) {
                Serial.printf("  %s\n", characteristic.first.c_str());
            }
        }
        return false;
    }
    
    Serial.println("Found target characteristic");
    
    // Register for notifications
    if (pRemoteCharacteristic->canNotify()) {
        pRemoteCharacteristic->registerForNotify([](BLERemoteCharacteristic* pBLERemoteCharacteristic, 
                                                    uint8_t* pData, 
                                                    size_t length, 
                                                    bool isNotify) {
            // Print raw BLE data (DEBUG level)
            LOG_DEBUG("BLE data: ");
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
                    
                    LOG_DEBUG("Parsed values - X: %d, Y: %d", x, y);
                    
                    // Constrain joystick values to -100 to 100
                    x = constrain(x, -100, 100);
                    y = constrain(y, -100, 100);
                    
                    // Convert joystick to motor speeds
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
                    LOG_INFO("Joystick X:%d Y:%d -> Motors L:%d R:%d", x, y, leftSpeed, rightSpeed);
                    
                } catch (const std::exception& e) {
                    LOG_ERROR("Error parsing joystick data");
                    motors_setspeed(0, 0); // Stop motors on error
                }
            } else {
                // Fallback for other command formats
                if (command == "STOP") {
                    motors_setspeed(0, 0);
                    LOG_INFO("Motors stopped");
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
                        LOG_INFO("Motors: L=%d, R=%d", leftSpeed, rightSpeed);
                    }
                }
            }
        });
        Serial.println("Registered for notifications");
    } else {
        Serial.println("Characteristic does not support notifications!");
        return false;
    }
    
    bleState = BLE_READY;
    Serial.println("Service discovery completed successfully");
    return true;
}

// BLE scan callback
class MyAdvertisedDeviceCallbacks: public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice advertisedDevice) {
        // Get device info
        std::string deviceName = advertisedDevice.getName();
        std::string address = advertisedDevice.getAddress().toString();
        int rssi = advertisedDevice.getRSSI();
        esp_ble_addr_type_t addressType = advertisedDevice.getAddressType();
        
        // Print all devices for debugging (VERBOSE level)
        LOG_VERBOSE("Found device: %s (%s) RSSI: %d, Type: %d", 
                   deviceName.c_str(), address.c_str(), rssi, addressType);
        
        // Check if device name contains "ESP32C3" (case insensitive)
        if (deviceName.find("ESP32C3") != std::string::npos || 
            deviceName.find("esp32c3") != std::string::npos) {
            
            // Store device information with address type
            DeviceInfo deviceInfo(address, deviceName, rssi);
            deviceInfo.addressType = addressType; // Store address type
            
            // Check if device already exists in our list
            bool deviceExists = false;
            for (auto& existingDevice : foundDevices) {
                if (existingDevice.address == deviceInfo.address) {
                    // Update RSSI if this is a newer reading
                    existingDevice.rssi = rssi;
                    existingDevice.addressType = addressType;
                    deviceExists = true;
                    break;
                }
            }
            
            if (!deviceExists) {
                foundDevices.push_back(deviceInfo);
            }
            
            LOG_INFO("Found ESP32C3 device: %s (RSSI: %d, Type: %d)", 
                    deviceName.c_str(), rssi, addressType);
        }
    }
};

// BLE client callback
class MyClientCallbacks : public BLEClientCallbacks {
    void onConnect(BLEClient* pClient) {
        LOG_INFO("BLE connection established!");
        LOG_DEBUG("Changing state from CONNECTING to CONNECTED");
        bleState = BLE_CONNECTED;
        digitalWrite(LED_BUILTIN, HIGH);
        
        // Reset retry count on successful connection
        connectionRetryCount = 0;
        
        // Reset connection timer since we're now connected
        connectionStartTime = millis();
        
        LOG_DEBUG("onConnect callback completed successfully");
    }
    
    void onDisconnect(BLEClient* pClient) {
        LOG_WARN("BLE connection lost!");
        bleState = BLE_IDLE;
        digitalWrite(LED_BUILTIN, LOW);
        
        // Reset service discovery flag
        serviceDiscoveryStarted = false;
        
        // Clean up resources
        cleanupBLEResources();
        
        // Stop motors when disconnected
        motors_setspeed(0, 0);
    }
    
    void onConnectFail(BLEClient* pClient, esp_err_t reason) {
        LOG_ERROR("BLE connection failed with reason: %d", reason);
        bleState = BLE_IDLE;
        digitalWrite(LED_BUILTIN, LOW);
        
        // Clean up resources
        cleanupBLEResources();
        
        // Stop motors when connection fails
        motors_setspeed(0, 0);
        
        // Increment retry count
        connectionRetryCount++;
        if (connectionRetryCount >= MAX_CONNECTION_RETRIES) {
            LOG_WARN("Max connection retries reached, will rescan");
            connectionRetryCount = 0;
        }
    }
};

// Function to find the device with the strongest signal
std::string findStrongestSignal() {
    if (foundDevices.empty()) {
        return "";
    }
    
    // Sort devices by RSSI (highest RSSI = strongest signal = closest device)
    std::sort(foundDevices.begin(), foundDevices.end(), 
              [](const DeviceInfo& a, const DeviceInfo& b) {
                  return a.rssi > b.rssi;
              });
    
    Serial.printf("Strongest signal: %s (%s) (RSSI: %d)\n", 
                 foundDevices[0].name.c_str(),
                 foundDevices[0].address.c_str(), 
                 foundDevices[0].rssi);
    
    return foundDevices[0].address;
}

// Function to start BLE scanning
void startBLEScan() {
  if (bleState == BLE_IDLE) {
        Serial.println("Starting BLE scan for ESP32C3 controllers...");
        
        // Clean up any existing resources
        cleanupBLEResources();
        
        // Clear previous scan results
        foundDevices.clear();
        
        // Initialize BLE scan
        pBLEScan = BLEDevice::getScan();
        if (pBLEScan != nullptr) {
            pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
            pBLEScan->setActiveScan(true);
            pBLEScan->setInterval(1349);
            pBLEScan->setWindow(449);
            
            // Start scanning
            pBLEScan->start(SCAN_DURATION / 1000, false);
            bleState = BLE_SCANNING;
            scanStartTime = millis();
            Serial.println("BLE scan started successfully");
            
            // Visual feedback
            digitalWrite(LED_BUILTIN, HIGH);
            delay(100);
            digitalWrite(LED_BUILTIN, LOW);
        } else {
            Serial.println("Failed to get BLE scan object");
            bleState = BLE_IDLE;
        }
    }
}

// Function to stop BLE scanning and attempt connection
void stopBLEScan() {
    if (bleState == BLE_SCANNING && pBLEScan != nullptr) {
        Serial.println("Stopping BLE scan...");
        pBLEScan->stop();
        bleState = BLE_IDLE;
        
        // Wait for scan to fully stop (as suggested)
        delay(200);
        
        // Try to connect to the strongest signal
        std::string strongestAddress = findStrongestSignal();
        if (!strongestAddress.empty()) {
            attemptConnection(strongestAddress);
        } else {
            Serial.println("No ESP32C3 devices found");
        }
    }
}

// Function to attempt connection to a specific device
void attemptConnection(const std::string& address) {
    if (bleState == BLE_IDLE) {
        Serial.printf("Attempting to connect to: %s\n", address.c_str());
        
        // Find the device info to get the correct address type
        esp_ble_addr_type_t addressType = BLE_ADDR_TYPE_PUBLIC; // Default
        for (const auto& device : foundDevices) {
            if (device.address == address) {
                addressType = device.addressType;
                Serial.printf("Using address type: %d for device %s\n", addressType, address.c_str());
                break;
            }
        }
        
        // Create BLE client
        pClient = BLEDevice::createClient();
        if (pClient == nullptr) {
            Serial.println("Failed to create BLE client");
            return;
        }
        
        pClient->setClientCallbacks(new MyClientCallbacks());
        
        // Attempt connection with the correct address type
        BLEAddress bleAddress(address);
        Serial.printf("Connecting to address: %s with type: %d\n", bleAddress.toString().c_str(), addressType);
        
        if (pClient->connect(bleAddress, addressType)) {
            bleState = BLE_CONNECTING;
            connectionStartTime = millis();
            Serial.println("Connection attempt initiated successfully");
        } else {
            Serial.println("Failed to initiate connection");
            cleanupBLEResources();
        }
    }
}

// Function to handle BLE state machine
void handleBLEState() {
    unsigned long currentTime = millis();
    
    switch (bleState) {
        case BLE_SCANNING:
            // Check if scan time has elapsed
            if (currentTime - scanStartTime >= SCAN_DURATION) {
                stopBLEScan();
            }
            break;
            
        case BLE_IDLE:
            // Check if it's time to attempt reconnection
            if (currentTime - lastReconnectAttempt >= RECONNECT_INTERVAL) {
                lastReconnectAttempt = currentTime;
                startBLEScan();
            }
            break;
            
        case BLE_CONNECTING:
            // Connection attempt is in progress, wait for callback
            // The onConnect callback will change state to BLE_CONNECTED when successful
            // The onConnectFail callback will change state to BLE_IDLE if it fails
            static unsigned long lastConnectingDebug = 0;
            static unsigned long connectingStartTime = 0;
            
            if (connectingStartTime == 0) {
                connectingStartTime = currentTime;
            }
            
            if (currentTime - lastConnectingDebug >= 1000) {
                lastConnectingDebug = currentTime;
                Serial.printf("Still in CONNECTING state, waiting for callback... (elapsed: %lu ms)\n", 
                             currentTime - connectingStartTime);
            }
            
            // If we've been connecting for too long, something is wrong
            if (currentTime - connectingStartTime >= 15000) { // 15 seconds
                Serial.println("Connection callback timeout - checking if actually connected");
                if (pClient != nullptr && pClient->isConnected()) {
                    Serial.println("Client is actually connected - forcing state change");
                    bleState = BLE_CONNECTED; // Force the state change
                    connectionStartTime = millis(); // Reset timer
                } else {
                    Serial.println("Client is not connected - cleaning up");
                    cleanupBLEResources();
                    bleState = BLE_IDLE;
                }
                connectingStartTime = 0; // Reset for next time
            }
            break;
            
        case BLE_CONNECTED:
            // Start service discovery after connection is established
            if (!serviceDiscoveryStarted) {
                serviceDiscoveryStarted = true;
                connectionStartTime = millis(); // Reuse connection timer
                Serial.println("Starting service discovery timer...");
            } else if (millis() - connectionStartTime >= 1000) { // Wait 1 second
                serviceDiscoveryStarted = false;
                if (ENABLE_SERVICE_DISCOVERY) {
                    Serial.println("Starting service discovery...");
                    if (!discoverServices()) {
                        Serial.println("Service discovery failed - disconnecting");
                        if (pClient != nullptr) {
                            pClient->disconnect();
                        }
                    }
                } else {
                    // Skip service discovery and go directly to ready state
                    Serial.println("Skipping service discovery - connection ready");
                    bleState = BLE_READY;
                }
            }
            break;
            
        case BLE_DISCOVERING_SERVICES:
            // Service discovery in progress, check for timeout
            if (currentTime - connectionStartTime >= SERVICE_DISCOVERY_TIMEOUT) {
                Serial.println("Service discovery timeout - disconnecting");
                if (pClient != nullptr) {
                    pClient->disconnect();
                }
            }
            break;
            
        case BLE_READY:
            // Ready to receive data
            static unsigned long lastHeartbeat = 0;
            if (currentTime - lastHeartbeat >= 5000) {
                lastHeartbeat = currentTime;
                LOG_DEBUG("BLE connection is stable - ready to receive data");
            }
            break;
    }
}

void setup() {
    // Initialize serial communication
    Serial.begin(115200);
    LOG_INFO("XIAO ESP32S3 Car with BLE Client - Auto-Connect to Closest ESP32C3");
    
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
    
    // Initialize built-in LED
    pinMode(LED_BUILTIN, OUTPUT);
    
    // Stop motors initially
    motors_setspeed(0, 0);
    
    // Initialize BLE with longer delay
    LOG_INFO("Initializing BLE...");
    BLEDevice::init("ESP32S3-Car");
    
    delay(3000); // Longer delay for BLE initialization
    
    // Print our own BLE MAC address
    LOG_INFO("ESP32S3 MAC Address: %s", BLEDevice::getAddress().toString().c_str());
    
    LOG_INFO("Setup complete - Starting BLE scan for closest ESP32C3 controller");
    
    // Start initial BLE scan
    startBLEScan();
}

void loop() {
    unsigned long currentTime = millis();
    
    // Handle BLE state machine
    handleBLEState();
    
    // Motor control based on BLE connection
    if (bleState == BLE_READY) {
        // When ready, motors are controlled by BLE data
        // Blink LED slowly to show connection
        if (currentTime % 2000 < 1000) {
            digitalWrite(LED_BUILTIN, HIGH);
        } else {
            digitalWrite(LED_BUILTIN, LOW);
        }
    } else {
        // When not ready, stop motors and blink LED rapidly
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
        switch (bleState) {
            case BLE_IDLE:
                LOG_DEBUG("Status: Idle - waiting to reconnect");
                break;
            case BLE_SCANNING:
                LOG_DEBUG("Status: Scanning for ESP32C3 controllers...");
                break;
            case BLE_CONNECTING:
                LOG_DEBUG("Status: Connecting to controller...");
                break;
            case BLE_CONNECTED:
                LOG_DEBUG("Status: Connected - discovering services...");
                break;
            case BLE_DISCOVERING_SERVICES:
                LOG_DEBUG("Status: Discovering services...");
                break;
            case BLE_READY:
                LOG_DEBUG("Status: Ready - receiving controller data");
                break;
        }
    }
    
    delay(50); // Give BLE stack time to process and prevent watchdog issues
} 