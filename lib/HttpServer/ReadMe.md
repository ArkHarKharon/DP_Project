# Модуль HttpServer

## Назначение

**HttpServer** — обёртка над `ESPAsyncWebServer`, единая точка владения HTTP-сервером
на порту 80. Решает три задачи:

1. Раздаёт статические файлы SPA из LittleFS (собранный frontend в `data/`).
2. Регистрирует API-маршруты модулей `lib/API`.
3. Обрабатывает SPA-маршрутизацию: все GET-запросы вне `/api/` отдают `index.html`.

---

## Состав

```cpp
class HttpServer {
public:
    static HttpServer& instance();
    void begin();              // регистрация маршрутов и запуск
    AsyncWebServer& server();  // доступ к серверу для дополнительных маршрутов
private:
    void setupStaticFiles();
    void setupFallback();
};
```

---

## Методы

### `begin()`

- Регистрирует API в порядке: `OtaAPI`, `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`.
- Настраивает раздачу статики из LittleFS.
- Устанавливает fallback для SPA.
- Запускает сервер.
- Защищён от повторного запуска флагом `_started`.

### `server()`

Возвращает `AsyncWebServer&` для ручной регистрации дополнительных маршрутов.

---

## Взаимодействие с другими модулями

- **OtaAPI**, **SystemAPI**, **ObjectsAPI**, **TransportAPI**, **TestingAPI** —
  регистрируют свои маршруты через `HttpServer::instance().server()`.
- **LittleFS** — источник статических файлов.
- **WiFiManager** — вызывает `begin()` после подключения к STA или запуска AP.

---

## Особенности

- Статические файлы отдаются с `Cache-Control: max-age=86400`.
- Если рядом с файлом есть `.gz`-версия, она отдаётся с `Content-Encoding: gzip`.
- Для `/` и `/index.html` реализована отдельная обработка с поддержкой gzip.
- Неизвестные GET-запросы вне `/api/` возвращают `index.html` (SPA).
- Неизвестные `/api/*` возвращают JSON 404.
- Если frontend не собран, корневой маршрут отдаёт текстовую заглушку
  «DP Project - No frontend built yet».

---

## Зависимости

- `ESPAsyncWebServer`
- `LittleFS`
- `OtaAPI`, `SystemAPI`, `ObjectsAPI`, `TransportAPI`, `TestingAPI`
