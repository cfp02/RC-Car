#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>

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

// WiFi Configuration
const char* WIFI_SSID = "HalfDomeInSnow";      // Change to your WiFi network name
const char* WIFI_PASSWORD = "YosemiteChristmas2013";  // Change to your WiFi password
const int WEB_SERVER_PORT = 80;

// Max speed limits (configurable via web interface)
int maxDrivePercent = 100;   // Max drive speed percentage
int maxSteerPercent = 100;   // Max steering speed percentage

// Test mode configuration
const bool ENABLE_TEST_MODE = false;  // Disable when using web control
const int TEST_DELAY = 1500;
const int TEST_DRIVE_PERCENT = 30;
const int TEST_STEER_PERCENT = 50;

// ==========================
// Global State
// ==========================
int driveTargetPercent = 0;
float driveCurrentPercent = 0.0;
unsigned long lastRampUpdate = 0;

WebServer server(WEB_SERVER_PORT);

// ==========================
// Function Declarations
// ==========================
void initializeMotors();
void initializeWiFi();
void updateDriveMotorRamp();
void setDriveMotor(int percent);
void setSteerMotor(int percent);
void stopAllMotors();
int percentToPWM(int percent);
void delayWithRamp(unsigned long ms);
void runTestSequence();
void handleRoot();
void handleControl();
void handleConfig();
void handleNotFound();
String getHTMLPage();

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
  
  initializeWiFi();
  
  Serial.println("RC Car Ready!\n");
}

// ==========================
// Main Loop
// ==========================
void loop() {
  updateDriveMotorRamp();
  server.handleClient();  // Handle web server requests
  
  if (ENABLE_TEST_MODE) {
    runTestSequence();
  }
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
// WiFi & Web Server
// ==========================

void initializeWiFi() {
  Serial.print("Connecting to WiFi: ");
  Serial.println(WIFI_SSID);
  
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nWiFi connected!");
    Serial.print("IP address: ");
    Serial.println(WiFi.localIP());
    Serial.print("Open http://");
    Serial.print(WiFi.localIP());
    Serial.println(" in your browser");
  } else {
    Serial.println("\nWiFi connection failed!");
    Serial.println("Starting Access Point mode...");
    WiFi.mode(WIFI_AP);
    WiFi.softAP("RC-Car", "12345678");  // AP name and password
    Serial.print("AP IP address: ");
    Serial.println(WiFi.softAPIP());
  }
  
  // Set up web server routes
  server.on("/", handleRoot);
  server.on("/control", handleControl);
  server.on("/config", handleConfig);
  server.onNotFound(handleNotFound);
  
  server.begin();
  Serial.println("Web server started");
}

void handleRoot() {
  server.send(200, "text/html", getHTMLPage());
}

void handleControl() {
  if (server.hasArg("drive") && server.hasArg("steer")) {
    // Get joystick values (-100 to 100)
    int joystickDrive = server.arg("drive").toInt();
    int joystickSteer = server.arg("steer").toInt();
    
    // Map joystick range (-100 to 100) to actual speed range
    // Example: if maxDrivePercent = 30, joystick -100 maps to -30, joystick 100 maps to 30
    int drivePercent = map(joystickDrive, -100, 100, -maxDrivePercent, maxDrivePercent);
    int steerPercent = map(joystickSteer, -100, 100, -maxSteerPercent, maxSteerPercent);
    
    setDriveMotor(drivePercent);
    setSteerMotor(steerPercent);
    
    server.send(200, "text/plain", "OK");
  } else {
    server.send(400, "text/plain", "Bad Request");
  }
}

void handleConfig() {
  if (server.hasArg("maxDrive")) {
    maxDrivePercent = constrain(server.arg("maxDrive").toInt(), 0, 100);
  }
  if (server.hasArg("maxSteer")) {
    maxSteerPercent = constrain(server.arg("maxSteer").toInt(), 0, 100);
  }
  
  // Return current config as JSON
  String json = "{";
  json += "\"maxDrive\":" + String(maxDrivePercent) + ",";
  json += "\"maxSteer\":" + String(maxSteerPercent);
  json += "}";
  
  server.send(200, "application/json", json);
}

void handleNotFound() {
  server.send(404, "text/plain", "Not Found");
}

String getHTMLPage() {
  String html = R"HTML(
<!DOCTYPE html>
<html>
<head>
    <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
    <title>RC Car Control</title>
    <style>
        * {
            margin: 0;
            padding: 0;
            box-sizing: border-box;
        }
        body {
            font-family: Arial, sans-serif;
            background: #1a1a1a;
            color: #fff;
            display: flex;
            flex-direction: column;
            align-items: center;
            justify-content: center;
            min-height: 100vh;
            padding: 20px;
        }
        .container {
            width: 100%;
            max-width: 500px;
        }
        h1 {
            text-align: center;
            margin-bottom: 20px;
            color: #4CAF50;
        }
        .joystick-container {
            position: relative;
            width: 300px;
            height: 300px;
            margin: 20px auto;
            background: #2a2a2a;
            border-radius: 50%;
            border: 3px solid #4CAF50;
            touch-action: none;
        }
        .joystick-knob {
            position: absolute;
            width: 80px;
            height: 80px;
            background: #4CAF50;
            border-radius: 50%;
            top: 50%;
            left: 50%;
            transform: translate(-50%, -50%);
            cursor: move;
            box-shadow: 0 4px 8px rgba(0,0,0,0.3);
            transition: transform 0.1s;
        }
        .joystick-knob.active {
            background: #66BB6A;
        }
        .info {
            text-align: center;
            margin: 20px 0;
            padding: 15px;
            background: #2a2a2a;
            border-radius: 10px;
        }
        .info div {
            margin: 5px 0;
        }
        .config {
            margin-top: 20px;
            padding: 15px;
            background: #2a2a2a;
            border-radius: 10px;
        }
        .config h3 {
            margin-bottom: 15px;
            color: #4CAF50;
        }
        .config-item {
            margin: 10px 0;
        }
        .config-item label {
            display: block;
            margin-bottom: 5px;
        }
        .config-item input {
            width: 100%;
            padding: 8px;
            border: 1px solid #4CAF50;
            border-radius: 5px;
            background: #1a1a1a;
            color: #fff;
        }
        .config-item button {
            margin-top: 10px;
            padding: 10px 20px;
            background: #4CAF50;
            color: white;
            border: none;
            border-radius: 5px;
            cursor: pointer;
            font-size: 16px;
        }
        .config-item button:hover {
            background: #66BB6A;
        }
    </style>
</head>
<body>
    <div class="container">
        <h1>🚗 RC Car Control</h1>
        
        <div class="joystick-container" id="joystickContainer">
            <div class="joystick-knob" id="joystickKnob"></div>
        </div>
        
        <div class="info">
            <div>Drive: <span id="driveValue">0</span>%</div>
            <div>Steer: <span id="steerValue">0</span>%</div>
        </div>
        
        <div class="config">
            <h3>Speed Limits</h3>
            <div class="config-item">
                <label>Max Drive Speed (%):</label>
                <input type="number" id="maxDrive" min="0" max="100" value="100">
            </div>
            <div class="config-item">
                <label>Max Steer Speed (%):</label>
                <input type="number" id="maxSteer" min="0" max="100" value="100">
            </div>
            <button onclick="updateConfig()">Update Limits</button>
        </div>
    </div>

    <script>
        const joystickContainer = document.getElementById('joystickContainer');
        const joystickKnob = document.getElementById('joystickKnob');
        const driveValue = document.getElementById('driveValue');
        const steerValue = document.getElementById('steerValue');
        
        const containerRect = joystickContainer.getBoundingClientRect();
        const containerRadius = containerRect.width / 2;
        const knobRadius = 40;
        const maxDistance = containerRadius - knobRadius;
        
        let isActive = false;
        let currentX = 0;
        let currentY = 0;
        let sendInterval = null;
        
        function updateJoystick(x, y) {
            const distance = Math.sqrt(x * x + y * y);
            const limitedDistance = Math.min(distance, maxDistance);
            const angle = Math.atan2(y, x);
            
            const newX = Math.cos(angle) * limitedDistance;
            const newY = Math.sin(angle) * limitedDistance;
            
            joystickKnob.style.transform = `translate(calc(-50% + ${newX}px), calc(-50% + ${newY}px))`;
            
            // Convert to -100 to 100 range
            const drive = Math.round((newX / maxDistance) * 100);
            const steer = Math.round((newY / maxDistance) * -100); // Invert Y axis
            
            driveValue.textContent = drive;
            steerValue.textContent = steer;
            
            currentX = drive;
            currentY = steer;
        }
        
        function sendControl() {
            fetch('/control?drive=' + currentX + '&steer=' + currentY)
                .catch(err => console.error('Control error:', err));
        }
        
        function startControl() {
            if (!sendInterval) {
                sendControl();
                sendInterval = setInterval(sendControl, 50); // Send every 50ms
            }
        }
        
        function stopControl() {
            if (sendInterval) {
                clearInterval(sendInterval);
                sendInterval = null;
            }
            currentX = 0;
            currentY = 0;
            updateJoystick(0, 0);
            sendControl(); // Send stop command
        }
        
        function getEventPos(e) {
            const rect = joystickContainer.getBoundingClientRect();
            const centerX = rect.left + rect.width / 2;
            const centerY = rect.top + rect.height / 2;
            const clientX = e.touches ? e.touches[0].clientX : e.clientX;
            const clientY = e.touches ? e.touches[0].clientY : e.clientY;
            return {
                x: clientX - centerX,
                y: clientY - centerY
            };
        }
        
        joystickContainer.addEventListener('mousedown', (e) => {
            isActive = true;
            joystickKnob.classList.add('active');
            const pos = getEventPos(e);
            updateJoystick(pos.x, pos.y);
            startControl();
        });
        
        joystickContainer.addEventListener('touchstart', (e) => {
            e.preventDefault();
            isActive = true;
            joystickKnob.classList.add('active');
            const pos = getEventPos(e);
            updateJoystick(pos.x, pos.y);
            startControl();
        });
        
        document.addEventListener('mousemove', (e) => {
            if (isActive) {
                const pos = getEventPos(e);
                updateJoystick(pos.x, pos.y);
            }
        });
        
        document.addEventListener('touchmove', (e) => {
            if (isActive) {
                e.preventDefault();
                const pos = getEventPos(e);
                updateJoystick(pos.x, pos.y);
            }
        });
        
        document.addEventListener('mouseup', () => {
            if (isActive) {
                isActive = false;
                joystickKnob.classList.remove('active');
                stopControl();
            }
        });
        
        document.addEventListener('touchend', () => {
            if (isActive) {
                isActive = false;
                joystickKnob.classList.remove('active');
                stopControl();
            }
        });
        
        function updateConfig() {
            const maxDrive = document.getElementById('maxDrive').value;
            const maxSteer = document.getElementById('maxSteer').value;
            
            fetch('/config?maxDrive=' + maxDrive + '&maxSteer=' + maxSteer)
                .then(response => response.json())
                .then(data => {
                    console.log('Config updated:', data);
                    alert('Speed limits updated!');
                })
                .catch(err => {
                    console.error('Config error:', err);
                    alert('Error updating config');
                });
        }
        
        // Load current config on page load
        fetch('/config')
            .then(response => response.json())
            .then(data => {
                document.getElementById('maxDrive').value = data.maxDrive;
                document.getElementById('maxSteer').value = data.maxSteer;
            })
            .catch(err => console.error('Config load error:', err));
    </script>
</body>
</html>
)HTML";
  return html;
}

// ==========================
// Utility Functions
// ==========================

// Non-blocking delay that continues updating motor ramp
void delayWithRamp(unsigned long ms) {
  unsigned long startTime = millis();
  while (millis() - startTime < ms) {
    updateDriveMotorRamp();
    server.handleClient();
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
