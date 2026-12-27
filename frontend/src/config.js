// config.js — централизованная конфигурация приложения

export const ENDPOINTS = {
    saveWifi:         '/api/config?section=wifi',
    saveGeneral:      '/api/config?section=device',
    saveTimeouts:     '/api/config?section=timeouts',
    saveTelemetry:    '/api/config?section=telemetry',
    saveIntegrations: '/api/config?section=integrations',
    // Объекты не являются секцией конфига: читаются и заменяются через ObjectsAPI.
    getObjects:       '/api/nocode/objects',
    replaceObjects:   '/api/nocode/objects/replace',
    addObject:        '/api/nocode/objects/add',
    deleteObject:     '/api/nocode/objects/delete',
    enableObject:     '/api/nocode/objects/enable',
    // all=1 — включая выключенные объекты, чтобы ими можно было управлять из UI
    getVariables:     '/api/nocode/variables?all=1',
    // внеочередной опрос объектов на устройстве (кнопка «Обновить»)
    refreshVariables: '/api/nocode/variables/refresh',
    setVariable:      '/api/nocode/variables/set',
    setMock:          '/api/testing/mock',
    clearMock:        '/api/testing/mock/clear',
    restart:          '/api/system/restart',
    // OTA: GET — состояние/версия, POST ?target=fw|fs — загрузка образа
    ota:              '/api/system/ota',
    status:           '/api/system/status',
    // Ручная установка часов платы: POST {"epoch": <unix seconds>}
    systemTime:       '/api/system/time',
    // История измерений (раздел LittleFS telemetry, прошивка 0.4.14+)
    telemetryInfo:    '/api/telemetry/info',
    telemetryLog:     '/api/telemetry',        // ?tail=N | ?all=1 (ndjson)
    telemetryClear:   '/api/telemetry/clear'
};

export const CONFIG_SECTIONS = ['wifi', 'device', 'timeouts', 'telemetry', 'integrations', 'hardware'];
