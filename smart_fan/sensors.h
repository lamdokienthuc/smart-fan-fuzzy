#pragma once
#include <Arduino.h>

struct SensorData {
    float temp;
    float humidity;
    float dist;
    bool  valid;
};

void       sensorsInit();
SensorData readSensors();
bool       pirReady();
bool       pirPresent();       // raw PIR pin
bool       personPresent();    // PIR + hold timer combined
unsigned long lastPersonSeenMs();
