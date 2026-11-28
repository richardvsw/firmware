#pragma once
#include <Arduino.h>

#if __has_include(<Preferences.h>)
#include <Preferences.h>
#else
#include <map>
#include <string>
#include <fstream>
#include <sstream>
#include <stdlib.h>

class Preferences {
public:
    Preferences() : opened(false), readOnly(true) {}
    ~Preferences() { end(); }

    bool begin(const char *name, bool ro = false) {
        ns = name ? name : "default";
        readOnly = ro;
        opened = true;
        load();
        return true;
    }

    void end() {
        if (opened && !readOnly && dirty) save();
        opened = false;
    }

    bool putBool(const char *key, bool value) { return putString(key, value ? "1" : "0") > 0; }
    bool getBool(const char *key, bool defaultValue = false) {
        std::string val = getVal(key);
        if (val.empty()) return defaultValue;
        return (val == "1" || val == "true");
    }

    size_t putInt(const char *key, int32_t value) {
        char buf[32]; snprintf(buf, sizeof(buf), "%d", (int)value);
        return putString(key, buf);
    }

    int32_t getInt(const char *key, int32_t defaultValue = 0) {
        std::string val = getVal(key);
        if (val.empty()) return defaultValue;
        return atoi(val.c_str());
    }

    size_t putString(const char *key, const char *value) {
        if (!opened || readOnly || !key) return 0;
        store[ns][key] = value ? value : "";
        dirty = true;
        return strlen(value ? value : "");
    }

    size_t putString(const char *key, const String &value) { return putString(key, value.c_str()); }

    String getString(const char *key, const String &defaultValue = String()) {
        std::string val = getVal(key);
        if (val.empty()) return defaultValue;
        return String(val.c_str());
    }

    size_t getBytesLength(const char *key) {
        std::string val = getVal(key);
        return val.size() / 2;
    }

    size_t getBytes(const char *key, void *buf, size_t maxLen) {
        std::string val = getVal(key);
        if (val.empty() || !buf) return 0;
        size_t n = 0;
        uint8_t *p = (uint8_t *)buf;
        for (size_t i = 0; i + 1 < val.size() && n < maxLen; i += 2) {
            char hex[3] = { val[i], val[i+1], 0 };
            p[n++] = (uint8_t)strtoul(hex, nullptr, 16);
        }
        return n;
    }

    size_t putBytes(const char *key, const void *buf, size_t len) {
        if (!opened || readOnly || !key || !buf) return 0;
        std::string hex;
        hex.reserve(len * 2);
        const uint8_t *p = (const uint8_t *)buf;
        char byteHex[3];
        for (size_t i = 0; i < len; i++) {
            snprintf(byteHex, sizeof(byteHex), "%02X", p[i]);
            hex.append(byteHex);
        }
        store[ns][key] = hex;
        dirty = true;
        return len;
    }

    // the rest of the ESP32 calls the extras use
    size_t putUInt(const char *key, uint32_t value) {
        char buf[16]; snprintf(buf, sizeof(buf), "%u", (unsigned)value);
        return putString(key, buf);
    }

    uint32_t getUInt(const char *key, uint32_t defaultValue = 0) {
        std::string val = getVal(key);
        return val.empty() ? defaultValue : (uint32_t)strtoul(val.c_str(), nullptr, 10);
    }

    size_t putFloat(const char *key, float value) {
        char buf[32]; snprintf(buf, sizeof(buf), "%.9g", (double)value);
        return putString(key, buf);
    }

    float getFloat(const char *key, float defaultValue = 0) {
        std::string val = getVal(key);
        return val.empty() ? defaultValue : strtof(val.c_str(), nullptr);
    }

    bool remove(const char *key) {
        if (!opened || readOnly || !key || !store[ns].erase(key)) return false;
        dirty = true;
        return true;
    }

private:
    std::string ns;
    bool opened;
    bool readOnly;
    inline static std::map<std::string, std::map<std::string, std::string>> store;
    inline static bool loaded = false;
    inline static bool dirty = false;

    std::string getVal(const char *key) {
        if (!key) return "";
        auto it_ns = store.find(ns);
        if (it_ns != store.end()) {
            auto it_k = it_ns->second.find(key);
            if (it_k != it_ns->second.end()) return it_k->second;
        }
        return "";
    }

    static void load() {
        if (loaded) return;
        loaded = true;
        FILE *f = fopen("/prefs/chatui.txt", "r");
        if (!f) f = fopen("chatui.txt", "r");
        if (!f) return;
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            char *k = line;
            char *v = eq + 1;
            char *nl = strchr(v, '\r'); if (nl) *nl = 0;
            nl = strchr(v, '\n'); if (nl) *nl = 0;
            char *dot = strchr(k, '.');
            if (dot) {
                *dot = 0;
                store[k][dot + 1] = v;
            } else {
                store["chatui"][k] = v;
            }
        }
        fclose(f);
    }

    static void save() {
        dirty = false;
        FILE *f = fopen("/prefs/chatui.txt", "w");
        if (!f) f = fopen("chatui.txt", "w");
        if (!f) return;
        for (auto const &n : store) {
            for (auto const &kv : n.second) {
                fprintf(f, "%s.%s=%s\n", n.first.c_str(), kv.first.c_str(), kv.second.c_str());
            }
        }
        fclose(f);
    }
};
#endif
