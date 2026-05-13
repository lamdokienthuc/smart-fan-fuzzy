#include "display.h"
#include "config.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

static Adafruit_SSD1306 oled(SCREEN_W, SCREEN_H, &Wire, -1);

void displayInit() {
    Wire.begin();
    if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
        Serial.println("[ERROR] OLED init failed");
        return;
    }
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(0, 0);
    oled.println("Smart Fan Init...");
    oled.display();
}

// ┌──────────────────┐
// │ T:31°C  H:72%    │
// │ HI:35°C  85cm    │
// │ Fan: █████░ 72%  │
// │ [WARM·HUM · HI]  │
// └──────────────────┘
void displayUpdate(SensorData s, float heatIdx, FuzzyResult &r, int pwm, bool manualMode) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);

    // Row 0 (y=0): temp & humidity
    oled.setCursor(0, 0);
    oled.printf("T:%.1fC  H:%.0f%%", s.temp, s.humidity);

    // Row 1 (y=16): heat index & distance
    oled.setCursor(0, 16);
    oled.printf("HI:%.1fC  %.0fcm", heatIdx, s.dist);

    // Row 2 (y=32): PWM progress bar + percentage
    oled.setCursor(0, 32);
    oled.print("Fan:");
    {
        const int BAR_X = 28, BAR_Y = 33, BAR_W = 70, BAR_H = 7;
        int filled = (int)(pwm / 255.0f * BAR_W);
        oled.drawRect(BAR_X, BAR_Y, BAR_W, BAR_H, SSD1306_WHITE);
        if (filled > 0)
            oled.fillRect(BAR_X, BAR_Y, filled, BAR_H, SSD1306_WHITE);
    }
    oled.setCursor(102, 32);
    oled.printf("%3d%%", (int)(pwm / 255.0f * 100 + 0.5f));

    // Row 3 (y=48): mode + labels
    oled.setCursor(0, 48);
    if (manualMode) {
        const char* lvl;
        if      (pwm == 0)   lvl = "OFF";
        else if (pwm <= 100) lvl = "LOW";
        else if (pwm <= 160) lvl = "MED";
        else if (pwm <= 220) lvl = "HIGH";
        else                 lvl = "MAX";
        oled.printf("[MAN:%-4s] hold=AUTO", lvl);
    } else {
        oled.printf("[%s.%s.%s]",
            heatLabel(r.domHeat),
            humLabel(r.domHum),
            fanLabel(r.domOut));
    }

    oled.display();
}

void displayNoOne() {
    oled.clearDisplay();
    oled.setTextSize(2);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(10, 20);
    oled.println("NO ONE");
    oled.setTextSize(1);
    oled.setCursor(20, 50);
    oled.println("Fan stopped");
    oled.display();
}

void displayWarmup(unsigned long remainMs) {
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(0, 0);
    oled.println("PIR Warm-up...");
    oled.setCursor(0, 16);
    oled.printf("Wait: %lus", remainMs / 1000);
    oled.display();
}
