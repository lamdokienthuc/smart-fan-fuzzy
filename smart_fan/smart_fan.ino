#include "config.h"
#include "sensors.h"
#include "fuzzy.h"
#include "motor.h"
#include "display.h"
#include "mqtt.h"
#include "web.h"

// --- State ---
static bool          manualMode   = false;
static int           manualPWM    = 0;
static unsigned long lastMqttMs   = 0;

// --- Button state ---
static uint8_t       btnPreset    = 0;      // 0=AUTO, 1=LOW, 2=MED, 3=HIGH, 4=MAX
static bool          btnDown      = false;
static unsigned long btnPressMs   = 0;

static const int MANUAL_PRESETS[5] = { 0, MAN_PWM_LOW, MAN_PWM_MED, MAN_PWM_HIGH, MAN_PWM_MAX };
static const char* PRESET_LABELS[5] = { "AUTO", "LOW", "MED", "HIGH", "MAX" };

// ---------------------------------------------------------------------------
// Button handler – gọi đầu mỗi loop()
// Short press : cycle AUTO → LOW → MED → HIGH → MAX → AUTO
// Long press  : về AUTO ngay lập tức
// ---------------------------------------------------------------------------
static void handleButton() {
    bool pressed = (digitalRead(BTN_PIN) == LOW);
    unsigned long now = millis();

    if (pressed && !btnDown) {
        btnDown    = true;
        btnPressMs = now;
        return;
    }

    if (!pressed && btnDown) {
        btnDown = false;
        unsigned long held = now - btnPressMs;
        if (held < DEBOUNCE_MS) return;  // lọc nhiễu

        if (held >= LONG_PRESS_MS) {
            // Giữ dài → về AUTO
            btnPreset  = 0;
            manualMode = false;
            manualPWM  = 0;
            Serial.println("[BTN] Long press → AUTO");
        } else {
            // Nhấn ngắn → bước sang preset tiếp theo
            btnPreset = (btnPreset + 1) % 5;
            if (btnPreset == 0) {
                manualMode = false;
                manualPWM  = 0;
            } else {
                manualMode = true;
                manualPWM  = MANUAL_PRESETS[btnPreset];
            }
            Serial.printf("[BTN] → %s (PWM=%d)\n", PRESET_LABELS[btnPreset], manualPWM);
        }
    }
}

// ---------------------------------------------------------------------------

void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(BTN_PIN, INPUT_PULLUP);

    sensorsInit();
    motorInit();
    displayInit();
    mqttInit();
    webInit();

    Serial.println("[INFO] Smart Fan started");
}

void loop() {
    unsigned long now = millis();

    // Luôn xử lý nút bấm trước, kể cả khi warm-up
    handleButton();

    // 0. PIR warm-up (vẫn xử lý MQTT/Web để không bỏ lỡ lệnh control)
    if (!pirReady()) {
        mqttLoop();
        webLoop();
        displayWarmup(PIR_WARMUP_MS - now);
        delay(LOOP_DELAY_MS);
        return;
    }

    // 1. MQTT + Web – lệnh từ dashboard có thể ghi đè nút bấm
    mqttLoop();
    webLoop();
    ControlCmd cmd = mqttGetControl();
    if (cmd.updated) {
        manualMode = cmd.manual;
        manualPWM  = cmd.manualPWM;
        if (!manualMode) btnPreset = 0;
    }
    WebCtrlCmd wcmd = webGetControl();
    if (wcmd.updated) {
        manualMode = wcmd.manual;
        manualPWM  = wcmd.pwm;
        if (!manualMode) btnPreset = 0;
    }

    // 2. Đọc cảm biến (luôn đọc để hiển thị và publish MQTT)
    SensorData s  = readSensors();
    float heatIdx = constrain(calcHeatIndex(s.temp, s.humidity), 15.0f, 50.0f);

    FuzzyResult r = {};
    int targetPWM;

    if (manualMode) {
        // ── MANUAL: bỏ qua kiểm tra hiện diện, chạy theo preset ─────────────
        targetPWM = manualPWM;
    } else {
        // ── AUTO: kiểm tra hiện diện rồi chạy fuzzy ──────────────────────────
        if (!personPresent()) {
            rampMotorTo(0);
            displayNoOne();
            webUpdateState(s.temp, s.humidity, heatIdx, s.dist,
                           0, false, false, s.valid, "–", "–", "OFF");
            if (now - lastMqttMs >= MQTT_INTERVAL_MS) {
                mqttPublishStatus(false, manualMode);
                lastMqttMs = now;
            }
            delay(LOOP_DELAY_MS);
            return;
        }
        fuzzify(heatIdx, s.humidity, s.dist, r);
        applyRules(r);
        targetPWM = defuzzify(r);
    }

    // 3. Điều khiển motor
    rampMotorTo(targetPWM);
    int actualPWM = currentMotorPWM();

    // 4. Cập nhật web dashboard
    webUpdateState(s.temp, s.humidity, heatIdx, s.dist,
                   actualPWM, true, manualMode, s.valid,
                   manualMode ? "–" : heatLabel(r.domHeat),
                   manualMode ? "–" : humLabel(r.domHum),
                   manualMode ? "–" : fanLabel(r.domOut));

    // 5. OLED
    displayUpdate(s, heatIdx, r, actualPWM, manualMode);

    // 6. MQTT publish (throttled)
    if (now - lastMqttMs >= MQTT_INTERVAL_MS) {
        mqttPublishSensors(s, heatIdx);
        mqttPublishOutput(actualPWM, r, manualMode);
        mqttPublishStatus(true, manualMode);  // true: có người hoặc manual
        lastMqttMs = now;
    }

    delay(LOOP_DELAY_MS);
}
