#pragma once
#include <Arduino.h>
#include "sensors.h"
#include "fuzzy.h"

void displayInit();
void displayUpdate(SensorData s, float heatIdx, FuzzyResult &r, int pwm, bool manualMode);
void displayNoOne();
void displayWarmup(unsigned long remainMs);
