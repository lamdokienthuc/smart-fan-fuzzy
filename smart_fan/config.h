#pragma once

// --- WiFi / MQTT ---
#define WIFI_SSID        "Giang288"
#define WIFI_PASS        "2880008baccC@"
#define MQTT_BROKER      "broker.hivemq.com"
#define MQTT_PORT        1883
#define MQTT_CLIENT_ID   "smart_fan_esp32"

// --- Pins ---
#define DHT_PIN          4
#define DHT_TYPE         DHT22
#define TRIG_PIN         5
#define ECHO_PIN         18
#define PIR_PIN          19
#define MOTOR_IN1        26
#define MOTOR_IN2        27

// --- LEDC (ESP32 PWM, core v3.x: ledcAttach dùng pin trực tiếp) ---
#define LEDC_PIN         25
#define LEDC_FREQ_HZ     5000
#define LEDC_RESOLUTION  8   // 8-bit: 0–255

// --- OLED ---
#define OLED_ADDR        0x3C
#define SCREEN_W         128
#define SCREEN_H         64

// --- Timing ---
#define LOOP_DELAY_MS    500
#define MQTT_INTERVAL_MS 2000
#define PIR_WARMUP_MS      30000
#define DHT_INTERVAL_MS    2000
#define PRESENCE_HOLD_MS   120000 // grace period 2 phút sau lần cuối phát hiện
#define SONAR_BUF_SIZE     5      // số mẫu rolling buffer cho delta detection
#define SONAR_DELTA_CM     20     // ngưỡng thay đổi khoảng cách (cm) → coi là chuyển động

// --- Limits ---
#define MAX_DIST_CM      300
#define RAMP_STEP        20
#define PWM_MIN_START    130   // ngưỡng tối thiểu motor thực sự quay (đo thực tế)
#define PWM_KICKSTART    180   // PWM cấp 1 chu kỳ để thắng ma sát tĩnh khi khởi động

// --- Button (manual control) ---
#define BTN_PIN          14    // nút bấm vật lý, active LOW (internal pull-up)
#define DEBOUNCE_MS      30
#define LONG_PRESS_MS    1500  // giữ >= 1.5s → trở về AUTO

// --- Manual PWM presets (tương ứng centroid của output MF) ---
#define MAN_PWM_LOW      70
#define MAN_PWM_MED      130
#define MAN_PWM_HIGH     190
#define MAN_PWM_MAX      255

// --- Web Server ---
#define WEB_PORT         80

// --- MQTT Topics ---
#define TOPIC_SENSORS    "smartfan/sensors"
#define TOPIC_OUTPUT     "smartfan/output"
#define TOPIC_STATUS     "smartfan/status"
#define TOPIC_CONTROL    "smartfan/control"
