import {
    fetchConfig, saveConfig, fetchVariables, setVariable,
    addObject, deleteObject, enableObject, setMock, clearMock,
    requestVariablesRefresh,
    fetchTelemetryInfo, fetchTelemetryTail, clearTelemetry,
    syncDeviceTime
} from './api.js';
import { ENDPOINTS } from './config.js';

// Флаг: секция telemetry пришла с устройства. Пока не пришла, чекбокс «писать
// историю» не отправляем — иначе пустая форма выключила бы запись (та же
// ловушка, что с displayOffTimeoutMs = 0, 2026-12-21).
let telemetryConfigLoaded = false;

// ------------------------------------------------------------------
//  Вспомогательные функции
// ------------------------------------------------------------------

function setValue(id, value) {
    const el = document.getElementById(id);
    if (!el || value === undefined || value === null) return;
    el.value = value;
}

function showStatus(message, isError = false, isWarning = false) {
    let toast = document.getElementById('appStatus');
    if (!toast) {
        toast = document.createElement('div');
        toast.id = 'appStatus';
        toast.style.cssText =
            'position:fixed;left:20px;bottom:20px;z-index:1000;padding:10px 16px;' +
            'border-radius:4px;color:#fff;font-size:14px;max-width:calc(100% - 40px);' +
            'box-shadow:0 2px 8px rgba(0,0,0,.25);transition:opacity .3s;';
        document.body.appendChild(toast);
    }
    toast.textContent = message;
    toast.style.background = isError ? '#c0392b' : (isWarning ? '#b7791f' : '#27ae60');
    toast.style.opacity = '1';
    clearTimeout(toast._hideTimer);
    toast._hideTimer = setTimeout(() => { toast.style.opacity = '0'; }, 4000);
}

// ------------------------------------------------------------------
//  Заполнение форм данными конфигурации
// ------------------------------------------------------------------

function populateForms(data) {
    if (!data) return;

    // Wi-Fi: ssid, password, apSsid, apPassword
    const wifi = data.wifi || {};
    setValue('ssid', wifi.ssid);
    setValue('password', wifi.password);
    setValue('apSsid', wifi.apSsid);
    setValue('apPassword', wifi.apPassword);

    // Общее: deviceName, otaPassword
    const device = data.device || {};
    setValue('deviceName', device.deviceName);
    setValue('otaPassword', device.otaPassword);

    // Задержки
    const timeouts = data.timeouts || {};
    setValue('objectsReadTimeoutMs', timeouts.objectsReadTimeoutMs);
    setValue('wiFiTxIntervalMs', timeouts.wiFiTxIntervalMs);
    setValue('displayOffTimeoutMs', timeouts.displayOffTimeoutMs);

    // История измерений (секция telemetry): период — в секундах, лимит — в МБ
    const telemetry = data.telemetry || {};
    if (telemetry.enabled !== undefined || telemetry.intervalMs !== undefined ||
        telemetry.maxBytes !== undefined) {
        telemetryConfigLoaded = true;
    }
    const telEnabled = document.getElementById('telemetryEnabled');
    if (telEnabled && telemetry.enabled !== undefined) telEnabled.checked = !!telemetry.enabled;
    if (telemetry.intervalMs !== undefined) setValue('telemetryIntervalSec', Math.round(telemetry.intervalMs / 1000));
    if (telemetry.maxBytes !== undefined) setValue('telemetryMaxMb', +(telemetry.maxBytes / 1048576).toFixed(1));

    // Интеграции: servers[0] -> serverUrl / serverToken
    const integrations = data.integrations || {};
    const firstServer = Array.isArray(integrations.servers) ? integrations.servers[0] : null;
    if (firstServer) {
        setValue('serverUrl', firstServer.url);
        setValue('serverToken', firstServer.token);
    }
}

async function loadObjects() {
    try {
        const response = await fetch(ENDPOINTS.getObjects);
        const pre = document.getElementById('objectsJson');
        if (!pre) return;

        if (response.ok) {
            const objects = await response.json();
            pre.textContent = JSON.stringify(objects, null, 2);
        } else {
            pre.textContent = `Ошибка загрузки объектов: HTTP ${response.status}`;
        }
    } catch (error) {
        console.error('loadObjects error:', error);
        const pre = document.getElementById('objectsJson');
        if (pre) pre.textContent = 'Ошибка сети при загрузке объектов.';
    }
}

// ------------------------------------------------------------------
//  Переменные (все объекты: реле, глобальные переменные, датчики)
// ------------------------------------------------------------------

function makeCell(text) {
    const td = document.createElement('td');
    td.textContent = text;
    return td;
}

// Значение, которое видят потребители (с учётом мока).
function formatValue(v) {
    if (v.valueType === 'bool') {
        if (v.value === null || v.value === undefined) return '— нет данных';
        return v.value ? 'true' : 'false';
    }
    if (v.valid === false || v.value === null || v.value === undefined) return '— нет данных';
    return String(v.value);
}

// Действительное значение объекта без маски мока.
function formatRaw(v) {
    if (v.valueType === 'bool') {
        if (v.rawValue === null || v.rawValue === undefined) return '— нет данных';
        return v.rawValue ? 'true' : 'false';
    }
    if (v.rawValid === false || v.rawValue === null || v.rawValue === undefined) return '— нет данных';
    return String(v.rawValue);
}

function renderVariables(list) {
    const tbody = document.getElementById('variablesBody');
    if (!tbody) return;
    tbody.innerHTML = '';

    // Показываем все объекты: реле и глобальные переменные управляемы,
    // датчики (например, bh1750) read-only — в колонке «Задание» у них «—»,
    // но их значения и моки нужны в этой же таблице.
    const vars = Array.isArray(list) ? list : [];

    if (vars.length === 0) {
        const tr = document.createElement('tr');
        const td = document.createElement('td');
        td.colSpan = 9;
        td.className = 'empty-row';
        td.textContent = 'Переменных нет.';
        tr.appendChild(td);
        tbody.appendChild(tr);
        return;
    }

    vars.forEach(v => {
        const enabled = v.enabled !== false;
        const tr = document.createElement('tr');
        if (v.isMocked) tr.classList.add('mocked');
        if (!enabled) tr.classList.add('disabled');

        tr.appendChild(makeCell(v.id ?? ''));
        tr.appendChild(makeCell(v.name ?? ''));
        tr.appendChild(makeCell(v.variable ?? ''));
        tr.appendChild(makeCell(v.type ?? ''));

        // «Вкл.» — чекбокс: участие объекта в опросе, телеметрии и управлении.
        // Сам чекбокс остаётся активным, чтобы выключенный объект можно было вернуть.
        const enabledTd = document.createElement('td');
        const enabledBox = document.createElement('input');
        enabledBox.type = 'checkbox';
        enabledBox.checked = enabled;
        enabledBox.title = 'Участие объекта в опросе, телеметрии и управлении';
        enabledBox.addEventListener('change', async () => {
            const next = enabledBox.checked;
            enabledBox.disabled = true;
            const result = await enableObject(v.id, next);
            if (result.success) {
                showStatus(next ? 'Объект включён.' : 'Объект выключен.');
                await Promise.all([loadVariables(), loadObjects()]);
            } else {
                enabledBox.checked = enabled;   // откат при отказе (например, реле включено)
                enabledBox.disabled = false;
                showStatus(result.message, true);
            }
        });
        enabledTd.appendChild(enabledBox);
        tr.appendChild(enabledTd);

        // «Значение» — только для чтения: то, что видят потребители (с учётом мока).
        const valueTd = document.createElement('td');
        const valueText = document.createElement('span');
        valueText.className = 'value-text';
        valueText.textContent = formatValue(v);
        valueTd.appendChild(valueText);
        if (v.unit) {
            const unit = document.createElement('span');
            unit.className = 'value-unit';
            unit.textContent = ` ${v.unit}`;
            valueTd.appendChild(unit);
        }
        if (v.isMocked) {
            const badge = document.createElement('span');
            badge.className = 'badge mock';
            badge.textContent = 'мок';
            valueTd.appendChild(badge);
            const raw = document.createElement('div');
            raw.className = 'raw';
            raw.textContent = `факт: ${formatRaw(v)}`;
            valueTd.appendChild(raw);
        }
        tr.appendChild(valueTd);

        // «Задание» — управление только для объектов, принимающих запись.
        const cmdTd = document.createElement('td');
        cmdTd.className = 'cmd';
        if (v.writable) {
            const valueInput = document.createElement('input');
            if (v.valueType === 'bool') {
                valueInput.type = 'checkbox';
                valueInput.checked = v.rawValue === true;
            } else {
                valueInput.type = 'number';
                valueInput.step = 'any';
                valueInput.value = (v.rawValid === false || v.rawValue === null) ? '' : v.rawValue;
            }
            valueInput.disabled = !enabled;
            cmdTd.appendChild(valueInput);

            const setBtn = document.createElement('button');
            setBtn.type = 'button';
            setBtn.textContent = 'Записать';
            setBtn.disabled = !enabled;
            setBtn.addEventListener('click', async () => {
                const value = v.valueType === 'bool' ? valueInput.checked : Number(valueInput.value);
                if (v.valueType !== 'bool' && valueInput.value === '') {
                    showStatus('Введите значение.', true);
                    return;
                }
                const result = await setVariable(v.variable, value);
                if (result.success && v.isMocked) {
                    showStatus('Записано в объект, но скрыто моком. Снимите мок, чтобы увидеть факт.', false, true);
                } else {
                    showStatus(result.message, !result.success);
                }
                if (result.success) await loadVariables();
            });
            cmdTd.appendChild(setBtn);
        } else {
            cmdTd.textContent = '—';
        }
        tr.appendChild(cmdTd);

        tr.appendChild(makeCell(v.isMocked ? 'активен' : '—'));

        const actionsTd = document.createElement('td');
        actionsTd.className = 'actions';

        const mockBtn = document.createElement('button');
        mockBtn.type = 'button';
        mockBtn.className = 'secondary';
        mockBtn.textContent = v.isMocked ? 'Снять мок' : 'Мок';
        mockBtn.disabled = !enabled;
        mockBtn.addEventListener('click', async () => {
            let result;
            if (v.isMocked) {
                result = await clearMock(v.variable);
            } else {
                const raw = prompt(
                    `Значение мока для «${v.variable}»:`,
                    v.valueType === 'bool' ? String(Boolean(v.value)) : String(v.value ?? '')
                );
                if (raw === null) return;
                result = await setMock(v.variable, raw.trim());
            }
            showStatus(result.message, !result.success);
            if (result.success) await loadVariables();
        });
        actionsTd.appendChild(mockBtn);

        const delBtn = document.createElement('button');
        delBtn.type = 'button';
        delBtn.className = 'danger';
        delBtn.textContent = 'Удалить';
        delBtn.addEventListener('click', async () => {
            if (!confirm(`Удалить переменную «${v.variable}» (${v.id})?`)) return;
            const result = await deleteObject(v.id);
            showStatus(result.message, !result.success);
            if (result.success) await Promise.all([loadVariables(), loadObjects()]);
        });
        actionsTd.appendChild(delBtn);

        tr.appendChild(actionsTd);
        tbody.appendChild(tr);
    });
}

async function loadVariables() {
    const tbody = document.getElementById('variablesBody');
    const list = await fetchVariables();
    if (list === null) {
        if (tbody) {
            tbody.innerHTML = '';
            const tr = document.createElement('tr');
            const td = document.createElement('td');
            td.colSpan = 9;
            td.className = 'empty-row';
            td.textContent = 'Не удалось загрузить переменные. ';
            const retry = document.createElement('button');
            retry.type = 'button';
            retry.className = 'secondary';
            retry.textContent = 'Повторить';
            retry.addEventListener('click', () => { loadVariables(); });
            td.appendChild(retry);
            tr.appendChild(td);
            tbody.appendChild(tr);
        }
        return;
    }
    renderVariables(list);
}

// Кнопка «Обновить»: просит устройство опросить объекты немедленно,
// затем перечитывает таблицу. Без запроса refresh значения могут быть
// старыми до objectsReadTimeoutMs (по умолчанию 15 с).
async function refreshVariables() {
    const btn = document.getElementById('refreshVariablesBtn');
    const label = btn ? btn.textContent : '';
    if (btn) { btn.disabled = true; btn.textContent = 'Обновление…'; }

    try {
        const result = await requestVariablesRefresh();
        // Ответ уходит раньше, чем objectReadTask обновит кэш: ждём цикл.
        await new Promise(resolve => setTimeout(resolve, 300));
        await loadVariables();
        showStatus(result.success ? 'Значения обновлены.' : result.message, !result.success);
    } finally {
        if (btn) { btn.disabled = false; btn.textContent = label || '↻ Обновить'; }
    }
}

// ------------------------------------------------------------------
//  Сохранение секций конфигурации
// ------------------------------------------------------------------

async function saveWifi() {
    const payload = {
        ssid: document.getElementById('ssid')?.value ?? '',
        password: document.getElementById('password')?.value ?? '',
        apSsid: document.getElementById('apSsid')?.value ?? '',
        apPassword: document.getElementById('apPassword')?.value ?? ''
    };
    const result = await saveConfig(ENDPOINTS.saveWifi, payload);
    showStatus(result.message, !result.success);
}

async function saveGeneral() {
    const payload = {
        deviceName: document.getElementById('deviceName')?.value ?? '',
        otaPassword: document.getElementById('otaPassword')?.value ?? ''
    };
    const result = await saveConfig(ENDPOINTS.saveGeneral, payload);
    showStatus(result.message, !result.success);
}

// Числовое поле формы: пустое или нечисловое значение НЕЛЬЗЯ отправлять как 0 —
// иначе пустое поле «Отключение экрана» (ключа в NVS ещё нет → UI показывает
// пусто) при первом же сохранении записывало displayOffTimeoutMs = 0, то есть
// «экран горит всегда» (поймано на устройстве 2026-12-21). Такие поля просто
// не отправляем — сервер оставит текущие значения.
function readNumberField(id) {
    const raw = document.getElementById(id)?.value;
    if (raw === undefined || raw === null || raw === '') return null;
    const n = Number(raw);
    return Number.isFinite(n) ? n : null;
}

async function saveTimeouts() {
    const payload = {};
    const objectsRead = readNumberField('objectsReadTimeoutMs');
    const wifiTx = readNumberField('wiFiTxIntervalMs');
    const displayOff = readNumberField('displayOffTimeoutMs');
    if (objectsRead !== null) payload.objectsReadTimeoutMs = objectsRead;
    if (wifiTx !== null) payload.wiFiTxIntervalMs = wifiTx;
    if (displayOff !== null) payload.displayOffTimeoutMs = displayOff;

    const result = await saveConfig(ENDPOINTS.saveTimeouts, payload);
    showStatus(result.message, !result.success);
}

// Секция telemetry: enabled — чекбокс, intervalMs — секунды, maxBytes — МБ.
// Пустые поля не отправляются (сервер оставит текущие значения).
async function saveHistorySettings() {
    const payload = {};
    const enabledEl = document.getElementById('telemetryEnabled');
    if (enabledEl && telemetryConfigLoaded) payload.enabled = enabledEl.checked;

    const intervalSec = readNumberField('telemetryIntervalSec');
    if (intervalSec !== null) payload.intervalMs = Math.max(5, Math.round(intervalSec)) * 1000;

    const maxMb = readNumberField('telemetryMaxMb');
    if (maxMb !== null) payload.maxBytes = Math.max(0, Math.round(maxMb * 1048576));

    const result = await saveConfig(ENDPOINTS.saveTelemetry, payload);
    showStatus(result.message, !result.success);
    if (result.success) loadHistory();
}

async function saveIntegrations() {
    const payload = {
        servers: [{
            url: document.getElementById('serverUrl')?.value ?? '',
            token: document.getElementById('serverToken')?.value ?? ''
        }]
    };
    const result = await saveConfig(ENDPOINTS.saveIntegrations, payload);
    showStatus(result.message, !result.success);
}

async function saveAll() {
    await Promise.all([saveWifi(), saveGeneral(), saveTimeouts(), saveHistorySettings(), saveIntegrations()]);
    showStatus('Все настройки сохранены.');
}

// ------------------------------------------------------------------
//  Добавление переменной
// ------------------------------------------------------------------

function syncInitialFieldVisibility() {
    const type = document.getElementById('newVarType')?.value;
    const isBool = type === 'var_bool';
    const floatGroup = document.getElementById('initialFloatGroup');
    const boolGroup = document.getElementById('initialBoolGroup');
    const unitGroup = document.getElementById('unitGroup');
    if (floatGroup) floatGroup.style.display = isBool ? 'none' : '';
    if (boolGroup) boolGroup.style.display = isBool ? '' : 'none';
    if (unitGroup) unitGroup.style.display = isBool ? 'none' : '';
}

async function submitAddVariable() {
    const type = document.getElementById('newVarType')?.value ?? 'var_float';
    const id = document.getElementById('newVarId')?.value.trim() ?? '';
    const name = document.getElementById('newVarName')?.value.trim() ?? '';
    const variable = document.getElementById('newVarVariable')?.value.trim() ?? '';
    const description = document.getElementById('newVarDescription')?.value.trim() ?? '';
    const unit = document.getElementById('newVarUnit')?.value.trim() ?? '';

    if (!id || !name || !variable) {
        showStatus('Заполните ID, имя и переменную.', true);
        return;
    }

    // Имена вводятся только латиницей: шрифты OLED (Latin-1) не содержат кириллицы.
    const LATIN_NAME = /^[A-Za-z0-9 ._-]+$/;
    if (!LATIN_NAME.test(name)) {
        showStatus('Имя переменной: только латиница, цифры, пробел, точка, дефис и подчёркивание.', true);
        return;
    }

    const config = { description };
    if (type === 'var_bool') {
        config.initial = document.getElementById('newVarInitialBool')?.value === 'true';
    } else {
        config.initial = Number(document.getElementById('newVarInitialFloat')?.value ?? 0);
        config.unit = unit;
    }

    // Новые переменные создаются активными: выключенные не участвуют в опросе
    // и не отображались бы в снимке без параметра all=1.
    const result = await addObject({ id, name, type, variable, enabled: true, config });
    showStatus(result.message, !result.success);

    if (result.success) {
        document.getElementById('addVariableForm')?.reset();
        syncInitialFieldVisibility();
        await Promise.all([loadVariables(), loadObjects()]);
    }
}

// ------------------------------------------------------------------
//  OTA: обновление прошивки и файловой системы по Wi-Fi
// ------------------------------------------------------------------

// Версия из файловой системы и состояние OTA (GET /api/system/ota).
async function loadOtaInfo() {
    const versionEl = document.getElementById('otaVersion');
    try {
        const response = await fetch(ENDPOINTS.ota, { cache: 'no-store' });
        if (!response.ok) return;
        const data = await response.json();
        if (versionEl) versionEl.textContent = data.version || 'неизвестно';
    } catch (e) {
        console.error('loadOtaInfo error:', e);
    }
}

// Отправка образа: тело запроса — сам файл (application/octet-stream),
// прогресс — через XMLHttpRequest.upload (fetch прогресс отправки не даёт).
// Пароль берётся из поля «Пароль OTA» на вкладке «Общее».
function uploadOta(kind) {
    const isFs = kind === 'fs';
    const fileInput = document.getElementById(isFs ? 'otaFsFile' : 'otaFwFile');
    const btn = document.getElementById(isFs ? 'otaFsUpload' : 'otaFwUpload');
    const otherBtn = document.getElementById(isFs ? 'otaFwUpload' : 'otaFsUpload');
    const bar = document.getElementById('otaProgress');
    const statusEl = document.getElementById('otaStatus');
    const file = fileInput?.files?.[0];

    if (!file) {
        showStatus(`Выберите файл ${isFs ? 'ФС (Device_FS_*.bin)' : 'прошивки (Device_FW_*.bin)'}.`, true);
        return;
    }

    const token = document.getElementById('otaPassword')?.value ?? '';
    const xhr = new XMLHttpRequest();
    xhr.open('POST', `${ENDPOINTS.ota}?target=${isFs ? 'fs' : 'fw'}`);
    xhr.setRequestHeader('Content-Type', 'application/octet-stream');
    if (token) xhr.setRequestHeader('X-OTA-Token', token);

    const setBusy = (busy, text) => {
        if (btn) btn.disabled = busy;
        if (otherBtn) otherBtn.disabled = busy;
        if (statusEl) statusEl.textContent = text;
    };

    if (bar) bar.value = 0;
    setBusy(true, 'Загрузка…');

    xhr.upload.onprogress = (e) => {
        if (!e.lengthComputable) return;
        const pct = Math.round((e.loaded * 100) / e.total);
        if (bar) bar.value = pct;
        if (statusEl) {
            statusEl.textContent =
                `Передано ${pct}% (${Math.round(e.loaded / 1024)} из ${Math.round(e.total / 1024)} КБ)`;
        }
    };

    xhr.onload = () => {
        let payload = null;
        try { payload = JSON.parse(xhr.responseText); } catch { /* тело не JSON */ }

        if (xhr.status === 200) {
            if (bar) bar.value = 100;
            setBusy(true, 'Обновление принято, устройство перезагружается…');
            showStatus('Обновление запущено, ожидаем перезагрузку…');
            waitForReboot();
            return;
        }

        const msg = payload?.msg || `Ошибка обновления. Статус: ${xhr.status}`;
        setBusy(false, `Ошибка: ${msg}`);
        showStatus(`Ошибка обновления: ${msg}`, true);
    };

    xhr.onerror = () => {
        setBusy(false, 'Ошибка сети при загрузке образа.');
        showStatus('Ошибка сети при загрузке образа.', true);
    };

    xhr.send(file);
}

// После успешной загрузки устройство перезагружается: ждём, пока
// /api/system/status снова начнёт отвечать, и перечитываем страницу.
async function waitForReboot() {
    const statusEl = document.getElementById('otaStatus');
    const started = Date.now();

    // плата должна успеть уйти в перезагрузку — не ловим старую сессию
    await new Promise(resolve => setTimeout(resolve, 3000));

    while (Date.now() - started < 120000) {
        try {
            const response = await fetch(ENDPOINTS.status, { cache: 'no-store' });
            if (response.ok) {
                if (statusEl) statusEl.textContent = 'Устройство перезагрузилось, обновляем страницу…';
                window.location.reload();
                return;
            }
        } catch (e) { /* устройство ещё недоступно */ }
        await new Promise(resolve => setTimeout(resolve, 2000));
    }

    if (statusEl) {
        statusEl.textContent =
            'Устройство не ответило за 2 минуты — проверьте питание и обновите страницу вручную.';
    }
    showStatus('Устройство не ответило после перезагрузки.', true);
}

// ------------------------------------------------------------------
//  Вкладка «Питание»: батарея, энергосбережение, история в браузере
//
//  Данные — только из GET /api/system/status. Ток устройство не
//  измеряет: показываются напряжение/процент (оценка по делителю),
//  состояния энергосбережения и сырой JSON статуса. Автообновление
//  раз в минуту держит Wi-Fi в работе и само расходует батарею —
//  по умолчанию выключено, при уходе с вкладки гаснет.
// ------------------------------------------------------------------

const POWER_HISTORY_KEY = 'dp_power_history_v1';
const POWER_HISTORY_MAX = 500;             // точек в localStorage (≈ 8 ч при 1 точке/мин)
// Период автоопроса — 1 минута. Минимальный интервал точки истории чуть меньше
// периода (50 с): иначе из-за разной длительности fetch интервал между точками
// иногда выходит 59.8 с, и точка очередной автоитерации молча пропадает.
const POWER_HISTORY_MIN_GAP_MS = 50000;
const POWER_AUTO_REFRESH_MS = 60000;

let powerAutoTimer = null;

function readPowerHistory() {
    try {
        const list = JSON.parse(localStorage.getItem(POWER_HISTORY_KEY) || '[]');
        return Array.isArray(list) ? list : [];
    } catch { return []; }
}

function writePowerHistory(list) {
    try { localStorage.setItem(POWER_HISTORY_KEY, JSON.stringify(list)); } catch { /* квота или запрет */ }
}

// Точка истории: не чаще раза в 50 с — ручные нажатия «↻ Обновить» не забивают
// график, а каждая автоитерация (раз в минуту) точку добавляет.
function appendPowerHistory(voltage, percent) {
    const v = Number(voltage);
    if (voltage === null || voltage === undefined || !isFinite(v)) return;
    const list = readPowerHistory();
    const now = Date.now();
    const last = list[list.length - 1];
    if (last && now - last.t < POWER_HISTORY_MIN_GAP_MS) return;
    list.push({ t: now, v, p: (typeof percent === 'number') ? percent : -1 });
    while (list.length > POWER_HISTORY_MAX) list.shift();
    writePowerHistory(list);
}

function powerText(id, text) {
    const el = document.getElementById(id);
    if (el) el.textContent = text;
}

// Шаг сетки времени: самый мелкий, при котором меток не больше ~6.
const TIME_TICK_STEPS = [60, 120, 300, 600, 900, 1800, 3600, 7200, 10800, 21600,
    43200, 86400, 172800, 604800];

function pickTimeTickStep(spanSec) {
    for (const s of TIME_TICK_STEPS) if (spanSec / s <= 6) return s;
    return TIME_TICK_STEPS[TIME_TICK_STEPS.length - 1];
}

// Подпись метки времени: «чч:мм», для интервалов больше 12 ч — «дд.мм чч:мм».
function fmtTimeTick(epochSec, spanSec) {
    const d = new Date(Number(epochSec) * 1000);
    if (isNaN(d.getTime())) return '';
    const p = (n) => String(n).padStart(2, '0');
    const hm = `${p(d.getHours())}:${p(d.getMinutes())}`;
    return (spanSec > 12 * 3600) ? `${p(d.getDate())}.${p(d.getMonth() + 1)} ${hm}` : hm;
}

// Ось времени для графиков истории: x = epoch, если он есть; строкам, записанным
// до синхронизации часов, время оценивается назад от первой синхронизированной
// точки с шагом telemetry.intervalMs (флаг estimated). Если epoch нет ни у одной
// строки — x остаётся null, и графики рисуются на порядковой оси.
function withTimeAxis(rows, intervalMs) {
    const list = Array.isArray(rows) ? rows : [];
    const step = Math.max(1, Math.round(Number(intervalMs || 120000) / 1000));
    const out = list.map(r => ({ ...r, x: null, estimated: false }));

    let next = null;
    for (let i = out.length - 1; i >= 0; i--) {
        const e = Number(out[i].epoch);
        if (out[i].epoch !== null && out[i].epoch !== undefined && isFinite(e) && e > 0) {
            out[i].x = e;
            next = e;
        } else if (next !== null) {
            next -= step;
            out[i].x = next;
            out[i].estimated = true;
        }
    }
    return out;
}

// Линейный график на canvas без библиотек (chart-пакетов в сборке нет).
// points — [{t|opts.xKey, v, boot?, epoch?, estimated?}]: v — значение, ось X —
// числовое поле opts.xKey (по умолчанию 't').
// opts: canvasId, legendId, unit, decimals, color, minSpan, ordinal, xKey,
//       timeTicks, bootMarks, xLabel(point), legendText(points), emptyText
//
// ordinal = true — точки раскладываются равномерно по порядку записей (для
// истории без epoch: uptime сбрасывается на каждой загрузке).
// timeTicks = true (только не ordinal) — сетка времени по X: вертикальные линии
// на круглых отметках с подписями; участок с оценённым временем подсвечивается.
function drawSeriesChart(points, opts) {
    const canvas = document.getElementById(opts.canvasId);
    const legend = opts.legendId ? document.getElementById(opts.legendId) : null;
    if (!canvas) return;

    const xKey = opts.xKey || 't';
    const pts = (Array.isArray(points) ? points : [])
        .filter(p => p && p[xKey] !== null && p[xKey] !== undefined &&
                     isFinite(Number(p[xKey])) && isFinite(Number(p.v)));

    const dpr = window.devicePixelRatio || 1;
    const cssW = canvas.clientWidth || 600;
    const cssH = 180;
    canvas.width = Math.round(cssW * dpr);
    canvas.height = Math.round(cssH * dpr);
    const ctx = canvas.getContext('2d');
    if (!ctx) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, cssW, cssH);

    if (pts.length === 0) {
        if (legend) legend.textContent = opts.emptyText || '— нет данных —';
        return;
    }

    const padL = 52, padR = 10, padT = 10, padB = 22;
    const plotW = Math.max(10, cssW - padL - padR);
    const plotH = Math.max(10, cssH - padT - padB);

    const ys = pts.map(p => Number(p.v));
    let yMin = Math.min(...ys);
    let yMax = Math.max(...ys);
    const minSpan = (opts.minSpan !== undefined) ? opts.minSpan : 0.05;
    // Плоский график не вырождается: раздвигаем диапазон на minSpan.
    if (yMax - yMin < minSpan) { yMin -= minSpan / 2; yMax += minSpan / 2; }

    const tMin = Number(pts[0][xKey]);
    const tMax = Number(pts[pts.length - 1][xKey]);
    const tSpan = Math.max(1e-9, tMax - tMin);

    const xOf = opts.ordinal
        ? (p, i) => padL + (pts.length > 1 ? (i / (pts.length - 1)) * plotW : plotW / 2)
        : (p) => padL + (pts.length > 1 ? ((Number(p[xKey]) - tMin) / tSpan) * plotW : plotW / 2);
    const yOf = (v) => padT + (1 - (Number(v) - yMin) / (yMax - yMin)) * plotH;

    const decimals = (opts.decimals !== undefined) ? opts.decimals : 2;
    const unitSuffix = opts.unit ? ` ${opts.unit}` : '';
    ctx.font = '11px Arial, sans-serif';
    ctx.lineWidth = 1;
    ctx.strokeStyle = '#e0e0e0';
    ctx.fillStyle = '#888';
    for (let i = 0; i <= 2; i++) {
        const v = yMin + ((yMax - yMin) * i) / 2;
        const y = yOf(v);
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(padL + plotW, y);
        ctx.stroke();
        ctx.fillText(`${v.toFixed(decimals)}${unitSuffix}`, 4, y + 4);
    }

    // Сетка времени по X (режим реального времени): вертикальные линии на
    // «круглых» отметках (шаг подбирается по длине окна) с подписями снизу.
    let timeTicksDrawn = false;
    if (opts.timeTicks && !opts.ordinal) {
        const step = pickTimeTickStep(tSpan);
        const firstTick = Math.ceil(tMin / step) * step;
        ctx.strokeStyle = '#e8e8e8';
        ctx.fillStyle = '#888';
        ctx.lineWidth = 1;
        let labelRight = -1e9;
        for (let t = firstTick; t <= tMax + 0.5; t += step) {
            const x = padL + ((t - tMin) / tSpan) * plotW;
            if (x < padL - 0.5 || x > padL + plotW + 0.5) continue;
            ctx.beginPath();
            ctx.moveTo(x, padT);
            ctx.lineTo(x, padT + plotH);
            ctx.stroke();
            const label = fmtTimeTick(t, tSpan);
            const w = ctx.measureText(label).width;
            if (x - w / 2 > labelRight + 6) {          // подписи не налезают
                ctx.fillText(label, x - w / 2, cssH - 6);
                labelRight = x + w / 2;
            }
            timeTicksDrawn = true;
        }
    }

    // Участок с оценённым временем (строки до синхронизации часов) — лёгкая
    // заливка и подпись, чтобы его не путали с точными отметками.
    if (!opts.ordinal) {
        let lastEst = -1;
        pts.forEach((p, i) => { if (p.estimated) lastEst = i; });
        if (lastEst >= 0) {
            const nextIdx = Math.min(lastEst + 1, pts.length - 1);
            const xEnd = xOf(pts[nextIdx], nextIdx);
            if (xEnd > padL + 2) {
                ctx.fillStyle = 'rgba(120,120,120,0.08)';
                ctx.fillRect(padL, padT, xEnd - padL, plotH);
                // подпись сверху, с белой обводкой — чтобы читалась поверх линии
                ctx.font = '10px Arial, sans-serif';
                ctx.lineWidth = 3;
                ctx.strokeStyle = 'rgba(255,255,255,0.85)';
                ctx.strokeText('≈ время до синхронизации', padL + 6, padT + 12);
                ctx.fillStyle = '#999';
                ctx.fillText('≈ время до синхронизации', padL + 6, padT + 12);
                ctx.font = '11px Arial, sans-serif';
            }
        }
    }

    ctx.strokeStyle = opts.color || '#3498db';
    ctx.lineWidth = 2;
    ctx.beginPath();
    pts.forEach((p, i) => {
        const x = xOf(p, i), y = yOf(p.v);
        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();

    // Точки-маркеры — только пока их немного (на 1000 точек линия и так читается).
    if (pts.length <= 120) {
        ctx.fillStyle = '#2c3e50';
        pts.forEach((p, i) => {
            ctx.beginPath();
            ctx.arc(xOf(p, i), yOf(p.v), 2.5, 0, Math.PI * 2);
            ctx.fill();
        });
    }

    // Границы загрузок: пунктир на стыке boot + подпись сегмента «bN»
    // (только если сегмент шире 40 px, иначе короткие загрузки дают кашу).
    if (opts.bootMarks) {
        const xAt = (i) => xOf(pts[i], i);
        ctx.save();
        ctx.font = '10px Arial, sans-serif';
        let segStart = 0;
        for (let i = 1; i <= pts.length; i++) {
            const brk = (i === pts.length) || (pts[i].boot !== pts[i - 1].boot);
            if (!brk) continue;
            if (i < pts.length) {
                const x = (xAt(i - 1) + xAt(i)) / 2;
                ctx.strokeStyle = '#e07a5f';
                ctx.lineWidth = 1;
                ctx.setLineDash([4, 4]);
                ctx.beginPath();
                ctx.moveTo(x, padT);
                ctx.lineTo(x, padT + plotH);
                ctx.stroke();
                ctx.setLineDash([]);
            }
            const mid = Math.floor((segStart + i - 1) / 2);
            const label = `b${pts[mid].boot ?? '?'}`;
            const segWidth = xAt(i - 1) - xAt(segStart);
            if (segWidth >= 40) {
                const lx = xAt(mid) - 6;
                const ly = padT + 10;
                // белая обводка — чтобы подпись читалась поверх линии графика
                ctx.lineWidth = 3;
                ctx.strokeStyle = 'rgba(255,255,255,0.85)';
                ctx.strokeText(label, lx, ly);
                ctx.fillStyle = '#999';
                ctx.fillText(label, lx, ly);
            }
            segStart = i;
        }
        ctx.restore();
    }

    // Подписи концов оси — только когда сетка времени не рисовалась.
    if (!timeTicksDrawn) {
        const xLabel = opts.xLabel || ((p) => String(p.t));
        ctx.fillStyle = '#888';
        ctx.fillText(xLabel(pts[0]), padL, cssH - 6);
        const lastLabel = xLabel(pts[pts.length - 1]);
        ctx.fillText(lastLabel, padL + plotW - ctx.measureText(lastLabel).width, cssH - 6);
    }

    if (legend) {
        legend.textContent = opts.legendText
            ? opts.legendText(pts)
            : `точек: ${pts.length}`;
    }
}

// График напряжения на вкладке «Питание».
// list — [{t, x?, v, boot?}]: устройство — t = uptime (с), x = время
// (epoch/оценка), uptimeBased = true; localStorage — t = метка времени (мс).
// useTime = true — ось X по времени с сеткой (когда в истории есть epoch).
function drawPowerChart(list, uptimeBased = false, useTime = false) {
    const points = (Array.isArray(list) ? list : [])
        .filter(p => p && isFinite(Number(p.v)))
        .map(p => ({ t: p.t, x: p.x, v: Number(p.v), boot: p.boot, epoch: p.epoch,
                     estimated: p.estimated }));

    drawSeriesChart(points, {
        canvasId: 'powerChart',
        legendId: 'powerChartLegend',
        unit: 'В',
        decimals: 2,
        color: '#3498db',
        minSpan: 0.05,
        xKey: useTime ? 'x' : 't',
        ordinal: uptimeBased && !useTime,
        bootMarks: uptimeBased,
        timeTicks: useTime,
        xLabel: uptimeBased
            ? (p) => (p.epoch ? fmtClockShort(p.epoch)
                              : `${fmtUptime(p.t)} (b${p.boot ?? '?'})`)
            : (p) => new Date(Number(p.t)).toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' }),
        legendText: (pts) => {
            const ys = pts.map(p => p.v);
            const avg = ys.reduce((s, v) => s + v, 0) / ys.length;
            const boots = new Set(pts.map(p => p.boot)).size;
            const tail = uptimeBased
                ? ` (история устройства${boots > 1 ? `, загрузок: ${boots}` : ''})`
                : '';
            return `точек: ${pts.length}, ` +
                `${Math.min(...ys).toFixed(2)}…${Math.max(...ys).toFixed(2)} В, ` +
                `ср. ${avg.toFixed(2)}${tail}`;
        }
    });
}

function renderPowerInfo(data) {
    const bat = data.battery || {};
    const wifi = data.wifi || {};
    const oled = data.oled || {};

    const raw = document.getElementById('powerRawJson');
    if (raw) raw.textContent = JSON.stringify(data, null, 2);

    // --- Батарея ---
    const valid = bat.valid === true;
    const percent = (typeof bat.percent === 'number') ? bat.percent : -1;
    powerText('powerBatteryVoltage', valid ? `${bat.voltage} В` : '— нет данных');
    powerText('powerBatteryPercent', percent >= 0 ? `${percent} %` : '—');
    powerText('powerBatteryValid', valid ? 'да' : 'нет (проверьте multiplier и dividerOn)');
    powerText('powerBatteryRaw', bat.rawMv !== undefined ? `${bat.rawMv} мВ` : '—');
    powerText('powerBatteryMedian', bat.medianMv !== undefined ? `${bat.medianMv} мВ` : '—');
    powerText('powerBatteryWindow',
        (bat.minMv !== undefined && bat.maxMv !== undefined) ? `${bat.minMv}…${bat.maxMv} мВ` : '—');
    powerText('powerBatterySamples', bat.samples !== undefined ? String(bat.samples) : '—');
    powerText('powerBatteryMultiplier', bat.multiplier !== undefined ? `×${bat.multiplier}` : '—');
    powerText('powerBatteryDivider', bat.dividerOn === undefined ? '—'
        : (bat.dividerOn ? 'включён (HIGH)' : 'выключен (LOW)'));

    const bar = document.getElementById('powerBatteryBar');
    if (bar) {
        const pct = Math.max(0, Math.min(100, percent));
        bar.style.width = `${pct}%`;
        bar.style.background = pct >= 50 ? '#27ae60' : (pct >= 20 ? '#b7791f' : '#c0392b');
    }

    // --- Энергосбережение: поля появились в прошивке 0.4.2 ---
    powerText('powerPsMode', wifi.psModeName !== undefined
        ? `${wifi.psModeName} (${wifi.psMode})`
        : '— (нужна прошивка 0.4.2+)');
    powerText('powerSleepRequested',
        wifi.sleepRequested === undefined ? '—' : (wifi.sleepRequested ? 'да' : 'нет'));
    powerText('powerTxPower', wifi.txPowerDbm !== undefined ? `${wifi.txPowerDbm} dBm` : '—');
    powerText('powerRssi', wifi.rssi !== undefined ? `${wifi.rssi} dBm` : '—');
    powerText('powerChannel', wifi.channel !== undefined ? `${wifi.channel}` : '—');

    const oledParts = [];
    if (oled.asleep !== undefined) oledParts.push(oled.asleep ? 'погашен' : 'включён');
    if (oled.oneCycle) oledParts.push('цикл PRG');
    if (oled.otaProgress) oledParts.push('прогресс OTA');
    powerText('powerOled', oledParts.length ? oledParts.join(', ') : '— (нужна прошивка 0.4.2+)');

    powerText('powerCpu', data.cpuFreqMHz !== undefined ? `${data.cpuFreqMHz} МГц` : '—');

    // Отключение экрана редактируется на вкладке «Задержки» — здесь только
    // текущее значение из её формы (единственный источник истины остаётся там).
    const displayOffEl = document.getElementById('powerDisplayOff');
    if (displayOffEl) {
        const rawMs = document.getElementById('displayOffTimeoutMs')?.value;
        const ms = Number(rawMs);
        displayOffEl.textContent =
            (rawMs === undefined || rawMs === '' || isNaN(ms)) ? '— (в NVS не сохранено, действует значение прошивки)'
                : ms > 0 ? `${ms} мс (${Math.round(ms / 1000)} с) — вкладка «Задержки»`
                         : '0 — экран горит всегда';
    }
}

// ------------------------------------------------------------------
//  История батареи: устройство (раздел telemetry) или localStorage
// ------------------------------------------------------------------

// Последнее, что нарисовано в powerChart — для перерисовки при resize.
let powerChartSource = { list: [], uptimeBased: false, useTime: false };

function redrawPowerChart() {
    drawPowerChart(powerChartSource.list, powerChartSource.uptimeBased, powerChartSource.useTime);
}

// История батареи с устройства: mv из JSONL → точки с осью времени.
// Возвращает { points, useTime } либо null, если истории на устройстве нет.
async function fetchDevicePowerHistory() {
    const [rows, info] = await Promise.all([fetchTelemetryTail(500), fetchTelemetryInfo()]);
    if (!rows) return null;

    const axis = withTimeAxis(rows, info?.intervalMs);
    const useTime = axis.some(r => r.x !== null);
    const points = axis
        .filter(r => r && r.mv !== null && r.mv !== undefined && isFinite(Number(r.mv)))
        .map(r => ({ t: Number(r.up), x: r.x, v: Number(r.mv) / 1000,
                     boot: r.boot, epoch: r.epoch, estimated: r.estimated }));
    return { points, useTime };
}

async function loadPowerInfo() {
    try {
        const response = await fetch(ENDPOINTS.status, { cache: 'no-store' });
        if (!response.ok) {
            showStatus(`Статус недоступен: HTTP ${response.status}`, true);
            return;
        }
        const data = await response.json();
        renderPowerInfo(data);

        // Часы платы: если не синхронизированы (нет интернета/NTP) — выставим
        // по браузеру, иначе новые точки истории останутся без epoch.
        await maybeSyncDeviceTime(data.time?.synced === true);

        // График — по истории устройства (раздел telemetry, до 500 точек);
        // localStorage остаётся fallback'ом для прошивок без /api/telemetry.
        const localClearBtn = document.getElementById('powerHistoryClearBtn');
        const deviceHistory = await fetchDevicePowerHistory();
        if (deviceHistory) {
            powerChartSource = { list: deviceHistory.points, uptimeBased: true,
                                 useTime: deviceHistory.useTime };
            if (localClearBtn) localClearBtn.style.display = 'none';
        } else {
            if (data.battery && data.battery.valid) {
                appendPowerHistory(data.battery.voltage, data.battery.percent);
            }
            powerChartSource = { list: readPowerHistory(), uptimeBased: false, useTime: false };
            if (localClearBtn) localClearBtn.style.display = '';
        }
        redrawPowerChart();
    } catch (e) {
        console.error('loadPowerInfo error:', e);
        showStatus('Устройство не ответило на запрос статуса.', true);
    }
}

function setPowerAutoRefresh(enabled) {
    const box = document.getElementById('powerAutoRefresh');
    if (box) box.checked = enabled;
    if (powerAutoTimer) { clearInterval(powerAutoTimer); powerAutoTimer = null; }
    if (enabled) powerAutoTimer = setInterval(loadPowerInfo, POWER_AUTO_REFRESH_MS);
}

// Уход с вкладки выключает автообновление: иначе оно само ест батарею.
function stopPowerAutoRefresh() {
    if (!powerAutoTimer) return;
    setPowerAutoRefresh(false);
    showStatus('Автообновление вкладки «Питание» выключено.');
}

// ------------------------------------------------------------------
//  Вкладка «История» — раздел telemetry (/api/telemetry/*)
//
//  Строки JSONL: {up, boot, co2, temp, rh, lux, mv}; нет данных → null.
//  Показываем счётчики кольца, настройки записи (секция telemetry),
//  графики напряжения и освещённости и таблицу последних точек.
// ------------------------------------------------------------------

let historyRows = [];               // последние полученные точки (для resize)

function fmtBytes(n) {
    const v = Number(n);
    if (!isFinite(v)) return '—';
    if (v < 1024) return `${v} Б`;
    if (v < 1048576) return `${(v / 1024).toFixed(1)} КБ`;
    return `${(v / 1048576).toFixed(2)} МБ`;
}

// epoch (UTC-секунды) → локальное «дд.мм чч:мм:сс» / «дд.мм чч:мм».
function fmtClock(epochSec) {
    const d = new Date(Number(epochSec) * 1000);
    if (isNaN(d.getTime())) return '—';
    const p = (n) => String(n).padStart(2, '0');
    return `${p(d.getDate())}.${p(d.getMonth() + 1)} ${p(d.getHours())}:${p(d.getMinutes())}:${p(d.getSeconds())}`;
}

function fmtClockShort(epochSec) {
    const d = new Date(Number(epochSec) * 1000);
    if (isNaN(d.getTime())) return '—';
    const p = (n) => String(n).padStart(2, '0');
    return `${p(d.getDate())}.${p(d.getMonth() + 1)} ${p(d.getHours())}:${p(d.getMinutes())}`;
}

// RTC на плате нет: если часы не синхронизированы (SNTP недоступен — сеть без
// интернета), отправляем своё время, иначе у новых точек не будет epoch.
// Однократно за сессию страницы, чтобы не долбить устройство.
let deviceTimeSyncTried = false;

async function maybeSyncDeviceTime(synced) {
    if (synced || deviceTimeSyncTried) return false;
    deviceTimeSyncTried = true;
    const res = await syncDeviceTime(Math.floor(Date.now() / 1000));
    if (res.success) showStatus('Часы устройства выставлены по времени браузера.');
    return res.success;
}

// Секунды → «ч:мм:сс» (uptime).
function fmtUptime(sec) {
    const s = Math.max(0, Math.round(Number(sec) || 0));
    const h = Math.floor(s / 3600);
    const m = Math.floor((s % 3600) / 60);
    const r = s % 60;
    return `${h}:${String(m).padStart(2, '0')}:${String(r).padStart(2, '0')}`;
}

function renderHistoryInfo(info) {
    const i = info || {};
    powerText('historyMounted', i.mounted
        ? 'смонтирован'
        : 'не смонтирован (нужна прошивка 0.4.14+ и таблица с разделом telemetry)');
    powerText('historyRecords', i.records !== undefined ? String(i.records) : '—');
    powerText('historyBytes', i.bytes !== undefined ? fmtBytes(i.bytes) : '—');
    powerText('historySegments', i.segments !== undefined ? String(i.segments) : '—');
    powerText('historyStorage', (i.usedBytes !== undefined && i.totalBytes !== undefined)
        ? `${fmtBytes(i.usedBytes)} / ${fmtBytes(i.totalBytes)}` : '—');
    powerText('historyBoot', i.boot !== undefined ? String(i.boot) : '—');
    powerText('historyLastUp', (i.lastUp !== undefined && i.lastUp > 0)
        ? `${i.lastUp} с (${fmtUptime(i.lastUp)})` : '—');
    powerText('historyClock', i.timeSynced
        ? `${fmtClock(i.epoch)} (${i.timeSource || 'ntp'})`
        : 'не синхронизированы — SNTP недоступен, время выставит браузер/приложение');
}

const HISTORY_TABLE_ROWS = 50;      // максимум строк в таблице «Последние точки»
const HISTORY_TABLE_DEFAULT = 20;   // сколько показывать без «все 50»

// Колонки таблицы точек. data: true — колонка датчика: её прячем, если во всём
// окне нет ни одного значения (например, CO₂ / T / RH, пока таких датчиков нет).
const HISTORY_COLUMNS = [
    { key: 'time', title: 'время', kind: 'time',
      value: (r) => ((r.epoch !== null && r.epoch !== undefined) ? fmtClock(r.epoch) : null) },
    { key: 'up', title: 'uptime', kind: 'dur', value: (r) => fmtUptime(r.up) },
    { key: 'boot', title: 'boot', kind: 'num', digits: 0, value: (r) => (r.boot ?? null) },
    { key: 'co2', title: 'CO₂, ppm', kind: 'num', data: true, digits: 0, value: (r) => r.co2 },
    { key: 'temp', title: 'T, °C', kind: 'num', data: true, digits: 1, value: (r) => r.temp },
    { key: 'rh', title: 'RH, %', kind: 'num', data: true, digits: 1, value: (r) => r.rh },
    { key: 'lux', title: 'Lux, лк', kind: 'num', data: true, digits: 1, value: (r) => r.lux },
    { key: 'mv', title: 'Батарея, В', kind: 'num', data: true, digits: 2,
      value: (r) => ((r.mv === null || r.mv === undefined) ? null : Number(r.mv) / 1000) },
];

// Текст ячейки или null (нет данных). В ячейках только числа и время — innerHTML безопасен.
function histCellText(col, r) {
    const v = col.value(r);
    if (v === null || v === undefined) return null;
    if (typeof v === 'number') return isFinite(v) ? v.toFixed(col.digits ?? 0) : null;
    return String(v);
}

function renderHistoryTable(rows) {
    const table = document.getElementById('historyTable');
    if (!table) return;
    const thead = table.querySelector('thead');
    const tbody = table.querySelector('tbody');

    const list = Array.isArray(rows) ? rows : [];
    if (list.length === 0) {
        if (thead) thead.innerHTML = '';
        if (tbody) tbody.innerHTML = '<tr><td class="empty-row">— нет данных —</td></tr>';
        return;
    }

    // Служебные колонки (время / uptime / boot) — всегда, колонки датчиков —
    // только если в окне есть хотя бы одно значение.
    const cols = HISTORY_COLUMNS.filter(col => !col.data ||
        list.some(r => histCellText(col, r) !== null));

    const showAll = !!document.getElementById('historyShowAll')?.checked;
    const limit = showAll ? HISTORY_TABLE_ROWS : HISTORY_TABLE_DEFAULT;
    const tail = list.slice(-limit).reverse();   // новые сверху

    if (thead) {
        thead.innerHTML = `<tr>${cols.map(col =>
            `<th class="${col.kind}">${col.title}</th>`).join('')}</tr>`;
    }
    if (tbody) {
        tbody.innerHTML = tail.map(r => `<tr>${cols.map(col => {
            const text = histCellText(col, r);
            return text === null
                ? `<td class="${col.kind}"><span class="na">—</span></td>`
                : `<td class="${col.kind}">${text}</td>`;
        }).join('')}</tr>`).join('');
    }
}

let historyIntervalMs = 120000;   // шаг оценки времени для строк без epoch (из info)

// Графики истории. Ось X — реальное время (epoch) с сеткой «круглых» отметок;
// строкам до синхронизации часов время оценивается назад с шагом
// telemetry.intervalMs (участок подсвечивается). Если epoch нет ни у одной
// строки — порядковая ось, как раньше.
function renderHistoryCharts(rows, intervalMs) {
    if (intervalMs !== undefined) historyIntervalMs = intervalMs;
    const list = withTimeAxis(Array.isArray(rows) ? rows : [], historyIntervalMs);
    const useTime = list.some(r => r.x !== null);

    const xLabel = (p) => (p.epoch ? fmtClockShort(p.epoch) : `${fmtUptime(p.t)} (b${p.boot ?? '?'})`);
    const bootsOf = (pts) => new Set(pts.map(p => p.boot)).size;
    const axisOpts = {
        xKey: useTime ? 'x' : 't',
        ordinal: !useTime,
        timeTicks: useTime,
        bootMarks: true,
        xLabel,
    };

    const mvPoints = list
        .filter(r => r && r.mv !== null && r.mv !== undefined && isFinite(Number(r.mv)))
        .map(r => ({ t: Number(r.up), x: r.x, v: Number(r.mv) / 1000,
                     boot: r.boot, epoch: r.epoch, estimated: r.estimated }));
    drawSeriesChart(mvPoints, {
        ...axisOpts,
        canvasId: 'historyChartMv',
        legendId: 'historyChartMvLegend',
        unit: 'В',
        decimals: 2,
        color: '#3498db',
        minSpan: 0.05,
        legendText: (pts) => {
            const ys = pts.map(p => p.v);
            const avg = ys.reduce((s, v) => s + v, 0) / ys.length;
            return `точек: ${pts.length}, ` +
                `${Math.min(...ys).toFixed(2)}…${Math.max(...ys).toFixed(2)} В, ` +
                `ср. ${avg.toFixed(2)}, загрузок: ${bootsOf(pts)}`;
        }
    });

    const luxPoints = list
        .filter(r => r && r.lux !== null && r.lux !== undefined && isFinite(Number(r.lux)))
        .map(r => ({ t: Number(r.up), x: r.x, v: Number(r.lux),
                     boot: r.boot, epoch: r.epoch, estimated: r.estimated }));
    drawSeriesChart(luxPoints, {
        ...axisOpts,
        canvasId: 'historyChartLux',
        legendId: 'historyChartLuxLegend',
        unit: 'лк',
        decimals: 1,
        color: '#27ae60',
        minSpan: 1,
        legendText: (pts) => {
            const ys = pts.map(p => p.v);
            const avg = ys.reduce((s, v) => s + v, 0) / ys.length;
            return `точек: ${pts.length}, ` +
                `${Math.min(...ys).toFixed(1)}…${Math.max(...ys).toFixed(1)} лк, ` +
                `ср. ${avg.toFixed(1)}, загрузок: ${bootsOf(pts)}`;
        }
    });
}

async function loadHistory() {
    let info = await fetchTelemetryInfo();
    if (!info) {
        showStatus('История недоступна: нет ответа на /api/telemetry/info (прошивка 0.4.14+?).', true);
        historyRows = [];
        renderHistoryInfo({ mounted: false });
        renderHistoryTable([]);
        renderHistoryCharts([]);
        return;
    }

    // Часы не синхронизированы (сеть без интернета) — выставим по браузеру,
    // чтобы у новых точек появился epoch; перечитываем состояние для карточки.
    if (await maybeSyncDeviceTime(info.timeSynced === true)) {
        info = (await fetchTelemetryInfo()) || info;
    }
    renderHistoryInfo(info);

    const tailCount = Number(document.getElementById('historyTail')?.value || 200);
    const rows = await fetchTelemetryTail(tailCount);
    if (!rows) {
        showStatus('История недоступна: устройство не отдало /api/telemetry?tail=N.', true);
        historyRows = [];
        renderHistoryTable([]);
        renderHistoryCharts([]);
        return;
    }

    historyRows = rows;
    renderHistoryTable(rows);
    renderHistoryCharts(rows, info.intervalMs);
    showStatus(`История: ${rows.length} из ${info.records} точек.`);
}

async function clearHistory() {
    if (!confirm('Удалить всю историю измерений на устройстве?')) return;
    const result = await clearTelemetry();
    showStatus(result.success ? 'История измерений на устройстве очищена.' : result.message, !result.success);
    if (result.success) loadHistory();
}

// ------------------------------------------------------------------
//  Инициализация приложения
// ------------------------------------------------------------------

async function initApp() {
    const splashScreen = document.getElementById('splashScreen');
    const saveBtn = document.getElementById('saveAllBtn');
    const hamburger = document.getElementById('hamburger');

    if (splashScreen) splashScreen.style.display = '';
    if (saveBtn) saveBtn.style.display = '';
    if (hamburger) hamburger.style.display = '';

    try {
        const data = await fetchConfig();
        populateForms(data);
        await Promise.all([loadObjects(), loadVariables()]);
        syncInitialFieldVisibility();
        loadOtaInfo();
        showStatus('Конфигурация загружена.');
    } catch (e) {
        console.error(e);
        showStatus('Не удалось загрузить конфигурацию устройства.', true);
    } finally {
        if (splashScreen) splashScreen.style.display = 'none';
    }
}

// Обработчики форм
document.getElementById('wifiForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    saveWifi();
});

document.getElementById('generalForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    saveGeneral();
});

document.getElementById('timeoutsForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    saveTimeouts();
});

document.getElementById('integrationsForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    saveIntegrations();
});

document.getElementById('saveAllBtn')?.addEventListener('click', (e) => {
    e.preventDefault();
    saveAll();
});

document.getElementById('addVariableForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    submitAddVariable();
});

document.getElementById('newVarType')?.addEventListener('change', syncInitialFieldVisibility);
document.getElementById('refreshVariablesBtn')?.addEventListener('click', refreshVariables);
document.getElementById('otaFwUpload')?.addEventListener('click', () => uploadOta('fw'));
document.getElementById('otaFsUpload')?.addEventListener('click', () => uploadOta('fs'));

// Вкладка «Питание»
document.getElementById('powerRefreshBtn')?.addEventListener('click', loadPowerInfo);
document.getElementById('powerAutoRefresh')?.addEventListener('change', (e) => {
    setPowerAutoRefresh(e.target.checked);
    if (e.target.checked) loadPowerInfo();
});
// Кнопка видна только в fallback-режиме (истории на устройстве нет) —
// чистит localStorage, а не раздел telemetry.
document.getElementById('powerHistoryClearBtn')?.addEventListener('click', () => {
    writePowerHistory([]);
    powerChartSource = { list: [], uptimeBased: false, useTime: false };
    redrawPowerChart();
    showStatus('Локальная история батареи очищена.');
});
window.addEventListener('resize', () => {
    redrawPowerChart();
    renderHistoryCharts(historyRows);
});

// Вкладка «История»
document.getElementById('historyForm')?.addEventListener('submit', (e) => {
    e.preventDefault();
    saveHistorySettings();
});
document.getElementById('historyRefreshBtn')?.addEventListener('click', loadHistory);
document.getElementById('historyTail')?.addEventListener('change', loadHistory);
document.getElementById('historyShowAll')?.addEventListener('change', () => renderHistoryTable(historyRows));
document.getElementById('historyClearBtn')?.addEventListener('click', clearHistory);

// Обработка навигации
document.querySelectorAll('.menu-item').forEach(item => {
    item.addEventListener('click', () => {
        document.querySelectorAll('.menu-item').forEach(i => i.classList.remove('active'));
        document.querySelectorAll('.tab-content').forEach(c => c.classList.remove('active'));
        item.classList.add('active');
        const tab = document.getElementById(item.dataset.tab);
        if (tab) tab.classList.add('active');
        if (item.dataset.tab === 'variables') loadVariables();
        if (item.dataset.tab === 'update') loadOtaInfo();
        if (item.dataset.tab === 'power') loadPowerInfo();
        if (item.dataset.tab === 'history') loadHistory();
        // Уход с «Питания» гасит автообновление — иначе оно расходует батарею.
        if (item.dataset.tab !== 'power') stopPowerAutoRefresh();
    });
});

// Запуск
document.addEventListener('DOMContentLoaded', () => {
    initApp();
});

