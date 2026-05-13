#include "mqtt.h"
#include "config.h"
#include "fuzzy.h"
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

static WiFiClient    wifiClient;
static PubSubClient  mqttClient(wifiClient);
static ControlCmd    pendingCmd      = {false, 0, false};
static unsigned long lastReconnectMs = 0;
static const unsigned long RECONNECT_INTERVAL_MS = 5000;

static void onMqttMessage(char* topic, byte* payload, unsigned int length) {
    StaticJsonDocument<128> doc;
    DeserializationError err = deserializeJson(doc, payload, length);
    if (err) return;

    const char* mode = doc["mode"];
    if (!mode) return;

    if (strcmp(mode, "MANUAL") == 0) {
        pendingCmd.manual    = true;
        pendingCmd.manualPWM = constrain((int)doc["pwm"] | 0, 0, 255);
    } else {
        pendingCmd.manual    = false;
        pendingCmd.manualPWM = 0;
    }
    pendingCmd.updated = true;
}

static void wifiConnect() {
    if (WiFi.status() == WL_CONNECTED) return;
    Serial.printf("[WiFi] Connecting to %s", WIFI_SSID);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    unsigned long t = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t < 10000) {
        delay(250);
        Serial.print('.');
    }
    if (WiFi.status() == WL_CONNECTED)
        Serial.printf(" OK (%s)\n", WiFi.localIP().toString().c_str());
    else
        Serial.println(" FAILED");
}

static void mqttReconnect() {
    if (mqttClient.connected()) return;
    if (WiFi.status() != WL_CONNECTED) { wifiConnect(); return; }
    Serial.print("[MQTT] Connecting...");
    if (mqttClient.connect(MQTT_CLIENT_ID)) {
        Serial.println(" OK");
        mqttClient.subscribe(TOPIC_CONTROL);
    } else {
        Serial.printf(" FAILED rc=%d\n", mqttClient.state());
    }
}

void mqttInit() {
    wifiConnect();
    mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
    mqttClient.setCallback(onMqttMessage);
    mqttReconnect();
}

void mqttLoop() {
    if (!mqttClient.connected()) {
        unsigned long now = millis();
        if (now - lastReconnectMs >= RECONNECT_INTERVAL_MS) {
            lastReconnectMs = now;
            mqttReconnect();
        }
    }
    mqttClient.loop();
}

bool mqttConnected() {
    return mqttClient.connected();
}

void mqttPublishSensors(const SensorData &s, float heatIdx) {
    if (!mqttClient.connected()) return;
    StaticJsonDocument<200> doc;
    doc["temp"]       = round(s.temp * 10) / 10.0;
    doc["humidity"]   = (int)round(s.humidity);
    doc["dist"]       = (int)round(s.dist);
    doc["heat_index"] = round(heatIdx * 10) / 10.0;
    char buf[200];
    serializeJson(doc, buf);
    mqttClient.publish(TOPIC_SENSORS, buf);
}

void mqttPublishOutput(int pwm, FuzzyResult &r, bool manual) {
    if (!mqttClient.connected()) return;
    StaticJsonDocument<200> doc;
    doc["pwm"]        = pwm;
    doc["pwm_pct"]    = (int)round(pwm / 255.0 * 100);
    doc["fan_label"]  = fanLabel(r.domOut);
    doc["heat_label"] = heatLabel(r.domHeat);
    doc["humid_label"]= humLabel(r.domHum);
    doc["mode"]       = manual ? "MANUAL" : "AUTO";
    char buf[200];
    serializeJson(doc, buf);
    mqttClient.publish(TOPIC_OUTPUT, buf);
}

void mqttPublishStatus(bool personPresent, bool manual) {
    if (!mqttClient.connected()) return;
    StaticJsonDocument<128> doc;
    doc["person"]   = personPresent;
    doc["mode"]     = manual ? "MANUAL" : "AUTO";
    doc["rssi"]     = WiFi.RSSI();
    doc["uptime_s"] = (unsigned long)(millis() / 1000UL);
    char buf[128];
    serializeJson(doc, buf);
    mqttClient.publish(TOPIC_STATUS, buf);
}

ControlCmd mqttGetControl() {
    ControlCmd cmd = pendingCmd;
    pendingCmd.updated = false;
    return cmd;
}
