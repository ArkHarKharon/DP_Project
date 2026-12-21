import {
    fetchConfig, saveConfig, fetchVariables, setVariable,
    addObject, deleteObject, enableObject, setMock, clearMock,
    requestVariablesRefresh
} from './api.js';
import { ENDPOINTS } from './config.js';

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
    await Promise.all([saveWifi(), saveGeneral(), saveTimeouts(), saveIntegrations()]);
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

// График напряжения: canvas без библиотек (chart-пакетов в сборке нет).
function drawPowerChart(list) {
    const canvas = document.getElementById('powerChart');
    const legend = document.getElementById('powerChartLegend');
    if (!canvas) return;

    const points = (Array.isArray(list) ? list : []).filter(p => p && p.t && isFinite(Number(p.v)));
    const dpr = window.devicePixelRatio || 1;
    const cssW = canvas.clientWidth || 600;
    const cssH = 180;
    canvas.width = Math.round(cssW * dpr);
    canvas.height = Math.round(cssH * dpr);
    const ctx = canvas.getContext('2d');
    if (!ctx) return;
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.clearRect(0, 0, cssW, cssH);

    if (points.length === 0) {
        if (legend) legend.textContent = '— нет данных —';
        return;
    }

    const padL = 46, padR = 10, padT = 10, padB = 22;
    const plotW = Math.max(10, cssW - padL - padR);
    const plotH = Math.max(10, cssH - padT - padB);

    const volts = points.map(p => Number(p.v));
    let vMin = Math.min(...volts);
    let vMax = Math.max(...volts);
    if (vMax - vMin < 0.05) { vMin -= 0.025; vMax += 0.025; }   // плоский график не вырождается
    const tMin = points[0].t;
    const tMax = points[points.length - 1].t;
    const tSpan = Math.max(1, tMax - tMin);

    const xOf = (t) => padL + (points.length > 1 ? ((t - tMin) / tSpan) * plotW : plotW / 2);
    const yOf = (v) => padT + (1 - (v - vMin) / (vMax - vMin)) * plotH;

    ctx.font = '11px Arial, sans-serif';
    ctx.lineWidth = 1;
    ctx.strokeStyle = '#e0e0e0';
    ctx.fillStyle = '#888';
    for (let i = 0; i <= 2; i++) {
        const v = vMin + ((vMax - vMin) * i) / 2;
        const y = yOf(v);
        ctx.beginPath();
        ctx.moveTo(padL, y);
        ctx.lineTo(padL + plotW, y);
        ctx.stroke();
        ctx.fillText(`${v.toFixed(2)} В`, 4, y + 4);
    }

    ctx.strokeStyle = '#3498db';
    ctx.lineWidth = 2;
    ctx.beginPath();
    points.forEach((p, i) => {
        const x = xOf(p.t), y = yOf(Number(p.v));
        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
    });
    ctx.stroke();

    ctx.fillStyle = '#2c3e50';
    points.forEach(p => {
        ctx.beginPath();
        ctx.arc(xOf(p.t), yOf(Number(p.v)), 2.5, 0, Math.PI * 2);
        ctx.fill();
    });

    const fmt = (t) => new Date(t).toLocaleTimeString('ru-RU', { hour: '2-digit', minute: '2-digit' });
    ctx.fillStyle = '#888';
    ctx.fillText(fmt(tMin), padL, cssH - 6);
    const lastLabel = fmt(tMax);
    ctx.fillText(lastLabel, padL + plotW - ctx.measureText(lastLabel).width, cssH - 6);

    if (legend) {
        const spanMin = Math.round((tMax - tMin) / 60000);
        const span = (spanMin < 60) ? `${spanMin} мин` : `${(spanMin / 60).toFixed(1)} ч`;
        legend.textContent = `точек: ${points.length}, ` +
            `${Math.min(...volts).toFixed(2)}…${Math.max(...volts).toFixed(2)} В, за ${span}`;
    }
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

async function loadPowerInfo() {
    try {
        const response = await fetch(ENDPOINTS.status, { cache: 'no-store' });
        if (!response.ok) {
            showStatus(`Статус недоступен: HTTP ${response.status}`, true);
            return;
        }
        const data = await response.json();
        renderPowerInfo(data);
        if (data.battery && data.battery.valid) {
            appendPowerHistory(data.battery.voltage, data.battery.percent);
        }
        drawPowerChart(readPowerHistory());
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
document.getElementById('powerHistoryClearBtn')?.addEventListener('click', () => {
    writePowerHistory([]);
    drawPowerChart([]);
    showStatus('История батареи очищена.');
});
window.addEventListener('resize', () => drawPowerChart(readPowerHistory()));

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
        // Уход с «Питания» гасит автообновление — иначе оно расходует батарею.
        if (item.dataset.tab !== 'power') stopPowerAutoRefresh();
    });
});

// Запуск
document.addEventListener('DOMContentLoaded', () => {
    initApp();
});

