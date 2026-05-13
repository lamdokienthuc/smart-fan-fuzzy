#pragma once
#include <Arduino.h>

void motorInit();
void rampMotorTo(int targetPWM);
int  currentMotorPWM();
