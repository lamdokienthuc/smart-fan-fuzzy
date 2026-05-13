#include "motor.h"
#include "config.h"

static int _currentPWM = 0;

void motorInit() {
    pinMode(MOTOR_IN1, OUTPUT);
    pinMode(MOTOR_IN2, OUTPUT);
    digitalWrite(MOTOR_IN1, HIGH);
    digitalWrite(MOTOR_IN2, LOW);

    // ESP32 Arduino core v3.x: ledcAttach replaces ledcSetup+ledcAttachPin
    ledcAttach(LEDC_PIN, LEDC_FREQ_HZ, LEDC_RESOLUTION);
    ledcWrite(LEDC_PIN, 0);
}

void rampMotorTo(int targetPWM) {
    if (targetPWM > 0 && targetPWM < PWM_MIN_START)
        targetPWM = PWM_MIN_START;

    if (_currentPWM == 0 && targetPWM > 0) {
        // Kickstart: cấp PWM cao để thắng ma sát tĩnh, sau đó nhảy thẳng lên target
        ledcWrite(LEDC_PIN, PWM_KICKSTART);
        delay(80);
        _currentPWM = targetPWM;  // nhảy thẳng, không ramp từ PWM_MIN_START
    } else if (_currentPWM < targetPWM) {
        _currentPWM = min(_currentPWM + RAMP_STEP, targetPWM);
    } else if (_currentPWM > targetPWM) {
        _currentPWM = max(_currentPWM - RAMP_STEP, targetPWM);
    }

    // Only snap to 0 when ramping DOWN and below threshold
    if (targetPWM == 0 && _currentPWM < PWM_MIN_START) _currentPWM = 0;

    ledcWrite(LEDC_PIN, _currentPWM);
}

int currentMotorPWM() {
    return _currentPWM;
}
