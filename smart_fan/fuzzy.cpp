#include "fuzzy.h"

// ---------------------------------------------------------------------------
// Membership functions
// ---------------------------------------------------------------------------

static float trapMF(float x, float a, float b, float c, float d) {
    if (x <= a || x >= d) return 0.0f;
    if (x >= b && x <= c) return 1.0f;
    if (x < b)  return (x - a) / (b - a);
    return (d - x) / (d - c);
}

static float triMF(float x, float a, float b, float c) {
    if (x <= a || x >= c) return 0.0f;
    if (x <= b) return (x - a) / (b - a);
    return (c - x) / (c - b);
}

// ---------------------------------------------------------------------------
// Heat Index (Steadman)
// ---------------------------------------------------------------------------

float calcHeatIndex(float t, float h) {
    return -8.78469f
        + 1.61139f  * t
        + 2.33855f  * h
        - 0.14611f  * t * h
        - 0.01230f  * t * t
        - 0.01642f  * h * h
        + 0.00221f  * t * t * h
        + 0.00072f  * t * h * h
        - 0.000003582f * t * t * h * h;
}

// ---------------------------------------------------------------------------
// Fuzzification
// ---------------------------------------------------------------------------

void fuzzify(float heatIdx, float humidity, float dist, FuzzyResult &r) {
    // Heat Index (15–50 °C)
    r.mu_heat[HI_COLD]   = trapMF(heatIdx, 15, 15, 18, 22);
    r.mu_heat[HI_COOL]   = triMF (heatIdx, 18, 22, 26);
    r.mu_heat[HI_NORMAL] = triMF (heatIdx, 23, 27, 31);
    r.mu_heat[HI_WARM]   = triMF (heatIdx, 28, 32, 36);
    r.mu_heat[HI_HOT]    = trapMF(heatIdx, 34, 38, 50, 50);

    // Humidity (30–95 %)
    r.mu_hum[HU_DRY]        = trapMF(humidity, 30, 30, 40, 50);
    r.mu_hum[HU_COMFORT]    = triMF (humidity, 40, 55, 65);
    r.mu_hum[HU_HUMID]      = triMF (humidity, 58, 68, 78);
    r.mu_hum[HU_VERY_HUMID] = trapMF(humidity, 72, 82, 95, 95);

    // Distance (0–300 cm)
    r.mu_dist[DI_NEAR]     = trapMF(dist,  0,   0,  40,  80);
    r.mu_dist[DI_MEDIUM]   = triMF (dist,  50, 100, 150);
    r.mu_dist[DI_FAR]      = triMF (dist, 120, 180, 240);
    r.mu_dist[DI_VERY_FAR] = trapMF(dist, 200, 260, 300, 300);

    // Dominant labels for display
    r.domHeat = 0;
    for (int i = 1; i < 5; i++)
        if (r.mu_heat[i] > r.mu_heat[r.domHeat]) r.domHeat = i;

    r.domHum = 0;
    for (int i = 1; i < 4; i++)
        if (r.mu_hum[i] > r.mu_hum[r.domHum]) r.domHum = i;
}

// ---------------------------------------------------------------------------
// Rule application – 40 rules, Mamdani min-max
// ---------------------------------------------------------------------------

static inline void fireRule(float *mu_out, uint8_t out, float strength) {
    if (strength > mu_out[out]) mu_out[out] = strength;
}

static inline float ruleStr(float a, float b, float c) {
    return min(a, min(b, c));
}

void applyRules(FuzzyResult &r) {
    for (int i = 0; i < 5; i++) r.mu_out[i] = 0.0f;

    float *mH  = r.mu_heat;
    float *mHu = r.mu_hum;
    float *mD  = r.mu_dist;

    // Thiết kế khoảng cách như "hệ số bù suy giảm luồng gió":
    //   NEAR     → giảm 1 bậc (gần quạt, gió mạnh dù tốc độ thấp)
    //   MEDIUM   → giữ nguyên (khoảng chuẩn)
    //   FAR      → tăng 1 bậc (bù suy giảm khoảng cách)
    //   VERY_FAR → giảm lại (quạt không với tới hiệu quả, trừ nóng+ẩm)

    float anyDist    = max(mD[DI_NEAR], max(mD[DI_MEDIUM], max(mD[DI_FAR], mD[DI_VERY_FAR])));
    float dcHum      = max(mHu[HU_DRY],   mHu[HU_COMFORT]);       // DRY hoặc COMFORT
    float hvHum      = max(mHu[HU_HUMID], mHu[HU_VERY_HUMID]);    // HUMID hoặc VERY_HUMID
    float nearMed    = max(mD[DI_NEAR],   mD[DI_MEDIUM]);
    float medFar     = max(mD[DI_MEDIUM], mD[DI_FAR]);
    float nearMedFar = max(nearMed,       mD[DI_FAR]);
    float nonFarDist = max(mD[DI_NEAR],   max(mD[DI_MEDIUM], mD[DI_VERY_FAR]));

    // ── COLD: tắt hoàn toàn ──────────────────────────────────────────────────
    fireRule(r.mu_out, FO_OFF, min(mH[HI_COLD], anyDist));

    // ── COOL ──────────────────────────────────────────────────────────────────
    // Mát → quạt chủ yếu để giải ẩm, không cần làm mát
    // DRY/COMFORT: chỉ FAR mới cần LOW (tuần hoàn không khí), còn lại OFF
    float cool = mH[HI_COOL];
    fireRule(r.mu_out, FO_OFF,    min(cool, min(dcHum, nonFarDist)));
    fireRule(r.mu_out, FO_LOW,    ruleStr(cool, dcHum,             mD[DI_FAR]));
    // HUMID: LOW ở gần/vừa, MEDIUM ở xa để bù khoảng cách
    fireRule(r.mu_out, FO_LOW,    ruleStr(cool, mHu[HU_HUMID],     nearMed));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(cool, mHu[HU_HUMID],     mD[DI_FAR]));
    fireRule(r.mu_out, FO_OFF,    ruleStr(cool, mHu[HU_HUMID],     mD[DI_VERY_FAR]));
    // VERY_HUMID: tăng bậc vì độ ẩm cao gây khó chịu kể cả trời mát
    fireRule(r.mu_out, FO_LOW,    ruleStr(cool, mHu[HU_VERY_HUMID], mD[DI_NEAR]));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(cool, mHu[HU_VERY_HUMID], mD[DI_MEDIUM]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(cool, mHu[HU_VERY_HUMID], mD[DI_FAR]));
    fireRule(r.mu_out, FO_LOW,    ruleStr(cool, mHu[HU_VERY_HUMID], mD[DI_VERY_FAR]));

    // ── NORMAL ────────────────────────────────────────────────────────────────
    // Nhiệt độ vừa → cần quạt; khoảng cách quyết định công suất bù
    float norm = mH[HI_NORMAL];
    // DRY: nhu cầu thấp nhất, tắt ở VERY_FAR vì không hiệu quả
    fireRule(r.mu_out, FO_LOW,    ruleStr(norm, mHu[HU_DRY],        nearMed));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(norm, mHu[HU_DRY],        mD[DI_FAR]));
    fireRule(r.mu_out, FO_OFF,    ruleStr(norm, mHu[HU_DRY],        mD[DI_VERY_FAR]));
    // COMFORT: tăng dần theo khoảng cách
    fireRule(r.mu_out, FO_LOW,    ruleStr(norm, mHu[HU_COMFORT],    mD[DI_NEAR]));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(norm, mHu[HU_COMFORT],    mD[DI_MEDIUM]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(norm, mHu[HU_COMFORT],    mD[DI_FAR]));
    fireRule(r.mu_out, FO_LOW,    ruleStr(norm, mHu[HU_COMFORT],    mD[DI_VERY_FAR]));
    // HUMID: MEDIUM cơ sở, HIGH ở MED/FAR
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(norm, mHu[HU_HUMID],      mD[DI_NEAR]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(norm, mHu[HU_HUMID],      medFar));
    fireRule(r.mu_out, FO_LOW,    ruleStr(norm, mHu[HU_HUMID],      mD[DI_VERY_FAR]));
    // VERY_HUMID: MAX ở FAR để bù đồng thời khoảng cách + độ ẩm cao
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(norm, mHu[HU_VERY_HUMID], mD[DI_NEAR]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(norm, mHu[HU_VERY_HUMID], mD[DI_MEDIUM]));
    fireRule(r.mu_out, FO_MAX,    ruleStr(norm, mHu[HU_VERY_HUMID], mD[DI_FAR]));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(norm, mHu[HU_VERY_HUMID], mD[DI_VERY_FAR]));

    // ── WARM ──────────────────────────────────────────────────────────────────
    // Nóng → ưu tiên làm mát; NEAR không cần MAX vì gần quạt đã rất hiệu quả
    float warm = mH[HI_WARM];
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(warm, mHu[HU_DRY],        mD[DI_NEAR]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(warm, mHu[HU_DRY],        medFar));
    fireRule(r.mu_out, FO_LOW,    ruleStr(warm, mHu[HU_DRY],        mD[DI_VERY_FAR]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(warm, mHu[HU_COMFORT],    nearMed));
    fireRule(r.mu_out, FO_MAX,    ruleStr(warm, mHu[HU_COMFORT],    mD[DI_FAR]));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(warm, mHu[HU_COMFORT],    mD[DI_VERY_FAR]));
    // HUMID/VERY_HUMID: giữ HIGH ở VERY_FAR (nóng+ẩm vẫn cần quạt dù xa)
    fireRule(r.mu_out, FO_HIGH,   ruleStr(warm, mHu[HU_HUMID],      mD[DI_NEAR]));
    fireRule(r.mu_out, FO_MAX,    ruleStr(warm, mHu[HU_HUMID],      medFar));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(warm, mHu[HU_HUMID],      mD[DI_VERY_FAR]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(warm, mHu[HU_VERY_HUMID], mD[DI_NEAR]));
    fireRule(r.mu_out, FO_MAX,    ruleStr(warm, mHu[HU_VERY_HUMID], medFar));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(warm, mHu[HU_VERY_HUMID], mD[DI_VERY_FAR]));

    // ── HOT ───────────────────────────────────────────────────────────────────
    // Cực nóng → ưu tiên tuyệt đối; NEAR dùng HIGH (đủ hiệu quả khi gần)
    // VERY_FAR: giảm DRY→MEDIUM (không hiệu quả), giữ HIGH nếu ẩm (sức khỏe)
    float hot = mH[HI_HOT];
    fireRule(r.mu_out, FO_HIGH,   ruleStr(hot, mHu[HU_DRY],        nearMed));
    fireRule(r.mu_out, FO_MAX,    ruleStr(hot, mHu[HU_DRY],        mD[DI_FAR]));
    fireRule(r.mu_out, FO_MEDIUM, ruleStr(hot, mHu[HU_DRY],        mD[DI_VERY_FAR]));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(hot, mHu[HU_COMFORT],    mD[DI_NEAR]));
    fireRule(r.mu_out, FO_MAX,    ruleStr(hot, mHu[HU_COMFORT],    medFar));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(hot, mHu[HU_COMFORT],    mD[DI_VERY_FAR]));
    fireRule(r.mu_out, FO_MAX,    ruleStr(hot, hvHum,              nearMedFar));
    fireRule(r.mu_out, FO_HIGH,   ruleStr(hot, hvHum,              mD[DI_VERY_FAR]));
}

// ---------------------------------------------------------------------------
// Defuzzification – Center of Gravity (CoG)
// Output MF centroids: OFF=0, LOW=70, MEDIUM=130, HIGH=190, MAX=247
// ---------------------------------------------------------------------------

int defuzzify(FuzzyResult &r) {
    const float centroids[5] = {0.0f, 70.0f, 130.0f, 190.0f, 247.0f};
    float num = 0.0f, den = 0.0f;
    for (int i = 0; i < 5; i++) {
        num += r.mu_out[i] * centroids[i];
        den += r.mu_out[i];
    }
    if (den < 0.001f) return 0;

    int pwm = (int)(num / den + 0.5f);
    pwm = constrain(pwm, 0, 255);

    // dominant output label
    r.domOut = 0;
    for (int i = 1; i < 5; i++)
        if (r.mu_out[i] > r.mu_out[r.domOut]) r.domOut = i;

    r.pwm = pwm;
    return pwm;
}

// ---------------------------------------------------------------------------
// Label strings
// ---------------------------------------------------------------------------

const char* heatLabel(uint8_t idx) {
    const char* lbl[] = {"COLD","COOL","NORM","WARM","HOT"};
    return (idx < 5) ? lbl[idx] : "?";
}

const char* humLabel(uint8_t idx) {
    const char* lbl[] = {"DRY","COMF","HUM","VHUM"};
    return (idx < 4) ? lbl[idx] : "?";
}

const char* fanLabel(uint8_t idx) {
    const char* lbl[] = {"OFF","LOW","MED","HIGH","MAX"};
    return (idx < 5) ? lbl[idx] : "?";
}
