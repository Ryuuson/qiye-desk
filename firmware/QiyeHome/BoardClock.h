#pragma once
#include <Wire.h>
#include <atomic>
#include <esp_sntp.h>
#include <sys/time.h>
#include <time.h>

namespace board_clock {
constexpr time_t Earliest = 1704067200;
constexpr time_t End = 4102444800LL;
inline bool validEpoch(time_t epoch) { return epoch >= Earliest && epoch < End; }
// PCF85063A at address 0x51 on the Waveshare 3.5B shared I2C bus.
constexpr uint8_t Address = 0x51;
constexpr uint8_t Control = 0x00;
constexpr uint8_t Ram = 0x03;
constexpr uint8_t Seconds = 0x04;
constexpr uint8_t LocalTimeMarker = 0x51;
static std::atomic<bool> networkSync{false};

static bool readRegisters(uint8_t reg, uint8_t *data, uint8_t count) {
    Wire.beginTransmission(Address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(Address, count) != count) return false;
    for (uint8_t i = 0; i < count; ++i) data[i] = Wire.read();
    return true;
}

static bool writeRegisters(uint8_t reg, const uint8_t *data, uint8_t count) {
    Wire.beginTransmission(Address);
    Wire.write(reg);
    Wire.write(data, count);
    return Wire.endTransmission() == 0;
}

static uint8_t bcd(unsigned value) { return (value / 10 << 4) | (value % 10); }
static int decimal(uint8_t value) { return (value >> 4) * 10 + (value & 15); }

static bool saveRtc(time_t epoch) {
    tm local{};
    if (!validEpoch(epoch) || !localtime_r(&epoch, &local)) return false;
    uint8_t control;
    if (!readRegisters(Control, &control, 1)) return false;
    const uint8_t running24h = control & ~0x22;
    if (control != running24h && !writeRegisters(Control, &running24h, 1)) return false;
    const uint8_t data[] = {
        bcd(local.tm_sec), bcd(local.tm_min), bcd(local.tm_hour), bcd(local.tm_mday),
        static_cast<uint8_t>(local.tm_wday), bcd(local.tm_mon + 1), bcd(local.tm_year % 100)
    };
    const bool stored = writeRegisters(Seconds, data, sizeof(data)) && writeRegisters(Ram, &LocalTimeMarker, 1);
    Serial.println(stored ? "[RTC] clock saved" : "[RTC] clock write failed");
    return stored;
}

static bool setUnixTime(time_t epoch) {
    if (!validEpoch(epoch)) return false;
    timeval now{epoch, 0};
    if (settimeofday(&now, nullptr) != 0) return false;
    saveRtc(epoch);
    return true;
}

static void begin() {
    sntp_set_time_sync_notification_cb([](timeval *) { networkSync.store(true); });
    uint8_t data[8];
    if (!readRegisters(Ram, data, sizeof(data)) || data[0] != LocalTimeMarker || (data[1] & 0x80)) {
        Serial.println("[RTC] clock needs synchronization");
        return;
    }
    tm local{};
    local.tm_sec = decimal(data[1] & 0x7f);
    local.tm_min = decimal(data[2] & 0x7f);
    local.tm_hour = decimal(data[3] & 0x3f);
    local.tm_mday = decimal(data[4] & 0x3f);
    local.tm_mon = decimal(data[6] & 0x1f) - 1;
    local.tm_year = decimal(data[7]) + 100;
    tm normalized = local;
    const time_t epoch = mktime(&normalized);
    if (!validEpoch(epoch) || local.tm_sec != normalized.tm_sec || local.tm_min != normalized.tm_min ||
        local.tm_hour != normalized.tm_hour || local.tm_mday != normalized.tm_mday ||
        local.tm_mon != normalized.tm_mon || local.tm_year != normalized.tm_year) {
        Serial.println("[RTC] clock needs synchronization");
        return;
    }
    timeval now{epoch, 0};
    if (settimeofday(&now, nullptr) == 0)
        Serial.printf("[RTC] clock restored: %lld\n", static_cast<long long>(epoch));
}

static void poll() {
    if (networkSync.exchange(false)) saveRtc(time(nullptr));
}
}
