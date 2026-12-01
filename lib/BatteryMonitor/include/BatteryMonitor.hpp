#pragma once
#include <Arduino.h>

// ================================================================== //
//  BatteryMonitor — контроль напряжения батареи (1S Li-ion/LiPo)     //
//                                                                    //
//  Heltec V4 (variant Meshtastic): ADC GPIO1, ключ делителя GPIO37    //
//  = HIGH, множитель 4.9 × 1.045, аттенюация ADC_2_5db.               //
//                                                                    //
//  Значения по умолчанию переопределяются build_flags:               //
//    -D BAT_ADC_PIN=1 -D BAT_ADC_MULTIPLIER=5.1205f                   //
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
// 4.9 из примера Heltec × 1.045 (поправка на резистивный делитель) — как в
// variant Meshtastic для Heltec V4: ADC_MULTIPLIER 4.9 * 1.045.
#define BAT_ADC_MULTIPLIER       5.1205f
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
#ifndef BAT_SAMPLE_INTERVAL_MS
#define BAT_SAMPLE_INTERVAL_MS   5000
#endif
#ifndef BAT_SAMPLE_COUNT
#define BAT_SAMPLE_COUNT         16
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

    // Опрос не чаще BAT_SAMPLE_INTERVAL_MS. Вызывается из UI-задачи
    // (oledTask), при первом вызове делает замер сразу.
    void update();

    bool  valid()   const { return _valid;   }  // измерение правдоподобно
    float voltage() const { return _voltage; }  // В; NAN, если нет данных
    int   percent() const { return _percent; }  // 0..100; -1, если нет данных

private:
    BatteryMonitor() = default;
    BatteryMonitor(const BatteryMonitor&)            = delete;
    BatteryMonitor& operator=(const BatteryMonitor&) = delete;

    void sample();

    float    _voltage      = NAN;
    int      _percent      = -1;
    bool     _valid        = false;
    bool     _ready        = false;
    bool     _loggedFirst  = false;
    uint32_t _lastSampleMs = 0;
};
