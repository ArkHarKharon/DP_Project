#pragma once
#include <Arduino.h>

// ================================================================== //
//  BatteryMonitor — контроль напряжения батареи (1S Li-ion/LiPo)     //
//                                                                    //
//  Heltec V4 (variant Meshtastic): ADC GPIO1, ключ делителя GPIO37    //
//  = HIGH, множитель 4.96 (измерено: номинал 4.9 + допуск делителя),  //
//  аттенюация ADC_2_5db.                                              //
//                                                                    //
//  Замер — окном: один отсчёт раз в BAT_SAMPLE_STEP_MS, окно из       //
//  BAT_WINDOW_SAMPLES отсчётов (16 × 200 мс ≈ 3.2 с) → медиана (её не //
//  сдвигают провалы Wi-Fi TX и выбросы шума) → EMA по медианам. Окно  //
//  набирается по одному отсчёту за вызов update(), а update() и так   //
//  вызывается из oledTask каждые 50 мс — задача не блокируется.       //
//                                                                    //
//  Значения по умолчанию переопределяются build_flags:               //
//    -D BAT_ADC_PIN=1 -D BAT_ADC_MULTIPLIER=4.96f                     //
//    -D BAT_ADC_ATTEN=ADC_11db -D BAT_MEAS_EN_ENABLED=0               //
//  Если на плате делитель подключён постоянно или GPIO37 занят —     //
//  поставьте BAT_MEAS_EN_ENABLED=0.                                  //
//                                                                    //
//  Процент заряда — оценочный (типовая кривая Li-ion, напряжение     //
//  покоя); под нагрузкой и при заряде значение смещается.            //
// ================================================================== //

#ifndef BAT_ADC_PIN
#define BAT_ADC_PIN              1
#endif
#ifndef BAT_ADC_MULTIPLIER
// Делитель батареи Heltec V4: номинал 4.9 (эталон meshtastic heltec_v4 пишет
// 4.9 * 1.045; поправка 1.045 нужна их пути чтения и нам не подходит).
// Замеры мультиметром 2026-12-21: батарея 3.62 В, GPIO1 0.73 В → отношение 4.96;
// при этом АЦП показал медиану 729–730 мВ, т.е. совпал с 0.73 В по мультиметру
// (analogReadMilliVolts на ADC_2_5db точен). Итог: множитель 4.96 — фактическое
// отношение делителя с допуском резисторов: 0.7295 × 4.96 = 3.62 В.
#define BAT_ADC_MULTIPLIER       4.96f
#endif
#ifndef BAT_ADC_ATTEN
// 2.5 dB: делитель высокоомный, меньшее ослабление точнее (Meshtastic V4).
#define BAT_ADC_ATTEN            ADC_2_5db
#endif
#ifndef BAT_MEAS_EN_PIN
#define BAT_MEAS_EN_PIN          37
#endif
#ifndef BAT_MEAS_EN_ENABLED
#define BAT_MEAS_EN_ENABLED      1
#endif
// Шаг одного отсчёта внутри окна. update() вызывается из oledTask каждые
// 50 мс, поэтому шаг кратен 50 мс; окно = BAT_WINDOW_SAMPLES × этот шаг.
#ifndef BAT_SAMPLE_STEP_MS
#define BAT_SAMPLE_STEP_MS       200
#endif
// Число отсчётов в окне (чётное: медиана — среднее двух средних).
#ifndef BAT_WINDOW_SAMPLES
#define BAT_WINDOW_SAMPLES       16
#endif
// Быстрых чтений АЦП на один отсчёт — только усреднение шума.
#ifndef BAT_FAST_SAMPLES
#define BAT_FAST_SAMPLES         4
#endif
// EMA по медианам окон: 0.25 → постоянная времени ≈ 4 окна (≈13 с).
#ifndef BAT_FILTER_ALPHA
#define BAT_FILTER_ALPHA         0.25f
#endif
// Логировать медиану каждого N-го окна (калибровка по Serial); 0 — выкл.
#ifndef BAT_LOG_WINDOWS
#define BAT_LOG_WINDOWS          10
#endif
#ifndef BAT_VALID_MIN_V
#define BAT_VALID_MIN_V          2.5f
#endif
#ifndef BAT_VALID_MAX_V
#define BAT_VALID_MAX_V          4.6f
#endif

class BatteryMonitor {
public:
    static BatteryMonitor& instance();

    // Настройка АЦП и пина включения делителя. Идемпотентно.
    void begin();

    // Опрос: один отсчёт раз в BAT_SAMPLE_STEP_MS; когда окно из
    // BAT_WINDOW_SAMPLES отсчётов собрано — медиана → EMA → voltage()/percent().
    // Вызывается из UI-задачи (oledTask) каждые 50 мс и не блокирует её.
    void update();

    bool  valid()   const { return _valid;   }  // измерение правдоподобно
    float voltage() const { return _voltage; }  // EMA по медианам, В; NAN — нет данных
    int   percent() const { return _percent; }  // 0..100; -1, если нет данных

    // Диагностика для калибровки множителя (Serial и GET /api/system/status).
    uint16_t rawMv()    const { return _lastRawMv; }   // последний отсчёт, мВ
    uint16_t windowMv() const { return _medianMv;  }   // медиана последнего окна, мВ
    uint16_t minMv()    const { return _minMv;     }
    uint16_t maxMv()    const { return _maxMv;     }
    uint8_t  samples()  const { return _windowCount; }
    uint32_t windows()  const { return _windowTotal; }  // сколько окон посчитано

    // Диагностика энергосбережения: ключ делителя (BAT_MEAS_EN_PIN) сейчас HIGH.
    // Делитель, оставленный включённым между замерами, — постоянная утечка;
    // фактическое состояние отдаётся в /api/system/status → battery.dividerOn.
    bool dividerEnabled() const;

private:
    BatteryMonitor() = default;
    BatteryMonitor(const BatteryMonitor&)            = delete;
    BatteryMonitor& operator=(const BatteryMonitor&) = delete;

    void addSample(uint16_t mv);
    void applyWindow();

    float    _voltage      = NAN;
    int      _percent      = -1;
    bool     _valid        = false;
    bool     _ready        = false;
    bool     _loggedFirst  = false;
    bool     _filterPrimed = false;   // EMA стартует с первого валидного окна
    uint32_t _lastSampleMs = 0;

    uint16_t _window[BAT_WINDOW_SAMPLES] = {0};  // кольцевой буфер окна, мВ
    uint8_t  _windowIndex  = 0;
    uint8_t  _windowCount  = 0;
    uint32_t _windowTotal  = 0;
    uint16_t _lastRawMv    = 0;
    uint16_t _medianMv     = 0;
    uint16_t _minMv        = 0;
    uint16_t _maxMv        = 0;
};
