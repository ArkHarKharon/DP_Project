# Модуль RTOSManager

## Назначение

**RTOSManager** — реестр задач FreeRTOS с привязкой к ядрам ESP32.
Позволяет создавать, останавливать, перезапускать и приостанавливать задачи,
а также хранит статические функции системных задач шаблона.

---

## Состав

### Класс `RTOSManager` (глобальный экземпляр `rtosManager`)

| Метод | Описание |
|---|---|
| `addTask(name, fn, stack, params, priority, core)` | Создаёт задачу, привязанную к ядру. |
| `stopTask(name)` | Удаляет задачу по имени. |
| `restartTask(name, ...)` | Останавливает и создаёт задачу заново. |
| `hasTask(name)` | Проверяет наличие задачи. |
| `suspendAllTasksExcept(name)` | Приостанавливает все задачи, кроме указанной. |
| `resumeAllTasks()` | Возобновляет ранее приостановленные задачи. |

### Системные задачи шаблона

| Задача | Ядро | Приоритет | Стек | Назначение |
|---|---|---|---|---|
| `objectReadTask` | 1 | 2 | 4096 | Собирает значения объектов в `gSharedPayload`, следит за кучей. |
| `oledTask` | 1 | 1 | 4096 | Обновляет OLED; по `BOOT_KEY` показывает IP/AP. |
| `httpTelemetryTask` | 0 | 2 | 4096 | Отправляет телеметрию по HTTP по триггеру или интервалу. |
| `netCheckTask` | 0 | 0 | 4096 | Проверяет Wi-Fi и переподключается каждые 30 с. |
| `otaTask` | 0 | 1 | 6144 | Обслуживает ArduinoOTA (espota): `OtaManager::handle()` каждые 20 мс. |

Параметры создания задаются в `src/main.cpp`.

---

## Поведение задач

### `objectReadTask`

- Сравнивает количество включённых объектов с предыдущим значением.
- При изменении состава делает полный `toPayload()`, иначе — быстрый `updatePayload()`.
- Копирует снимок в `gSharedPayload` под `gPayloadMutex` (таймаут 20 мс).
- Watchdog: если свободная куча < 20 000 байт — перезагрузка.
- Пауза между итерациями: `AppConfig::timeouts.objectsReadTimeoutMs`.

### `httpTelemetryTask`

- Ждёт бинарный семафор `gWifiSendTrigger` с таймаутом `wiFiTxIntervalMs`
  или просто выдерживает интервал, если семафор не создан.
- Копирует `gSharedPayload` под мьютексом и отправляет через `HttpTransport`.
- Пустой payload не отправляется.

### `netCheckTask`

- Вызывает `WiFiManager::checkAndReconnect()` каждые 30 секунд.

### `oledTask`

- Фронт нажатия `BOOT_KEY` (PRG) вызывает `OledManager::startOneCycle()` — экран
  включается и идёт один цикл страниц с системной; пока кнопка нажата недолго
  (< `PRG_HOLD_INFO_MS` = 800 мс), `updateDisplay()` продолжает рисовать цикл.
- Удержание дольше 800 мс показывает IP/SSID или параметры AP (пауза 200 мс,
  `notifyActivity()` сбрасывает таймеры).
- Отпускание кнопки снова вызывает `startOneCycle()`: цикл стартует с системной
  страницы, и она держится полные `PAGE_ROTATE_MS`.
- В остальное время вызывает `updateDisplay()` каждые 50 мс.

### `otaTask`

- Каждые 20 мс вызывает `OtaManager::handle()`: при первом `WL_CONNECTED`
  поднимает ArduinoOTA (espota, UDP 3232), далее опрашивает `ArduinoOTA.handle()`.
- На время передачи прошивки `handle()` блокируется внутри `_runUpdate()` —
  для отдельной задачи это нормально; прогресс на OLED рисует `oledTask`
  по полям `OledManager`, которые выставляют колбэки ArduinoOTA.
- HTTP-OTA (прошивка/ФС через `POST /api/system/ota`) идёт через async-сервер
  и этой задачи не касается.
- Стек 6144 байт (ArduinoOTA + Update), core 0.
Сквозное описание потока данных и ограничений — в
[docs/data-pipeline.md](../../docs/data-pipeline.md).


---

## Особенности

- Core 0 — сетевые задачи, core 1 — логика и аппаратура.
- Флаг `goingToSleep` переводит задачи в бесконечное ожидание перед глубоким сном.
- `suspendAllTasksExcept()`/`resumeAllTasks()` предназначены для операций,
  требующих монопольного доступа (например, OTA).
- `tickAll()` в текущем шаблоне не вызывается; при необходимости добавьте отдельную задачу.

---

## Зависимости

- `freertos/FreeRTOS.h`, `freertos/task.h`
- `ObjectManager`, `DevicePayload`, `HttpTransport`, `WiFiManager`,
  `OledManager`, `AppConfig`, `BoardPins`
