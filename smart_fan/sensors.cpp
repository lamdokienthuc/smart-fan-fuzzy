#include "sensors.h"
#include "config.h"
#include <DHT.h>
#include <NewPing.h>

static DHT    dht(DHT_PIN, DHT_TYPE);
static NewPing sonar(TRIG_PIN, ECHO_PIN, MAX_DIST_CM);

static float lastGoodTemp     = 25.0f;
static float lastGoodHumidity = 60.0f;
static unsigned long lastDhtMs   = 0;
static unsigned long _lastSeenMs = 0;

// ── Sonar delta detection – rolling buffer ─────────────────────────────────
// Thay vì so sánh khoảng cách với ngưỡng tuyệt đối (gây false positive do vật cản tĩnh),
// phát hiện THAY ĐỔI so với trung bình gần nhất. Vật cản cố định luôn trả về cùng
// một giá trị → delta ≈ 0. Người di chuyển → delta vượt SONAR_DELTA_CM → kích hoạt.
static float   _distBuf[SONAR_BUF_SIZE];
static uint8_t _bufIdx = 0;

static bool sonarDeltaDetected(float curDist) {
    // Tính trung bình của SONAR_BUF_SIZE mẫu trước (chưa tính mẫu hiện tại)
    float avg = 0;
    for (uint8_t i = 0; i < SONAR_BUF_SIZE; i++) avg += _distBuf[i];
    avg /= SONAR_BUF_SIZE;

    // Cập nhật buffer với mẫu mới (rolling)
    _distBuf[_bufIdx] = curDist;
    _bufIdx = (_bufIdx + 1) % SONAR_BUF_SIZE;

    bool motion = fabsf(curDist - avg) > SONAR_DELTA_CM;
    if (motion) {
        Serial.printf("[SONAR] Delta %.0fcm (cur=%.0f avg=%.0f) → motion\n",
                      fabsf(curDist - avg), curDist, avg);
    }
    return motion;
}

// ── Public API ─────────────────────────────────────────────────────────────
void sensorsInit() {
    dht.begin();
    pinMode(PIR_PIN, INPUT);

    // Khởi tạo buffer với MAX_DIST_CM → tránh false trigger ngay sau warmup
    for (uint8_t i = 0; i < SONAR_BUF_SIZE; i++) _distBuf[i] = (float)MAX_DIST_CM;
}

bool pirReady() {
    return millis() >= PIR_WARMUP_MS;
}

bool pirPresent() {
    return digitalRead(PIR_PIN) == HIGH;
}

bool personPresent() {
    // Tier 1: PIR – phát hiện chuyển động lớn (đi vào/ra phòng, vẫy tay)
    if (digitalRead(PIR_PIN) == HIGH) {
        _lastSeenMs = millis();
        return true;
    }

    // Tier 2: HC-SR04 delta – phát hiện thay đổi khoảng cách so với baseline động
    // Bỏ qua vật cản tĩnh (bàn, tường) vì chúng luôn trả về cùng một giá trị
    unsigned int raw = sonar.ping_cm();
    float d = (raw == 0 || raw > MAX_DIST_CM) ? (float)MAX_DIST_CM : (float)raw;
    if (sonarDeltaDetected(d)) {
        _lastSeenMs = millis();
        return true;
    }

    // Tier 3: grace period 2 phút – tránh tắt quạt do khoảng lặng ngắn giữa 2 lần kích hoạt
    return (millis() - _lastSeenMs) < PRESENCE_HOLD_MS;
}

unsigned long lastPersonSeenMs() {
    return _lastSeenMs;
}

SensorData readSensors() {
    SensorData s;

    // DHT22 – enforce minimum 2s interval
    unsigned long now = millis();
    if (now - lastDhtMs >= DHT_INTERVAL_MS) {
        lastDhtMs = now;
        float t = dht.readTemperature();
        float h = dht.readHumidity();

        if (isnan(t) || isnan(h) || t < 0 || t > 80 || h < 0 || h > 100) {
            s.temp     = lastGoodTemp;
            s.humidity = lastGoodHumidity;
            s.valid    = false;
            Serial.println("[WARN] DHT22 read failed – using last good value");
        } else {
            s.temp     = t;
            s.humidity = h;
            lastGoodTemp     = t;
            lastGoodHumidity = h;
            s.valid    = true;
        }
    } else {
        s.temp     = lastGoodTemp;
        s.humidity = lastGoodHumidity;
        s.valid    = true;
    }

    // HC-SR04 – average 3 samples (dùng cho fuzzy logic đầu vào, độc lập với delta detection)
    unsigned int samples[3];
    for (int i = 0; i < 3; i++) {
        samples[i] = sonar.ping_cm();
        delay(30);
    }
    unsigned int avg = (samples[0] + samples[1] + samples[2]) / 3;
    s.dist = (avg == 0 || avg > MAX_DIST_CM) ? (float)MAX_DIST_CM : (float)avg;

    return s;
}
