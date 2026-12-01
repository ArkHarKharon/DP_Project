#include "BatteryMonitor.hpp"

// ================================================================== //
//  Кривая разряда Li-ion (1S): напряжение покоя → заряд, %           //
//  Между точками — линейная интерполяция. Значения типовые.          //
// ================================================================== //
static int voltageToPercent(float v) {
    struct Point { float v; int p; };
    static const Point kCurve[] = {
        {4.20f, 100}, {4.10f, 90}, {4.00f, 80}, {3.90f, 65},
        {3.80f, 45},  {3.70f, 25}, {3.60f, 12}, {3.50f, 5}, {3.30f, 0}
    };
    const size_t n = sizeof(kCurve) / sizeof(kCurve[0]);

    if (v >= kCurve[0].v)     return 100;
    if (v <= kCurve[n - 1].v) return 0;

    for (size_t i = 1; i < n; ++i) {
        if (v >= kCurve[i].v) {
            const float k = (v - kCurve[i].v) / (kCurve[i - 1].v - kCurve[i].v);
            const float p = kCurve[i].p + k * (kCurve[i - 1].p - kCurve[i].p);
            return (int)(p + 0.5f);
        }
    }
    return 0;
}

BatteryMonitor& BatteryMonitor::instance() {
    static BatteryMonitor inst;
    return inst;
}

void BatteryMonitor::begin() {
    analogReadResolution(12);                         // 0..4095
    analogSetPinAttenuation(BAT_ADC_PIN, BAT_ADC_ATTEN);   // высокоомный делитель

#if BAT_MEAS_EN_ENABLED
    // На Heltec V3.2/V4 делитель батареи включается этим пином.
    pinMode(BAT_MEAS_EN_PIN, OUTPUT);

    // Диагностика: сравнение показаний при выключенном и включённом ключе.
    // Разница подтверждает, что пин управления действительно наш.
    digitalWrite(BAT_MEAS_EN_PIN, LOW);
    delay(2);
    const uint32_t mvOff = analogReadMilliVolts(BAT_ADC_PIN);
    digitalWrite(BAT_MEAS_EN_PIN, HIGH);
    delay(5);   // дать делителю выйти на режим
    const uint32_t mvOn = analogReadMilliVolts(BAT_ADC_PIN);
    Serial.printf("[BatteryMonitor] диагностика: EN=LOW %u mV, EN=HIGH %u mV\n",
                  (unsigned)mvOff, (unsigned)mvOn);
#endif

    _ready        = true;
    _lastSampleMs = 0;   // первый update() сделает замер сразу

#if BAT_MEAS_EN_ENABLED
    Serial.printf("[BatteryMonitor] ADC GPIO%d ×%.2f, делитель включается GPIO%d=HIGH\n",
                  BAT_ADC_PIN, (double)BAT_ADC_MULTIPLIER, BAT_MEAS_EN_PIN);
#else
    Serial.printf("[BatteryMonitor] ADC GPIO%d ×%.2f, пин включения не используется\n",
                  BAT_ADC_PIN, (double)BAT_ADC_MULTIPLIER);
#endif
}

void BatteryMonitor::update() {
    if (!_ready) begin();

    const uint32_t now = millis();
    if (_lastSampleMs != 0 && (now - _lastSampleMs) < BAT_SAMPLE_INTERVAL_MS) return;
    _lastSampleMs = (now == 0) ? 1 : now;

    sample();
}

void BatteryMonitor::sample() {
    uint32_t sumMv = 0;
    for (uint8_t i = 0; i < BAT_SAMPLE_COUNT; ++i) {
        sumMv += analogReadMilliVolts(BAT_ADC_PIN);
    }

    const float adcV = (float)sumMv / (float)BAT_SAMPLE_COUNT / 1000.0f;
    const float vbat = adcV * BAT_ADC_MULTIPLIER;

    // Первый замер печатаем всегда: видно реальное напряжение и уровень АЦП,
    // даже если данные вне диапазона — это нужно для калибровки делителя.
    if (!_loggedFirst) {
        _loggedFirst = true;
        const bool plausible = (vbat >= BAT_VALID_MIN_V && vbat <= BAT_VALID_MAX_V);
        Serial.printf("[BatteryMonitor] Vbat=%.2f V (ADC=%.0f mV)%s\n",
                      (double)vbat, (double)(adcV * 1000.0f),
                      plausible ? "" : " — вне диапазона");
    }

    // Без батареи делитель даёт ~0 В; при неверном множителе значение
    // уходит за пределы 1S Li-ion. В обоих случаях показываем «--».
    if (vbat < BAT_VALID_MIN_V || vbat > BAT_VALID_MAX_V) {
        if (_valid) {
            Serial.printf("[BatteryMonitor] нет данных (%.2f V)\n", (double)vbat);
        }
        _voltage = NAN;
        _percent = -1;
        _valid   = false;
        return;
    }

    _voltage = vbat;
    _percent = voltageToPercent(vbat);
    _valid   = true;
}
