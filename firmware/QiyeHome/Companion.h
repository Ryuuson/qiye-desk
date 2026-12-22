#pragma once
#include "ExperimentState.h"
#include "PetCare.h"
#include <time.h>

namespace qiye {
// A visit is the first touch in a six-hour slot. Focus uses actual seconds.
// Replay the same events on startup so the diary and the pet agree.
struct Companion {
    struct Period {
        uint32_t greeting=0, seconds=0;
        unsigned count=0;
    };
    struct Day {
        uint32_t key=0;
        Period periods[4];
    };
    Day recent[7]{};
    const Day *on(uint32_t day) const {
        const auto &entry=recent[day%7];
        return entry.key==day ? &entry : nullptr;
    }
    const char *journal = nullptr;
    uint32_t lastVisit = 0, days = 0, streak = 0;
    uint32_t lastEvent = 0, lastFocus = 0, focusSeconds = 0, sessions = 0;
    unsigned excitement = 0;

    static uint32_t date(time_t at) { return (at + 8 * 3600) / 86400; }
    PetCare care{};
    unsigned diaryEnergy(time_t at) const {
        return PetCare::decay(excitement,lastEvent,at>0 ? uint32_t(at) : 0);
    }
    unsigned energy(time_t at) const {
        const unsigned sum=diaryEnergy(at)+care.energy(at>0 ? uint32_t(at) : 0);
        return sum>100 ? 100 : sum;
    }
    const char *mood(time_t at) const { return PetCare::moodName(energy(at)); }
    unsigned growth() const { return care.growth(days,focusSeconds); }
    unsigned nextBond() const { return PetCare::nextBond(growth()); }
    const char *bond() const { return PetCare::bond(growth()); }
    unsigned consecutive(time_t at) const {
        return date(at) > lastVisit + 1 ? 0 : streak;
    }
    void apply(uint32_t at, unsigned seconds) {
        const auto day = date(at);
        auto &entry=recent[day%7];
        if (entry.key!=day) entry=Day{day,{}};
        // The CSV records the end of each focus session, including an early stop.
        auto &period=entry.periods[((at/3600+8)%24)/6];
        if (seconds) {
            ++period.count;
            period.seconds+=seconds;
        } else if (!period.greeting) period.greeting=at;
        const unsigned gain = seconds ? (seconds >= 600 ? 35 : 12) : 30;
        excitement = diaryEnergy(at) + gain;
        if (excitement > 100) excitement = 100;
        lastEvent = at;
        if (seconds) {
            lastFocus = at;
            focusSeconds += seconds;
            ++sessions;
        } else if (day != lastVisit) {
            streak = day == lastVisit + 1 ? streak + 1 : 1;
            lastVisit = day;
            ++days;
        }
    }
    void begin(const char *path, PetWeek &week) {
        journal = path;
        FILE *file = fopen(path, "r");
        if (!file) return;
        char line[64];
        unsigned at, seconds;
        while (fgets(line, sizeof(line), file)) {
            if (sscanf(line, "%u,%u", &at, &seconds) != 2) continue;
            apply(at, seconds);
            if (!seconds) week.greet(date(at), (at / 3600 + 8) % 24);
        }
        fclose(file);
    }
    void remember(time_t now, unsigned seconds) {
        apply(now, seconds);
        if (!journal) return;
        FILE *file = fopen(journal, "a");
        if (!file) { journal = nullptr; return; }
        const bool written = fprintf(file, "%u,%u\n", unsigned(now), seconds) > 0;
        if (fclose(file) != 0 || !written) journal = nullptr;
    }
};
}
