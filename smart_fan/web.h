#pragma once
#include <Arduino.h>

struct WebCtrlCmd {
    bool updated;
    bool manual;
    int  pwm;
};

void webInit();
void webLoop();
void webUpdateState(float temp, float hum, float hi, float dist,
                    int pwm, bool person, bool manual, bool valid,
                    const char* heatLbl, const char* humLbl, const char* fanLbl);
WebCtrlCmd webGetControl();
