#include "BatteryMonitor.hpp"

// ================================================================== //
//  Кривая разряда Li-ion (1S): напряжение покоя → заряд, %           //
//  Сетка из 19 точек (4.20 → 3.30 В) по типовой OCV-кривой LiPo,     //
//  между точками — линейная интерполяция. Значения типовые.          //
// ================================================================== //
static int voltageToPercent(float v) {
    struct Point { float v; int p; };
    static const Point kCurve[] = {
        {4.20f, 100}, {4.15f, 95}, {4.10f, 89}, {4.05f, 84}, {4.00f, 78},
        {3.95f, 71},  {3.90f, 64}, {3.85f, 57}, {3.80f, 50}, {3.75f, 42},
        {3.70f, 33},  {3.65f, 24}, {3.60f, 15}, {3.55f, 9},  {3.50f, 6},
        {3.45f, 3},   {3.40f, 2},  {3.35f, 1},  {3.30f, 0}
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

bool BatteryMonitor::dividerEnabled() const {
#if BAT_MEAS_EN_ENABLED
    return digitalRead(BAT_MEAS_EN_PIN) == HIGH;
#else
    return false;   // пин включения не используется — состоянием не управляем
#endif
}

void BatteryMonitor::update() {
    if (!_ready) begin();

    const uint32_t now = millis();
    if (_lastSampleMs != 0 && (now - _lastSampleMs) < BAT_SAMPLE_STEP_MS) return;
    _lastSampleMs = (now == 0) ? 1 : now;

    // Один отсчёт окна: среднее BAT_FAST_SAMPLES быстрых чтений — только
    // чтобы придавить шум АЦП. Просадки нагрузки снимаются медианой окна.
    uint32_t sumMv = 0;
    for (uint8_t i = 0; i < BAT_FAST_SAMPLES; ++i) {
        sumMv += analogReadMilliVolts(BAT_ADC_PIN);
    }
    addSample((uint16_t)(sumMv / BAT_FAST_SAMPLES));
}

void BatteryMonitor::addSample(uint16_t mv) {
    _lastRawMv = mv;

    _window[_windowIndex] = mv;
    _windowIndex = (uint8_t)((_windowIndex + 1) % BAT_WINDOW_SAMPLES);
    if (_windowCount < BAT_WINDOW_SAMPLES) ++_windowCount;
    if (_windowCount < BAT_WINDOW_SAMPLES) return;   // окно ещё не полное

    applyWindow();
}

// Окно заполнено: медиана (устойчива к провалам Wi-Fi TX и выбросам шума)
// → EMA между окнами → voltage()/percent(). Работа занимает микросекунды
// и выполняется раз в окно (~3.2 с), задача UI не блокируется.
void BatteryMonitor::applyWindow() {
    uint16_t sorted[BAT_WINDOW_SAMPLES];
    for (uint8_t i = 0; i < BAT_WINDOW_SAMPLES; ++i) sorted[i] = _window[i];

    for (uint8_t i = 1; i < BAT_WINDOW_SAMPLES; ++i) {   // сортировка вставками
        const uint16_t v = sorted[i];
        int8_t j = (int8_t)(i - 1);
        while (j >= 0 && sorted[j] > v) {
            sorted[j + 1] = sorted[j];
            --j;
        }
        sorted[j + 1] = v;
    }

    _minMv = sorted[0];
    _maxMv = sorted[BAT_WINDOW_SAMPLES - 1];
    if ((BAT_WINDOW_SAMPLES & 1) == 0) {
        _medianMv = (uint16_t)(((uint32_t)sorted[BAT_WINDOW_SAMPLES / 2 - 1] +
                                sorted[BAT_WINDOW_SAMPLES / 2] + 1) / 2);
    } else {
        _medianMv = sorted[BAT_WINDOW_SAMPLES / 2];
    }
    ++_windowTotal;

    const float vbat = (float)_medianMv / 1000.0f * BAT_ADC_MULTIPLIER;

    // Без батареи делитель даёт ~0 В; при неверном множителе значение
    // уходит за пределы 1S Li-ion. В обоих случаях показываем «--».
    if (vbat < BAT_VALID_MIN_V || vbat > BAT_VALID_MAX_V) {
        if (!_loggedFirst || _valid) {
            Serial.printf("[BatteryMonitor] нет данных (Vbat=%.2f V, медиана %u мВ, окно %u..%u мВ)\n",
                          (double)vbat, (unsigned)_medianMv,
                          (unsigned)_minMv, (unsigned)_maxMv);
        }
        _loggedFirst  = true;
        _voltage      = NAN;
        _percent      = -1;
        _valid        = false;
        _filterPrimed = false;   // после восстановления стартуем с нового значения
        return;
    }

    if (!_filterPrimed) {
        _voltage      = vbat;
        _filterPrimed = true;
    } else {
        _voltage += BAT_FILTER_ALPHA * (vbat - _voltage);
    }

    _percent = voltageToPercent(_voltage);
    _valid   = true;

    // Медиана и границы окна печатаются для калибровки множителя по
    // мультиметру: первый валидный замер всегда, дальше — каждые
    // BAT_LOG_WINDOWS окон.
    if (!_loggedFirst) {
        _loggedFirst = true;
        Serial.printf("[BatteryMonitor] Vbat=%.2f V (медиана %u мВ, окно %u..%u мВ, ×%.4f) → %d%%\n",
                      (double)_voltage, (unsigned)_medianMv,
                      (unsigned)_minMv, (unsigned)_maxMv,
                      (double)BAT_ADC_MULTIPLIER, _percent);
    }
#if BAT_LOG_WINDOWS > 0
    if ((_windowTotal % BAT_LOG_WINDOWS) == 0) {
        Serial.printf("[BatteryMonitor] V=%.2f V (медиана %u, окно %u..%u мВ) → %d%%\n",
                      (double)_voltage, (unsigned)_medianMv,
                      (unsigned)_minMv, (unsigned)_maxMv, _percent);
    }
#endif
}
