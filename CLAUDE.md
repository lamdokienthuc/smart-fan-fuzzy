# Smart Fan – Fuzzy Logic Embedded System
> **Platform:** ESP32 DevKit v1 · Arduino core v3.x · Ngày hoàn thiện: 2026-05-13

## Mục tiêu dự án
Xây dựng hệ thống quạt thông minh điều khiển tốc độ bằng **logic mờ Mamdani 3 đầu vào**
(nhiệt độ · độ ẩm · khoảng cách người), kết hợp phát hiện hiện diện 3 tầng.
Trạng thái hiển thị real-time trên OLED và publish lên MQTT dashboard.

---

## Phần cứng

### Linh kiện
| Linh kiện | Vai trò |
|---|---|
| ESP32 DevKit v1 | MCU trung tâm + WiFi/MQTT |
| DHT22 | Cảm biến nhiệt độ + độ ẩm (2 đầu vào fuzzy) |
| HC-SR04 | Cảm biến siêu âm đo khoảng cách người |
| HC-SR505 | PIR mini – phát hiện hiện diện người |
| L298N Motor Driver | Điều khiển tốc độ motor qua PWM |
| DC Motor 12V | Cánh quạt |
| OLED 0.96" SSD1306 (I2C) | Hiển thị trạng thái |
| Nguồn 12V DC ≥ 2A | Cấp nguồn motor + MCU |
| Tụ 100µF + 0.1µF | Lọc nhiễu nguồn motor |
| Nút bấm tắt thường | Điều khiển thủ công tốc độ quạt |

### Sơ đồ chân (ESP32)
```
DHT22    → GPIO4,   VCC 3.3V, GND  (pull-up 10kΩ giữa VCC và DATA)
HC-SR04  → Trig GPIO5, Echo GPIO18, VCC 5V, GND
HC-SR505 → OUT GPIO19, VCC 5V, GND  ⚠ warm-up 30s sau khi cấp nguồn
L298N    → ENA GPIO25 (LEDC PWM), IN1 GPIO26, IN2 GPIO27 | 12V ngoài, GND chung
OLED     → SDA GPIO21, SCL GPIO22, VCC 3.3V, GND  (I2C addr 0x3C)
BTN      → GPIO14, GND  (internal pull-up, active LOW)
```

### Nguồn điện
- 12V DC → L298N (VM pin)
- 12V → LM7805 → 5V cho HC-SR04, HC-SR505
- ESP32 cấp 3.3V onboard cho DHT22 & OLED
- Tụ 100µF song song motor, tụ 0.1µF gần chân VCC ESP32 (chống nhiễu ngược)

---

## Thư viện (Arduino IDE / PlatformIO)
```cpp
#include <DHT.h>              // Adafruit DHT sensor library
#include <NewPing.h>          // HC-SR04
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>             // ESP32 built-in
#include <WebServer.h>        // ESP32 built-in – web dashboard REST API
#include <PubSubClient.h>     // MQTT client
#include <ArduinoJson.h>      // Đóng gói payload JSON
```

---

## Thiết kế Logic Mờ (3 đầu vào)

### Đầu vào 1 – Heat Index `heatIdx` (°C), dải: 15–50
Tính từ temp + humidity qua công thức Steadman.
Dùng `heatIdx` thay cho `temp` thuần túy để phản ánh cảm giác nhiệt thực tế.

| Nhãn | Loại hàm | Tham số |
|---|---|---|
| COLD   | Trapezoidal | (15, 15, 18, 22) |
| COOL   | Triangular  | (18, 22, 26)     |
| NORMAL | Triangular  | (23, 27, 31)     |
| WARM   | Triangular  | (28, 32, 36)     |
| HOT    | Trapezoidal | (34, 38, 50, 50) |

### Đầu vào 2 – Độ ẩm `humidity` (%), dải: 30–95
| Nhãn | Loại hàm | Tham số |
|---|---|---|
| DRY        | Trapezoidal | (30, 30, 40, 50)  |
| COMFORT    | Triangular  | (40, 55, 65)      |
| HUMID      | Triangular  | (58, 68, 78)      |
| VERY_HUMID | Trapezoidal | (72, 82, 95, 95)  |

### Đầu vào 3 – Khoảng cách `dist` (cm), dải: 0–300
| Nhãn | Loại hàm | Tham số |
|---|---|---|
| NEAR      | Trapezoidal | (0, 0, 40, 80)       |
| MEDIUM    | Triangular  | (50, 100, 150)       |
| FAR       | Triangular  | (120, 180, 240)      |
| VERY_FAR  | Trapezoidal | (200, 260, 300, 300) |

### Đầu ra – Tốc độ quạt `fanSpeed` (PWM 0–255)
| Nhãn | Loại hàm | Tham số | Centroid CoG |
|---|---|---|---|
| OFF    | Trapezoidal | (0, 0, 0, 20)        | 0   |
| LOW    | Triangular  | (30, 70, 110)        | 70  |
| MEDIUM | Triangular  | (90, 130, 170)       | 130 |
| HIGH   | Triangular  | (150, 190, 230)      | 190 |
| MAX    | Trapezoidal | (210, 240, 255, 255) | 247 |

### Bảng luật mờ – 44 luật (Mamdani) · v2 – thiết kế lại khoảng cách

**Triết lý khoảng cách (v2):** Khoảng cách là "hệ số bù suy giảm luồng gió".
- `NEAR` (0–80cm): người sát quạt → gió đủ mạnh dù tốc độ thấp → giảm 1 bậc
- `MEDIUM` (50–150cm): khoảng chuẩn → giữ nguyên
- `FAR` (120–240cm): luồng gió suy giảm theo khoảng cách → tăng 1 bậc để bù
- `VERY_FAR` (200–300cm): quạt không với tới hiệu quả → giảm lại (trừ nóng+ẩm vẫn HIGH)

| Heat \ Dist | NEAR | MEDIUM | FAR | VERY_FAR |
|---|---|---|---|---|
| COLD (mọi humidity) | OFF | OFF | OFF | OFF |
| COOL + DRY/COMFORT | OFF | OFF | LOW | OFF |
| COOL + HUMID | LOW | LOW | MEDIUM | OFF |
| COOL + VERY_HUMID | LOW | MEDIUM | HIGH | LOW |
| NORMAL + DRY | LOW | LOW | MEDIUM | OFF |
| NORMAL + COMFORT | LOW | MEDIUM | HIGH | LOW |
| NORMAL + HUMID | MEDIUM | HIGH | HIGH | LOW |
| NORMAL + VERY_HUMID | MEDIUM | HIGH | MAX | MEDIUM |
| WARM + DRY | MEDIUM | HIGH | HIGH | LOW |
| WARM + COMFORT | HIGH | HIGH | MAX | MEDIUM |
| WARM + HUMID | HIGH | MAX | MAX | HIGH |
| WARM + VERY_HUMID | HIGH | MAX | MAX | HIGH |
| HOT + DRY | HIGH | HIGH | MAX | MEDIUM |
| HOT + COMFORT | HIGH | MAX | MAX | HIGH |
| HOT + HUMID | MAX | MAX | MAX | HIGH |
| HOT + VERY_HUMID | MAX | MAX | MAX | HIGH |

### Suy diễn & Giải mờ
- **Phương pháp:** Mamdani (min-max)
- **Kết hợp luật:** Max aggregation
- **Giải mờ:** Center of Gravity (CoG) – weighted centroid
```
fanSpeed = Σ(μ_i × c_i) / Σ(μ_i)
```

### Heat Index (công thức Steadman)
```cpp
float calcHeatIndex(float t, float h) {
    return -8.78469f
        + 1.61139f * t  + 2.33855f * h
        - 0.14611f * t * h
        - 0.01230f * t * t  - 0.01642f * h * h
        + 0.00221f * t * t * h  + 0.00072f * t * h * h
        - 0.000003582f * t * t * h * h;
}
```

---

## Phát hiện hiện diện – 3 tầng

HC-SR505 và HC-SR04 kết hợp với grace period timer.

**Thiết kế v2 – Delta Detection (thay thế ngưỡng tuyệt đối):**
Tầng 2 trước đây dùng `dist < 250cm` gây false positive vì vật cản tĩnh trong phòng (tường, bàn ghế) luôn thỏa điều kiện. Thay bằng phát hiện **thay đổi khoảng cách** so với rolling average – vật cản cố định cho delta ≈ 0, người di chuyển cho delta vượt ngưỡng.

```
personPresent():
  Tầng 1 → HC-SR505 HIGH?               → TRUE  (chuyển động lớn: đi vào/ra, vẫy tay)
       ↓ không
  Tầng 2 → sonarDeltaDetected()?        → TRUE  (delta khoảng cách > 20cm so với baseline)
       ↓ không
  Tầng 3 → millis()-lastSeen < 120s?    → TRUE  (grace period 2 phút)
       ↓ không
                                        → FALSE → tắt quạt
```

```cpp
// Rolling buffer 5 mẫu – khởi tạo với MAX_DIST_CM để tránh false trigger lúc đầu
static float   _distBuf[SONAR_BUF_SIZE];  // init = MAX_DIST_CM trong sensorsInit()
static uint8_t _bufIdx = 0;

static bool sonarDeltaDetected(float curDist) {
    float avg = 0;
    for (uint8_t i = 0; i < SONAR_BUF_SIZE; i++) avg += _distBuf[i];
    avg /= SONAR_BUF_SIZE;
    _distBuf[_bufIdx] = curDist;
    _bufIdx = (_bufIdx + 1) % SONAR_BUF_SIZE;
    return fabsf(curDist - avg) > SONAR_DELTA_CM;  // SONAR_DELTA_CM = 20cm
}

bool personPresent() {
    if (digitalRead(PIR_PIN) == HIGH) { _lastSeenMs = millis(); return true; }
    unsigned int raw = sonar.ping_cm();
    float d = (raw == 0 || raw > MAX_DIST_CM) ? (float)MAX_DIST_CM : (float)raw;
    if (sonarDeltaDetected(d)) { _lastSeenMs = millis(); return true; }
    return (millis() - _lastSeenMs) < PRESENCE_HOLD_MS;
}
```

**Lý do cần 3 tầng:**
- HC-SR505 không phát hiện người ngồi hoàn toàn yên ngoài góc phủ sóng
- HC-SR04 delta bắt được cựa mình, đổi tư thế, đứng lên/ngồi xuống mà bỏ qua vật cản tĩnh
- Grace period 120s tránh tắt quạt do khoảng lặng ngắn giữa 2 lần kích hoạt

**Tuning:**
- `SONAR_DELTA_CM` quá nhỏ → nhạy với rung lắc môi trường (tăng lên 25–30)
- `SONAR_DELTA_CM` quá lớn → bỏ qua cử động nhỏ (giảm xuống 15)
- `PRESENCE_HOLD_MS` tăng nếu quạt tắt khi người ngồi yên lâu

---

## Xử lý lỗi cảm biến – NaN Guard

```cpp
// DHT22: kiểm tra giá trị hợp lệ, giữ last-known-good nếu lỗi
if (isnan(t) || isnan(h) || t < 0 || t > 80 || h < 0 || h > 100) {
    s.temp = lastGoodTemp;  s.humidity = lastGoodHumidity;
    s.valid = false;
} else {
    lastGoodTemp = t;  lastGoodHumidity = h;
    s.valid = true;
}

// HC-SR04: trung bình 3 mẫu chống nhiễu (mỗi mẫu delay 30ms)
unsigned int avg = (samples[0] + samples[1] + samples[2]) / 3;
s.dist = (avg == 0 || avg > MAX_DIST_CM) ? (float)MAX_DIST_CM : (float)avg;
```

---

## PWM Ramping + Kickstart – Tránh giật motor

```cpp
void rampMotorTo(int targetPWM) {
    if (targetPWM > 0 && targetPWM < PWM_MIN_START)
        targetPWM = PWM_MIN_START;

    if (_currentPWM == 0 && targetPWM > 0) {
        // Kickstart 80ms để thắng ma sát tĩnh, sau đó nhảy thẳng lên target
        ledcWrite(LEDC_PIN, PWM_KICKSTART);
        delay(80);
        _currentPWM = targetPWM;  // nhảy thẳng, không ramp từ PWM_MIN_START
    } else if (_currentPWM < targetPWM) {
        _currentPWM = min(_currentPWM + RAMP_STEP, targetPWM);
    } else if (_currentPWM > targetPWM) {
        _currentPWM = max(_currentPWM - RAMP_STEP, targetPWM);
    }

    if (targetPWM == 0 && _currentPWM < PWM_MIN_START) _currentPWM = 0;
    ledcWrite(LEDC_PIN, _currentPWM);
}
```

**Lý do cần kickstart:**
L298N có sụt áp ~2V, nên `PWM_MIN_START=130` (~4V) là ngưỡng thực tế motor bắt đầu quay.
Kickstart cấp 180 PWM (~6.5V) trong 80ms → motor quay → nhảy thẳng lên targetPWM (không ramp từng bước nữa).
`RAMP_STEP=20` (tăng từ 5) giúp điều chỉnh tốc độ giữa chừng nhanh hơn 4×.

---

## LEDC API – ESP32 Arduino Core v3.x

```cpp
// ⚠ Core v3.x đã loại bỏ ledcSetup() và ledcAttachPin()
// Thay bằng:
ledcAttach(LEDC_PIN, LEDC_FREQ_HZ, LEDC_RESOLUTION);  // setup + attach gộp
ledcWrite(LEDC_PIN, duty);                              // dùng PIN thay channel
```

---

## Web Dashboard (REST API)

Dashboard được host trực tiếp trên ESP32, hoạt động hoàn toàn trong mạng LAN, không phụ thuộc broker ngoài.

### Truy cập
```
http://[IP_ESP32]/          → giao diện dashboard (HTML)
http://[IP_ESP32]/data      → GET JSON trạng thái hiện tại (browser poll mỗi 2s)
http://[IP_ESP32]/control   → POST JSON lệnh điều khiển
```
IP được in ra Serial Monitor khi ESP32 khởi động: `[WEB] Dashboard: http://x.x.x.x/`

### Endpoint /data (GET) – payload mẫu
```json
{"temp":31.5,"hum":72,"hi":35.2,"dist":85,"pwm":183,"pct":72,
 "person":true,"manual":false,"valid":true,
 "hl":"WARM","huml":"HUM","fl":"HIGH","rssi":-62,"up":3720}
```

### Endpoint /control (POST) – payload mẫu
```json
{"mode":"MANUAL","pwm":200}   // set manual bất kỳ PWM
{"mode":"AUTO"}               // về AUTO
```

### Kiến trúc
- Browser chỉ load HTML **một lần** từ `/`
- Sau đó `fetch('/data')` mỗi 2s để cập nhật UI
- Lệnh điều khiển POST trực tiếp tới `/control` trên ESP32
- `webGetControl()` được gọi trong `loop()` song song với `mqttGetControl()` – cả hai nguồn đều có thể điều khiển

---

## MQTT

### Kết nối
```
Broker: broker.hivemq.com  Port: 1883
Client: smart_fan_esp32
Reconnect cooldown: 5 giây (tránh spam khi mất mạng)
```

### Topics
| Topic | Hướng | Nội dung |
|---|---|---|
| `smartfan/sensors` | Publish | temp, humidity, dist, heat_index |
| `smartfan/output`  | Publish | pwm, pwm_pct, fan_label, heat_label, humid_label, mode |
| `smartfan/status`  | Publish | person, mode, rssi, uptime_s |
| `smartfan/control` | Subscribe | `{"mode":"MANUAL","pwm":200}` hoặc `{"mode":"AUTO"}` |

### Payload mẫu
```json
{"temp":31.5,"humidity":72,"dist":85,"heat_index":35.2}
{"pwm":183,"pwm_pct":72,"fan_label":"HIGH","heat_label":"WARM","humid_label":"HUM","mode":"AUTO"}
{"person":true,"mode":"AUTO","rssi":-62,"uptime_s":3720}
```

---

## Cấu trúc Code

```
smart_fan/
├── smart_fan.ino   – setup() + loop()
├── config.h        – WiFi, MQTT, tất cả #define pin & timing
├── fuzzy.h/.cpp    – trapMF, triMF, calcHeatIndex, fuzzify, applyRules (44 luật), defuzzify CoG
├── sensors.h/.cpp  – readSensors() NaN guard + personPresent() delta detection
├── motor.h/.cpp    – LEDC init + rampMotorTo() với kickstart
├── display.h/.cpp  – OLED SSD1306 layout 4 hàng + fillRect progress bar
├── mqtt.h/.cpp     – WiFi/MQTT reconnect + publish 3 topics + subscribe callback
└── web.h/.cpp      – WebServer port 80: GET /data + POST /control + serve HTML dashboard
```

### Luồng xử lý chính (`loop`)
```
0. handleButton()         → cập nhật manualMode/manualPWM từ nút bấm vật lý
1. pirReady()?            → N: mqttLoop() + webLoop() + displayWarmup(), return (30s đầu)
2. mqttLoop() + webLoop() → xử lý lệnh từ MQTT subscribe và HTTP POST /control
3. mqttGetControl()       → ControlCmd (MANUAL/AUTO từ MQTT)
   webGetControl()        → WebCtrlCmd (MANUAL/AUTO từ web dashboard)  – cả 2 có thể điều khiển
4. readSensors()          → SensorData {temp, humidity, dist, valid} (luôn đọc)
5. calcHeatIndex()        → float heatIdx (constrain 15–50)

   ┌── MANUAL mode ──────────────────────────────────────────────────────────┐
   │  targetPWM = manualPWM (bỏ qua personPresent + fuzzy)                  │
   └────────────────────────────────────────────────────────────────────────┘
   ┌── AUTO mode ────────────────────────────────────────────────────────────┐
   │  personPresent()?  → N: rampTo(0), webUpdateState(person=false), return │
   │  fuzzify()         → mu_heat[5], mu_hum[4], mu_dist[4]                 │
   │  applyRules()      → mu_out[5] (44 luật, max aggregation)              │
   │  defuzzify()       → int targetPWM (CoG, 0–255)                        │
   └────────────────────────────────────────────────────────────────────────┘

6. rampMotorTo()          → kickstart→nhảy thẳng targetPWM, ramp ±20/cycle
7. webUpdateState()       → cập nhật state cho /data endpoint
8. displayUpdate()        → OLED 4 hàng
9. mqttPublish()          → mỗi 2000ms: sensors + output + status
```

### Giao diện OLED (128×64 px, 4 hàng × 16px)
```
┌──────────────────────────┐
│ T:31.5C  H:72%           │  y=0  – DHT22 raw
│ HI:35.2C  85cm           │  y=16 – Heat Index · khoảng cách
│ Fan:[======    ] 72%     │  y=32 – fillRect progress bar
│ [WARM.HUM.HIGH]          │  y=48 – AUTO: nhãn fuzzy dominant
│ [MAN:HIGH] hold=AUTO     │  y=48 – MANUAL: preset + gợi ý nút giữ
└──────────────────────────┘
```

---

## Hằng số & Pin (`config.h`)
```cpp
// --- WiFi / MQTT ---
#define WIFI_SSID        "Giang288"
#define WIFI_PASS        "2880008baccC@"
#define MQTT_BROKER      "broker.hivemq.com"
#define MQTT_PORT        1883
#define MQTT_CLIENT_ID   "smart_fan_esp32"

// --- Pins ---
#define DHT_PIN 4  |  TRIG_PIN 5  |  ECHO_PIN 18  |  PIR_PIN 19
#define MOTOR_IN1 26  |  MOTOR_IN2 27  |  LEDC_PIN 25

// --- LEDC ---
#define LEDC_FREQ_HZ    5000
#define LEDC_RESOLUTION 8       // 8-bit: 0–255

// --- Timing ---
#define LOOP_DELAY_MS    500
#define MQTT_INTERVAL_MS 2000
#define PIR_WARMUP_MS    30000  // warm-up HC-SR505
#define DHT_INTERVAL_MS  2000   // min interval giữa 2 lần đọc DHT22

// --- Presence (delta detection) ---
#define PRESENCE_HOLD_MS 120000 // grace period 2 phút sau lần cuối phát hiện
#define SONAR_BUF_SIZE   5      // rolling buffer cho delta detection
#define SONAR_DELTA_CM   20     // ngưỡng thay đổi khoảng cách → coi là chuyển động

// --- Motor ---
#define MAX_DIST_CM    300
#define RAMP_STEP      20   // tăng từ 5 → 20 để điều chỉnh tốc độ nhanh hơn 4×
#define PWM_MIN_START  130  // ngưỡng tối thiểu motor thực sự quay (đo thực tế L298N+12V)
#define PWM_KICKSTART  180  // PWM cấp 80ms để thắng ma sát tĩnh; sau đó nhảy thẳng lên target

// --- Button (manual control) ---
#define BTN_PIN        14   // nút bấm, active LOW (internal pull-up)
#define DEBOUNCE_MS    30
#define LONG_PRESS_MS  1500 // giữ >= 1.5s → về AUTO

// --- Manual PWM presets ---
#define MAN_PWM_LOW    70
#define MAN_PWM_MED    130
#define MAN_PWM_HIGH   190
#define MAN_PWM_MAX    255

// --- Web Server ---
#define WEB_PORT       80
```

---

## Điều khiển thủ công (Manual Control)

### Nút bấm vật lý (GPIO 14)
| Thao tác | Kết quả |
|---|---|
| Nhấn ngắn (< 1.5s) | Cycle preset: **AUTO → LOW → MED → HIGH → MAX → AUTO** |
| Giữ dài (≥ 1.5s) | Về **AUTO** ngay lập tức |

```
btnPreset: 0=AUTO, 1=LOW(70), 2=MED(130), 3=HIGH(190), 4=MAX(255)
```

### Khác biệt AUTO vs MANUAL
| | AUTO | MANUAL |
|---|---|---|
| Kiểm tra hiện diện | Có (tắt quạt nếu không có người) | Không (chạy theo preset) |
| Tốc độ | Fuzzy logic tính | Preset cố định |
| MQTT control | Vẫn hoạt động | Vẫn hoạt động (MQTT ghi đè nút) |

### MQTT và Web dashboard đều ghi đè được nút bấm
```json
{"mode":"MANUAL","pwm":200}   // set manual bất kỳ PWM (qua MQTT hoặc POST /control)
{"mode":"AUTO"}               // về AUTO, đồng bộ btnPreset=0
```
Ưu tiên: nếu cả MQTT và Web gửi lệnh cùng chu kỳ, MQTT được xử lý trước (thứ tự trong `loop()`).

---

## Lưu ý triển khai
- Motor một chiều: IN1=HIGH, IN2=LOW cố định; chỉ thay đổi LEDC (ENA).
- HC-SR505 góc phủ ~100°, tầm ~3–5m. Gắn cao, không hướng vào nguồn nhiệt.
- HC-SR04 Echo trả về 5V – NewPing xử lý nội bộ, thường không cần voltage divider.
- DHT22 cần tối thiểu 2s giữa hai lần đọc; dùng `millis()` thay `delay()`.
- ESP32 core v3.x: **không có** `ledcSetup()`/`ledcAttachPin()` → dùng `ledcAttach()`.
- MQTT mất kết nối → fuzzy vẫn chạy bình thường, reconnect thử lại mỗi 5 giây.
- `max({a,b,c})` initializer list không ổn định trên ESP32 toolchain → dùng `max(a,max(b,c))`.
- Tụ 100µF song song cực motor, tụ 0.1µF gần chân 3V3 của ESP32.
- `PWM_MIN_START` và `PWM_KICKSTART` cần đo thực tế theo motor + driver cụ thể.
