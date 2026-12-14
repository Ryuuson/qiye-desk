#pragma once
#include <stdint.h>
#include <stdio.h>

namespace qiye {
enum class TimerState { Ready, Running, Paused, Finished };

struct FocusTimer {
    TimerState state = TimerState::Ready;
    uint32_t duration = 25 * 60 * 1000;
    uint32_t remaining = duration;
    uint32_t lastTick = 0;
    bool demo = false;

    bool active() const { return state == TimerState::Running || state == TimerState::Paused; }
    void formatRemaining(char (&value)[8]) const {
        // Round partial seconds up, so 00:00 means the timer has actually finished.
        const uint32_t seconds = (remaining + 999) / 1000;
        snprintf(value, sizeof(value), "%02lu:%02lu", (unsigned long)(seconds / 60),
                 (unsigned long)(seconds % 60));
    }

    bool tick(uint32_t now) {
        if (state != TimerState::Running) return false;
        const uint32_t elapsed = now - lastTick;
        lastTick = now;
        if (elapsed >= remaining) {
            remaining = 0;
            state = TimerState::Finished;
            return true;
        }
        remaining -= elapsed;
        return false;
    }
    void start(uint32_t now) {
        if (state == TimerState::Finished) remaining = duration;
        lastTick = now;
        state = TimerState::Running;
    }
    void pause() { if (state == TimerState::Running) state = TimerState::Paused; }
    void reset() { remaining = duration; state = TimerState::Ready; }
    bool configure(uint32_t milliseconds, bool demonstration) {
        if (active()) return false;
        duration = milliseconds;
        demo = demonstration;
        reset();
        return true;
    }
};

struct Record {
    uint32_t seconds;
    uint32_t demo;
};

// One entry per local day. A date tag prevents stale slots from last week showing up.
struct FocusWeek {
    struct Day { uint32_t date, seconds; };
    Day days[7] = {};
    void add(uint32_t day, const FocusTimer &session) {
        if (session.demo) return;
        auto &entry = days[day % 7];
        if (entry.date != day) entry = {day, 0};
        entry.seconds += session.duration / 1000;
    }
    uint32_t secondsOn(uint32_t day) const {
        const auto &entry = days[day % 7];
        return entry.date == day ? entry.seconds : 0;
    }
};

// Seven date tags, each with four bits for the six-hour periods of a day.
struct PetWeek {
    uint32_t days[7] = {};
    unsigned visits(uint32_t day) const {
        const uint32_t entry = days[day % 7];
        return entry >> 4 == day ? entry & 15u : 0;
    }
    bool greet(uint32_t day, unsigned hour) {
        const unsigned bit = 1u << (hour / 6);
        const unsigned seen = visits(day);
        if (seen & bit) return false;
        days[day % 7] = (day << 4) | seen | bit;
        return true;
    }
};

// Stored as one NVS blob so related fields are committed together.
struct SavedState {
    uint32_t version = 1;
    uint32_t completed = 0;
    uint32_t seconds = 0;
    uint32_t tasks = 0;
    uint32_t brightness = 80;
    uint32_t dark = 0;
    uint32_t count = 0;
    Record records[6] = {};

    bool valid() const {
        if (version != 1 || tasks > 7 || brightness < 15 || brightness > 100 || dark > 1 || count > 6) return false;
        for (uint32_t i = 0; i < count; ++i) {
            if (records[i].demo > 1 || records[i].seconds == 0 || records[i].seconds > 7200) return false;
        }
        return true;
    }
    void record(const FocusTimer &timer) {
        for (int i = 5; i > 0; --i) records[i] = records[i - 1];
        records[0] = {timer.duration / 1000, timer.demo ? 1u : 0u};
        if (count < 6) ++count;
        if (!timer.demo) { ++completed; seconds += timer.duration / 1000; }
    }
};
}
