#include <Arduino.h>
#include <BLEDevice.h>
#include <BLEUtils.h>
#include <BLEServer.h>
#include <time.h>

// UUIDs for BLE service and characteristics
#define UUID_SERVICE_RC_CAR        "12345678-1234-5678-1234-56789abcdef0"
#define UUID_CHARACTERISTIC_CONTROL "12345678-1234-5678-1234-56789abcdef1"
#define UUID_CHARACTERISTIC_TELEMETRY "12345678-1234-5678-1234-56789abcdef2"

// Global variables
BLEServer *pServer = nullptr;
BLECharacteristic *pControlCharacteristic = nullptr;
BLECharacteristic *pTelemetryCharacteristic = nullptr;
bool deviceConnected = false;

// Callbacks for BLE connection state
class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) override {
        deviceConnected = true;
        Serial.println("Controller Connected!");
    }
    void onDisconnect(BLEServer* pServer) override {
        deviceConnected = false;
        Serial.println("Controller Disconnected!");
        BLEDevice::startAdvertising();  // Restart advertising
    }
};

// Callback for receiving control commands
class ControlCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* pCharacteristic) override {
        std::string command = pCharacteristic->getValue();
        if (command.length() > 0) {
            Serial.print("Received Command: ");
            Serial.println(command.c_str());

            // Example control logic
            if (command == "F") Serial.println("Move Forward");
            else if (command == "B") Serial.println("Move Backward");
            else if (command == "L") Serial.println("Turn Left");
            else if (command == "R") Serial.println("Turn Right");
        }
    }
};

void setup() {
    Serial.begin(115200);
    Serial.println("Starting Serial monitor");
    BLEDevice::init("ESP32_RC_CAR");

    // Create BLE server
    pServer = BLEDevice::createServer();
    pServer->setCallbacks(new ServerCallbacks());

    // Create BLE service
    BLEService *pService = pServer->createService(UUID_SERVICE_RC_CAR);

    // Create BLE characteristic for control input
    pControlCharacteristic = pService->createCharacteristic(
        UUID_CHARACTERISTIC_CONTROL,
        BLECharacteristic::PROPERTY_WRITE
    );
    pControlCharacteristic->setCallbacks(new ControlCallbacks());

    // Create BLE characteristic for telemetry (notify)
    pTelemetryCharacteristic = pService->createCharacteristic(
        UUID_CHARACTERISTIC_TELEMETRY,
        BLECharacteristic::PROPERTY_NOTIFY
    );

    // Start service
    pService->start();
    BLEAdvertising *pAdvertising = BLEDevice::getAdvertising();
    pAdvertising->addServiceUUID(UUID_SERVICE_RC_CAR);
    pAdvertising->setScanResponse(false);
    pAdvertising->setMinPreferred(0x06);
    BLEDevice::startAdvertising();

    delay(2000);

    Serial.println("BLE RC Car Ready, waiting for connection...");
}

void loop() {
    if (deviceConnected) {
        // Send telemetry data every 2 seconds
        static unsigned long lastTelemetryUpdate = 0;
        if (millis() - lastTelemetryUpdate > 2000) {
            lastTelemetryUpdate = millis();
            String telemetryData = "Battery: 80%, Speed: 1.2m/s";
            pTelemetryCharacteristic->setValue(telemetryData.c_str());
            pTelemetryCharacteristic->notify();
            Serial.println("Sent Telemetry: " + telemetryData);
        }
    }
    delay(100);
}
