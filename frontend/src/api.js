import { CONFIG_SECTIONS, ENDPOINTS } from './config.js';

// Таймаут запроса: ESP32 может «подвесить» соединение (нет ответа и нет обрыва).
// Без этого UI навсегда остаётся на «Загрузка...».
const DEFAULT_TIMEOUT_MS = 10000;

async function fetchWithTimeout(url, options = {}, timeoutMs = DEFAULT_TIMEOUT_MS) {
    const controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), timeoutMs);
    try {
        return await fetch(url, { ...options, signal: controller.signal });
    } finally {
        clearTimeout(timer);
    }
}

function isTimeout(error) {
    return error && (error.name === 'AbortError' || error.name === 'TimeoutError');
}

export async function fetchConfig() {
    try {
        const results = await Promise.all(
            CONFIG_SECTIONS.map(s =>
                fetchWithTimeout(`/api/config?section=${s}`)
                    .then(r => r.ok ? r.json() : null)
                    .catch(() => null)
            )
        );

        const data = {};
        CONFIG_SECTIONS.forEach((s, i) => { if (results[i]) data[s] = results[i]; });
        return Object.keys(data).length ? data : null;
    } catch (error) {
        console.error('fetchConfig error:', error);
        return null;
    }
}

export async function saveConfig(endpoint, data) {
    try {
        const jsonOutput = JSON.stringify(data, null, 2);
        console.log(`Saving to ${endpoint}:`, jsonOutput);

        const response = await fetchWithTimeout(endpoint, {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: jsonOutput
        });

        if (response.ok) {
            return { success: true, message: 'Данные успешно отправлены.' };
        } else {
            return { success: false, message: `Ошибка сохранения. Статус: ${response.status}` };
        }
    } catch (error) {
        console.error('Save error:', error);
        return { success: false, message: 'Ошибка сети при сохранении.' };
    }
}

// ------------------------------------------------------------------
//  ObjectsAPI: объекты и переменные
// ------------------------------------------------------------------

async function requestJson(endpoint, options = {}) {
    try {
        const response = await fetchWithTimeout(endpoint, options);
        let payload = null;
        try { payload = await response.json(); } catch { /* тело может быть пустым */ }

        if (response.ok) {
            return { success: true, data: payload, message: payload?.msg || 'Готово.' };
        }
        return {
            success: false,
            data: payload,
            message: payload?.msg || `Ошибка. Статус: ${response.status}`
        };
    } catch (error) {
        console.error(`Request error (${endpoint}):`, error);
        return {
            success: false,
            message: isTimeout(error) ? 'Устройство не ответило вовремя.' : 'Ошибка сети.'
        };
    }
}

function postJson(endpoint, data) {
    return requestJson(endpoint, {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(data)
    });
}

export async function fetchVariables() {
    const result = await requestJson(ENDPOINTS.getVariables);
    return result.success && Array.isArray(result.data) ? result.data : null;
}

// Попросить устройство опросить объекты немедленно (без тела запроса).
// Ответ приходит раньше, чем значения обновятся в кэше, поэтому после
// вызова нужно подождать один цикл objectReadTask и перечитать переменные.
export function requestVariablesRefresh() {
    return requestJson(ENDPOINTS.refreshVariables, { method: 'POST' });
}

export function setVariable(variable, value) {
    return postJson(ENDPOINTS.setVariable, { variable, value });
}

export function addObject(object) {
    return postJson(ENDPOINTS.addObject, object);
}

export function deleteObject(id) {
    return postJson(ENDPOINTS.deleteObject, { id });
}

// Включить/выключить объект без пересоздания набора.
// enabled=false для включённого реле вернёт 409 (сначала выключите реле).
export function enableObject(id, enabled) {
    return postJson(ENDPOINTS.enableObject, { id, enabled });
}

export function setMock(variable, value) {
    return postJson(ENDPOINTS.setMock, { key: variable, value: String(value) });
}

export function clearMock(variable) {
    return postJson(ENDPOINTS.clearMock, { key: variable });
}

// ------------------------------------------------------------------
//  История измерений (TelemetryAPI, прошивка 0.4.14+)
// ------------------------------------------------------------------

// JSONL → массив объектов; пустые и битые строки пропускаются.
export function parseTelemetryLines(text) {
    return String(text || '')
        .split('\n')
        .map(s => s.trim())
        .filter(Boolean)
        .map(s => {
            try { return JSON.parse(s); } catch { return null; }
        })
        .filter(Boolean);
}

// Состояние кольца и настройки секции telemetry; null — прошивка без истории.
export async function fetchTelemetryInfo() {
    const result = await requestJson(ENDPOINTS.telemetryInfo);
    return result.success && result.data ? result.data : null;
}

// Последние `lines` точек истории. Ответ — ndjson (не JSON), поэтому читаем
// как текст. null — раздел не смонтирован или эндпоинта нет (старая прошивка).
export async function fetchTelemetryTail(lines) {
    try {
        const response = await fetchWithTimeout(`${ENDPOINTS.telemetryLog}?tail=${lines}`, { cache: 'no-store' });
        if (!response.ok) return null;
        return parseTelemetryLines(await response.text());
    } catch (error) {
        console.error('fetchTelemetryTail error:', error);
        return null;
    }
}

export function clearTelemetry() {
    return requestJson(ENDPOINTS.telemetryClear, { method: 'POST' });
}

// ------------------------------------------------------------------
//  Часы платы (RTC нет): SNTP по сети, либо время от браузера/приложения
// ------------------------------------------------------------------

export function syncDeviceTime(epochSec) {
    return postJson(ENDPOINTS.systemTime, { epoch: Math.floor(Number(epochSec)) });
}
