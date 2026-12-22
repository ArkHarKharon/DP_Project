#pragma once
// ================================================================== //
//  BoardPins.hpp — пины Heltec WiFi LoRa 32 v4                   //
//  Источник: variants/heltec_V4/pins_arduino.h                      //
// ================================================================== //

// Официальные пины из pins_arduino.h уже определены через variants/
// Здесь только добавляем удобные алиасы для нашего кода

// ---- OLED ---------------------------------------------------
// SDA_OLED = 17, SCL_OLED = 18, RST_OLED = 21  (из pins_arduino.h)
#ifndef OLED_SDA
  #define OLED_SDA SDA_OLED   // 17
#endif
#ifndef OLED_SCL
  #define OLED_SCL SCL_OLED   // 18
#endif
#ifndef OLED_RST
  #define OLED_RST RST_OLED   // 21
#endif

// ---- Сенсорная шина Wire1 -----------------------------------
// Используем SDA=4, SCL=3 из pins_arduino.h (основные пины I2C)
#ifndef WIRE1_SDA
  #define WIRE1_SDA SDA    // 4
#endif
#ifndef WIRE1_SCL
  #define WIRE1_SCL SCL    // 3
#endif

// ---- LED и кнопка -------------------------------------------
// LED_BUILTIN = 35, BOOT_KEY = 0 определены в pins_arduino.h

// ---- RS485 (Heltec v4 безопасные пины) ----------------------
#define RS485_V4_TX    47
#define RS485_V4_RX    48
#define RS485_V4_DE    45
#define RS485_V4_RE    46
#define RS485_V4_UART   2
#define RS485_V4_BAUD   9600

// ---- Питание внешних устройств ------------------------------
// Vext = 36 (из pins_arduino.h) — управление питанием переферии
#ifndef VEXT_PIN
  #define VEXT_PIN Vext    // 36
#endif

#ifndef STEP_PIN
  #define STEP_PIN 39
#endif

#ifndef DIR_PIN
  #define DIR_PIN 40
#endif

// ---- Энергосбережение (build_flags) -------------------------
// Модемный сон Wi-Fi (WIFI_PS_MIN_MODEM): основной резерв по току для
// автономной работы — минус десятки мА, цена — +50…100 мс к отклику HTTP.
// Отключить: -D POWER_WIFI_MODEM_SLEEP=0
#ifndef POWER_WIFI_MODEM_SLEEP
  #define POWER_WIFI_MODEM_SLEEP 1
#endif

// Режим Wi-Fi power save (действует при POWER_WIFI_MODEM_SLEEP=1):
//   1 — WIFI_PS_MIN_MODEM (по умолчанию): просыпается на каждый маяк;
//   2 — WIFI_PS_MAX_MODEM: только на DTIM-маяки (экономнее, если DTIM > 1);
//   0 — WIFI_PS_NONE: не экономить.
// Вызывается в WiFiManager::connectSTA() ПОСЛЕ WiFi.mode(WIFI_STA): до этого
// setSleep() в arduino-esp32 2.0.17 не применяется (см. комментарий в begin()).
// Фактический режим — /api/system/status → wifi.psMode / psModeName.
#ifndef POWER_WIFI_PS_MODE
  #define POWER_WIFI_PS_MODE 1
#endif

// Частота CPU после старта, МГц. 80 вместо 240 — минус ~15…25 мА в простое;
// Wi-Fi, AsyncTCP и задачи проекта на 80 МГц работают. 0 — не трогать.
// Отключить: -D POWER_CPU_FREQ_MHZ=240
#ifndef POWER_CPU_FREQ_MHZ
  #define POWER_CPU_FREQ_MHZ 80
#endif

// ---- LoRa FEM / PA (Heltec V4.2 и V4.3) ----------------------
// Внешний RF-фронтенд платы: GC1109 (V4.2) или KCT8103L (V4.3).
// Пины управления (эталон: meshtastic variants/esp32s3/heltec_v4):
//   GPIO7  LORA_PA_POWER — EN LDO питания FEM (VCC0/VCC1)
//   GPIO2  CSD           — HIGH = чип включён
//   GPIO46 CPS           — HIGH = полный PA (у V4.3 роль CPS у DIO2, CTX = GPIO5)
// LoRa в прошивке не используется, а после сброса эти пины свободны и плавают:
// замер 2026-12-21 показал на GPIO7 2.13 В — выше порога EN LDO (~1.2 В), то
// есть МШУ мог оставаться запитанным. Поэтому FEM явно гасится в setup().
// Отключить: -D POWER_LORA_FEM_OFF=0
#ifndef POWER_LORA_FEM_OFF
  #define POWER_LORA_FEM_OFF 1
#endif
#ifndef LORA_FEM_PIN_POWER
  #define LORA_FEM_PIN_POWER 7
#endif
#ifndef LORA_FEM_PIN_CSD
  #define LORA_FEM_PIN_CSD 2
#endif
#ifndef LORA_FEM_PIN_CPS
  #define LORA_FEM_PIN_CPS 46
#endif
