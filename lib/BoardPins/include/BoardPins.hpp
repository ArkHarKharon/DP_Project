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

// Частота CPU после старта, МГц. 80 вместо 240 — минус ~15…25 мА в простое;
// Wi-Fi, AsyncTCP и задачи проекта на 80 МГц работают. 0 — не трогать.
// Отключить: -D POWER_CPU_FREQ_MHZ=240
#ifndef POWER_CPU_FREQ_MHZ
  #define POWER_CPU_FREQ_MHZ 80
#endif
