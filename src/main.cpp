#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>

#define LED_PIN 27
#define BUTTON_PIN 25
#define SERVO_PIN 18
#define DHT_PIN 21
#define PIR_PIN 16

const char* ssid = "Wokwi-GUEST";
const char* password = "";

const char* mqtt_server = "test.mosquitto.org";
const int mqtt_port = 1883;

const char* topic_cmd    = "lop12_esp32_demo/control";
const char* topic_status = "lop12_esp32_demo/status";
const char* topic_temp   = "lop12_esp32_demo/temperature";
const char* topic_motion = "lop12_esp32_demo/motion";

WiFiClient espClient;
PubSubClient client(espClient);
Servo myServo;

// ===== TRANG THAI =====
bool fanEnabled = false;
bool lightEnabled = false;
bool tempEnabled = false;
bool motionEnabled = false;
bool systemEnabled = false;

// ===== NUT BAM =====
bool lastButtonReading = HIGH;
bool stableButtonState = HIGH;
unsigned long lastDebounceTime = 0;
const unsigned long debounceDelay = 30;

// ===== TIMER =====
unsigned long lastServoTime = 0;
unsigned long lastPrintTime = 0;
unsigned long lastReconnectAttempt = 0;

const unsigned long servoInterval = 200;
const unsigned long printInterval = 1000;
const unsigned long reconnectInterval = 5000; // 5 giay moi thu lai MQTT 1 lan

void publishStatus(const char* msg) {
  Serial.print("[STATUS] ");
  Serial.println(msg);

  if (client.connected()) {
    client.publish(topic_status, msg, true);
  }
}

void turnSystemOn() {
  systemEnabled = true;
  fanEnabled = true;
  lightEnabled = true;
  tempEnabled = true;
  motionEnabled = true;
}

void turnSystemOff() {
  systemEnabled = false;
  fanEnabled = false;
  lightEnabled = false;
  tempEnabled = false;
  motionEnabled = false;
}

void syncOutputs() {
  digitalWrite(LED_PIN, lightEnabled ? HIGH : LOW);

  if (!fanEnabled) {
    myServo.write(90);
  }
}

void updateSystemStateFromParts() {
  systemEnabled = (fanEnabled || lightEnabled || tempEnabled || motionEnabled);
}

void handleCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase();

  Serial.print("[CMD] ");
  Serial.println(cmd);

  if (cmd == "fan on") {
    fanEnabled = true;
    publishStatus("Quat da BAT");
  }
  else if (cmd == "fan off") {
    fanEnabled = false;
    publishStatus("Quat da TAT");
  }
  else if (cmd == "light on") {
    lightEnabled = true;
    publishStatus("Den da BAT");
  }
  else if (cmd == "light off") {
    lightEnabled = false;
    publishStatus("Den da TAT");
  }
  else if (cmd == "temp on") {
    tempEnabled = true;
    publishStatus("Do nhiet do da BAT");
  }
  else if (cmd == "temp off") {
    tempEnabled = false;
    publishStatus("Do nhiet do da TAT");
  }
  else if (cmd == "motion on") {
    motionEnabled = true;
    publishStatus("Do chuyen dong da BAT");
  }
  else if (cmd == "motion off") {
    motionEnabled = false;
    publishStatus("Do chuyen dong da TAT");
  }
  else if (cmd == "system on") {
    turnSystemOn();
    publishStatus("Toan bo he thong da BAT");
  }
  else if (cmd == "system off") {
    turnSystemOff();
    publishStatus("Toan bo he thong da TAT");
  }
  else {
    publishStatus("Lenh khong hop le");
  }

  updateSystemStateFromParts();
  syncOutputs();
}

void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  handleCommand(msg);
}

void connectWiFi() {
  Serial.print("Dang ket noi WiFi ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);

  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }

  Serial.println();
  Serial.println("WiFi da ket noi");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

bool reconnectMQTT() {
  if (WiFi.status() != WL_CONNECTED) return false;

  String clientId = "wokwi-esp32-";
  clientId += String((uint32_t)esp_random(), HEX);

  Serial.print("Dang ket noi MQTT... ");
  if (client.connect(clientId.c_str())) {
    Serial.println("thanh cong");
    client.subscribe(topic_cmd);
    publishStatus("ESP32 da ket noi MQTT");
    return true;
  } else {
    Serial.print("that bai, rc=");
    Serial.println(client.state());
    return false;
  }
}

void setup() {
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(DHT_PIN, INPUT);
  pinMode(PIR_PIN, INPUT);

  myServo.attach(SERVO_PIN);
  myServo.write(90);

  Serial.begin(115200);
  randomSeed(micros());

  connectWiFi();

  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);

  syncOutputs();

  Serial.println("=== LENH MQTT ===");
  Serial.println("fan on");
  Serial.println("fan off");
  Serial.println("light on");
  Serial.println("light off");
  Serial.println("temp on");
  Serial.println("temp off");
  Serial.println("motion on");
  Serial.println("motion off");
  Serial.println("system on");
  Serial.println("system off");
  Serial.println("=================");
}

void loop() {
  unsigned long currentMillis = millis();

  // ===== DOC NUT TRUOC, UU TIEN NHAT =====
  bool reading = digitalRead(BUTTON_PIN);

  if (reading != lastButtonReading) {
    lastDebounceTime = currentMillis;
  }

  if ((currentMillis - lastDebounceTime) > debounceDelay) {
    if (reading != stableButtonState) {
      stableButtonState = reading;

      if (stableButtonState == LOW) {
        systemEnabled = !systemEnabled;

        if (systemEnabled) {
          turnSystemOn();
          publishStatus("Toan bo he thong da BAT bang nut local");
        } else {
          turnSystemOff();
          publishStatus("Toan bo he thong da TAT bang nut local");
        }

        syncOutputs();
      }
    }
  }

  lastButtonReading = reading;

  // ===== MQTT =====
  if (!client.connected()) {
    if (currentMillis - lastReconnectAttempt >= reconnectInterval) {
      lastReconnectAttempt = currentMillis;
      reconnectMQTT();
    }
  } else {
    client.loop();
  }

  // ===== QUAT =====
  static bool servoForward = true;
  static int servoAngle = 0;

  if (fanEnabled && currentMillis - lastServoTime >= servoInterval) {
    lastServoTime = currentMillis;
    servoAngle = servoForward ? 180 : 0;
    myServo.write(servoAngle);
    servoForward = !servoForward;
  }

  // ===== DU LIEU CAM BIEN GIA LAP =====
  if (currentMillis - lastPrintTime >= printInterval) {
    lastPrintTime = currentMillis;

    if (tempEnabled) {
      int temp = random(20, 41);
      char tempMsg[32];
      snprintf(tempMsg, sizeof(tempMsg), "Nhiet do: %d C", temp);

      Serial.println(tempMsg);
      if (client.connected()) client.publish(topic_temp, tempMsg);
    }

    if (motionEnabled) {
      const char* motionMsg = random(0, 2) ? "Co chuyen dong" : "Khong co chuyen dong";
      Serial.println(motionMsg);
      if (client.connected()) client.publish(topic_motion, motionMsg);
    }

    if (tempEnabled || motionEnabled) {
      Serial.println("--------------------");
    }
  }
}