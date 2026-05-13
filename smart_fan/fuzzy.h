#pragma once
#include <Arduino.h>

// Membership indices – heat
#define HI_COLD    0
#define HI_COOL    1
#define HI_NORMAL  2
#define HI_WARM    3
#define HI_HOT     4

// Membership indices – humidity
#define HU_DRY        0
#define HU_COMFORT    1
#define HU_HUMID      2
#define HU_VERY_HUMID 3

// Membership indices – distance
#define DI_NEAR      0
#define DI_MEDIUM    1
#define DI_FAR       2
#define DI_VERY_FAR  3

// Membership indices – fan output
#define FO_OFF    0
#define FO_LOW    1
#define FO_MEDIUM 2
#define FO_HIGH   3
#define FO_MAX    4

struct FuzzyResult {
    float mu_heat[5];
    float mu_hum[4];
    float mu_dist[4];
    float mu_out[5];
    int   pwm;
    uint8_t domHeat;
    uint8_t domHum;
    uint8_t domOut;
};

float calcHeatIndex(float t, float h);
void  fuzzify(float heatIdx, float humidity, float dist, FuzzyResult &r);
void  applyRules(FuzzyResult &r);
int   defuzzify(FuzzyResult &r);

const char* heatLabel(uint8_t idx);
const char* humLabel(uint8_t idx);
const char* fanLabel(uint8_t idx);
