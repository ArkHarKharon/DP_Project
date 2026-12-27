#include "TelemetryStore.hpp"
#include "NVSStorage.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>

// ---- Имена сегментов ------------------------------------------------
// /seg_00001.jsonl … — индекс в имени задаёт порядок (старые → новые).
static String segName(uint32_t idx) {
    char buf[24];
    snprintf(buf, sizeof(buf), "/seg_%05lu.jsonl", (unsigned long)idx);
    return String(buf);
}

// Индекс сегмента из имени файла; -1 — файл не наш.
static long segIndex(const char* path) {
    if (!path) return -1;
    const char* base = strrchr(path, '/');
    base = base ? base + 1 : path;
    unsigned long idx = 0;
    if (sscanf(base, "seg_%lu.jsonl", &idx) != 1) return -1;
    return (long)idx;
}

// ---- Счётчик загрузок ----------------------------------------------
// Хранится в NVS (namespace "telemetry", ключ "boot"): переживает и
// обновление ФС, и форматирование раздела истории.
static constexpr const char* NVS_NS   = "telemetry";
static constexpr const char* NVS_BOOT = "boot";

TelemetryStore& TelemetryStore::instance() {
    static TelemetryStore inst;
    return inst;
}

bool TelemetryStore::lock(uint32_t timeoutMs) {
    if (!_mtx) return true;                       // мьютекса ещё нет (до begin)
    return xSemaphoreTake(_mtx, pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
}

void TelemetryStore::unlock() {
    if (_mtx) xSemaphoreGive(_mtx);
}

bool TelemetryStore::begin() {
    _mounted = false;

    if (!_mtx) _mtx = xSemaphoreCreateMutex();

    // formatOnFail = true: в новом разделе LittleFS ещё не отформатирован.
    if (!_fs.begin(true, BASE_PATH, 4, PARTITION)) {
        Serial.printf("[Telemetry] раздел '%s' не смонтирован\n", PARTITION);
        return false;
    }
    _mounted = true;

    const int prev = NVSStorage::instance().getInt(NVS_NS, NVS_BOOT, 0);
    _boot = (uint32_t)prev + 1u;
    NVSStorage::instance().putInt(NVS_NS, NVS_BOOT, (int)_boot);

    scan();
    _lastUp = lastUpFromNewest();

    Serial.printf("[Telemetry] смонтирован: сегментов %u, записей %u, занято %u Б, boot %u\n",
                  (unsigned)_segs.size(), (unsigned)_records, (unsigned)_bytes, (unsigned)_boot);
    return true;
}

// Перечитать каталог: список сегментов, размеры и число строк в каждом.
// Вызывается один раз при старте — дальше счётчики ведутся в RAM.
void TelemetryStore::scan() {
    _segs.clear();
    _records = 0;
    _bytes   = 0;

    File dir = _fs.open("/");
    if (!dir) return;

    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
        // LittleFS отдаёт имя без ведущего '/' ("seg_00001.jsonl"), а open()
        // у FSImpl склеивает точку монтирования с путём — приводим к "/seg_…".
        String name = String(f.name());
        if (!name.startsWith("/")) name = "/" + name;
        if (segIndex(name.c_str()) < 0) continue;   // чужой файл — пропускаем

        Seg seg;
        seg.name  = name;
        seg.bytes = (uint32_t)f.size();

        uint32_t nl = 0;
        uint8_t buf[256];
        while (f.available()) {
            const int n = f.read(buf, sizeof(buf));
            if (n <= 0) break;
            for (int i = 0; i < n; ++i)
                if (buf[i] == '\n') ++nl;
        }
        seg.records = nl;

        _records += nl;
        _bytes   += seg.bytes;
        _segs.push_back(seg);
    }
    dir.close();

    // Индекс в имени пятизначный, поэтому лексикографический порядок = числовой.
    std::sort(_segs.begin(), _segs.end(),
              [](const Seg& a, const Seg& b) { return a.name < b.name; });
}

// Дописать строку в активный сегмент. Открытие на "a" + запись + закрытие:
// одна точка раз в 2 минуты — 720 записей в сутки, для LittleFS с
// wear-leveling это ничто, зато при просадке питания теряется максимум
// последняя строка.
bool TelemetryStore::append(const String& line, uint32_t maxBytes) {
    if (!_mounted || line.isEmpty()) return false;
    if (!lock()) return false;

    bool ok = false;

    // Активный сегмент: последний из существующих либо новый первый.
    if (_segs.empty()) {
        Seg seg;
        seg.name = segName(1);
        _segs.push_back(seg);
    } else if (_segs.back().bytes + line.length() + 1 > SEGMENT_BYTES) {
        const long idx = segIndex(_segs.back().name.c_str());
        Seg seg;
        seg.name = segName((uint32_t)((idx < 0 ? 0 : idx) + 1));
        _segs.push_back(seg);
    }

    Seg& active = _segs.back();
    File f = _fs.open(active.name, "a");
    if (f) {
        size_t written = f.print(line);
        written += f.print('\n');
        f.close();
        if (written >= 2) {
            active.bytes   += (uint32_t)written;
            active.records += 1;
            _records       += 1;
            _bytes         += (uint32_t)written;

            // up — первое поле строки: {"up":172800,…}
            const int upPos = line.indexOf("\"up\":");
            if (upPos >= 0) _lastUp = (uint32_t)line.substring(upPos + 5).toInt();

            trim(maxBytes);
            ok = true;
        }
    } else {
        Serial.printf("[Telemetry] не открыть %s на запись\n", active.name.c_str());
    }

    unlock();
    return ok;
}

// Обрезка кольца: удаляем самые старые сегменты, пока занято > maxBytes.
// Новейший сегмент не трогаем никогда — иначе потеряется только что записанное.
void TelemetryStore::trim(uint32_t maxBytes) {
    if (maxBytes == 0) return;
    while (_bytes > maxBytes && _segs.size() > 1) {
        const Seg oldest = _segs.front();
        if (!_fs.remove(oldest.name)) break;
        _bytes   = (_bytes   > oldest.bytes)   ? (_bytes   - oldest.bytes)   : 0;
        _records = (_records > oldest.records) ? (_records - oldest.records) : 0;
        _segs.erase(_segs.begin());
        Serial.printf("[Telemetry] удалён старый сегмент %s (%u Б)\n",
                      oldest.name.c_str(), (unsigned)oldest.bytes);
    }
}

bool TelemetryStore::clear() {
    if (!_mounted) return false;
    if (!lock()) return false;

    bool ok = true;
    for (const auto& seg : _segs) {
        if (!_fs.remove(seg.name)) ok = false;
    }
    _segs.clear();
    _records = 0;
    _bytes   = 0;
    _lastUp  = 0;

    unlock();
    return ok;
}

TelemetryInfo TelemetryStore::info() {
    TelemetryInfo i;
    i.mounted = _mounted;
    if (!_mounted) return i;
    if (!lock()) return i;

    i.records    = _records;
    i.bytes      = _bytes;
    i.segments   = (uint32_t)_segs.size();
    i.totalBytes = (uint32_t)_fs.totalBytes();
    i.usedBytes  = (uint32_t)_fs.usedBytes();
    i.boot       = _boot;
    i.lastUp     = _lastUp;

    unlock();
    return i;
}

std::vector<String> TelemetryStore::segmentNames() const {
    TelemetryStore* self = const_cast<TelemetryStore*>(this);
    self->lock();

    std::vector<String> out;
    out.reserve(_segs.size());
    for (const auto& seg : _segs) out.push_back(seg.name);

    self->unlock();
    return out;
}

// up последней строки новейшего сегмента — читаем только хвост файла.
uint32_t TelemetryStore::lastUpFromNewest() {
    if (_segs.empty()) return 0;
    File f = _fs.open(_segs.back().name, "r");
    if (!f) return 0;

    const uint32_t size = (uint32_t)f.size();
    const uint32_t tail = (size > 256) ? 256 : size;
    f.seek(size - tail);
    String chunk;
    while (f.available()) chunk += (char)f.read();
    f.close();

    const int nl = chunk.lastIndexOf('\n');
    const String line = (nl >= 0) ? chunk.substring(nl + 1) : chunk;
    const int upPos = line.indexOf("\"up\":");
    if (upPos < 0) return 0;
    return (uint32_t)line.substring(upPos + 5).toInt();
}

// ================================================================== //
//  TelemetryReader                                                   //
// ================================================================== //
bool TelemetryReader::begin(uint32_t skipLines, uint32_t limitLines) {
    end();
    auto& store = TelemetryStore::instance();
    if (!store.mounted()) return false;
    _names = store.segmentNames();
    _idx   = 0;
    _skip  = skipLines;
    _limit = limitLines;
    return openNext();
}

bool TelemetryReader::openNext() {
    auto& store = TelemetryStore::instance();
    while (_idx < _names.size()) {
        _file = store.fs().open(_names[_idx++], "r");
        if (_file) return true;
    }
    return false;
}

size_t TelemetryReader::read(uint8_t* buf, size_t maxLen) {
    size_t out = 0;
    while (out < maxLen) {
        if (!_file || !_file.available()) {
            if (_file) _file.close();
            if (!openNext()) break;      // сегменты кончились
        }
        const int c = _file.read();
        if (c < 0) {                     // конец файла — переходим к следующему
            _file.close();
            if (!openNext()) break;
            continue;
        }
        if (_skip > 0) {                 // пропускаем первые skipLines строк
            if (c == '\n') --_skip;
            continue;
        }
        buf[out++] = (uint8_t)c;
        if (c == '\n' && _limit > 0) {
            if (--_limit == 0) { _file.close(); break; }   // отдали limitLines
        }
    }
    return out;
}

void TelemetryReader::end() {
    if (_file) _file.close();
    _names.clear();
    _idx   = 0;
    _skip  = 0;
    _limit = 0;
}
