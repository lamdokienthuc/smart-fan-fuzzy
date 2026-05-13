#pragma once
#include <Arduino.h>
#include "sensors.h"
#include "fuzzy.h"

struct ControlCmd {
    bool   manual;
    int    manualPWM;
    bool   updated;
};

void mqttInit();
void mqttLoop();
bool mqttConnected();
void mqttPublishSensors(const SensorData &s, float heatIdx);
void mqttPublishOutput(int pwm, FuzzyResult &r, bool manual);
void mqttPublishStatus(bool personPresent, bool manual);
ControlCmd mqttGetControl();
