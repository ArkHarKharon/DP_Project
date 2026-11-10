#include "NVSStorage.hpp"

NVSStorage& NVSStorage::instance() {
    static NVSStorage inst;
    return inst;
}

String NVSStorage::getString(const char* ns, const char* key, const String& def) const {
    Preferences p;
    if (!p.begin(ns, true)) return def;
    String v = p.getString(key, def);
    p.end();
    return v;
}

bool NVSStorage::putString(const char* ns, const char* key, const String& val) {
    Preferences p;
    if (!p.begin(ns, false)) return false;
    bool ok = p.putString(key, val) > 0;
    p.end();
    return ok;
}

int NVSStorage::getInt(const char* ns, const char* key, int def) const {
    Preferences p;
    if (!p.begin(ns, true)) return def;
    int v = p.getInt(key, def);
    p.end();
    return v;
}

bool NVSStorage::putInt(const char* ns, const char* key, int val) {
    Preferences p;
    if (!p.begin(ns, false)) return false;
    bool ok = p.putInt(key, val) > 0;
    p.end();
    return ok;
}

float NVSStorage::getFloat(const char* ns, const char* key, float def) const {
    Preferences p;
    if (!p.begin(ns, true)) return def;
    int v = p.getFloat(key, def);
    p.end();
    return v;
}

bool NVSStorage::putFloat(const char* ns, const char* key, int val) {
    Preferences p;
    if (!p.begin(ns, false)) return false;
    bool ok = p.putFloat(key, val) > 0;
    p.end();
    return ok;
}

bool NVSStorage::getBool(const char* ns, const char* key, bool def) const {
    Preferences p;
    if (!p.begin(ns, true)) return def;
    bool v = p.getBool(key, def);
    p.end();
    return v;
}

bool NVSStorage::putBool(const char* ns, const char* key, bool val) {
    Preferences p;
    if (!p.begin(ns, false)) return false;
    bool ok = p.putBool(key, val);
    p.end();
    return ok;
}

size_t NVSStorage::getBytes(const char* ns, const char* key, void* out, size_t maxLen) const {
    Preferences p;
    if (!p.begin(ns, true)) return 0;
    size_t n = p.getBytes(key, out, maxLen);
    p.end();
    return n;
}

bool NVSStorage::putBytes(const char* ns, const char* key, const void* data, size_t len) {
    Preferences p;
    if (!p.begin(ns, false)) return false;
    bool ok = p.putBytes(key, data, len) > 0;
    p.end();
    return ok;
}

void NVSStorage::remove(const char* ns, const char* key) {
    Preferences p;
    if (!p.begin(ns, false)) return;
    p.remove(key);
    p.end();
}

void NVSStorage::clearNS(const char* ns) {
    Preferences p;
    if (!p.begin(ns, false)) return;
    p.clear();
    p.end();
}

bool NVSStorage::isKeyExists(const char* ns, const char* key) {
    Preferences p;
    if (!p.begin(ns, true)) return false;
    if (!p.isKey(key)) return false;
    p.end();
    return true;
}
