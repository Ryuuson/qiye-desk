#pragma once
#include <stdint.h>

namespace qiye {
// Pure C++11. The owner saves the state, supplies Unix seconds (0 if unset)
// and sends only live completion events, never restored history or demos.
struct PetCare {
    enum : uint32_t { MaxFood=9 };
    uint32_t food=3;
    uint32_t feeds=0, pats=0, plays=0;
    uint32_t lastCare=0, joy=0;
    uint32_t rewarded[8]={};
    uint32_t cursor=0;

    // Preserve Companion's three-hour mood decay. No loss of food or growth.
    static unsigned decay(unsigned value,uint32_t last,uint32_t now) {
        if (now<=last) return value;
        const uint32_t periods=(now-last)/10800;
        return periods>=7 ? 0 : value>>periods;
    }
    unsigned energy(uint32_t now) const { return decay(joy,lastCare,now); }
    static const char *moodName(unsigned score) {
        return score>=60 ? "兴奋" : score>=25 ? "开心" : "悠闲";
    }
    const char *mood(uint32_t now) const { return moodName(energy(now)); }

    bool feed(uint32_t now) {
        if (!food) return false;
        --food; ++feeds; cheer(now,30);
        return true;
    }
    void pat(uint32_t now) { ++pats; cheer(now,12); }
    void play(uint32_t now) { ++plays; cheer(now,20); }

    // Returns the actual food added. Pass a permanent task ID, never a slot.
    // A slot-only store can omit the ID if completion removes the task.
    unsigned taskDone(uint32_t id=0) {
        if (id) {
            for (uint32_t prior:rewarded) if (prior==id) return 0;
            rewarded[cursor%8]=id;
            ++cursor;
        }
        return give(1);
    }
    // Call once on natural completion. Seconds are elapsed, not planned.
    unsigned focusDone(uint32_t seconds) {
        return give(seconds>=1500 ? 2 : seconds>=60 ? 1 : 0);
    }
    unsigned growth(uint32_t visitDays,uint32_t focusSeconds) const {
        return visitDays + focusSeconds/1500 + feeds;
    }
    static unsigned nextBond(unsigned points) {
        return points<3 ? 3 : points<7 ? 7 : points<21 ? 21 : 0;
    }
    static const char *bond(unsigned points) {
        return points>=21 ? "默契搭档" : points>=7 ? "老朋友" : points>=3 ? "好朋友" : "初相识";
    }
private:
    void cheer(uint32_t now,unsigned points) {
        const unsigned sum=energy(now)+points;
        joy=sum>100 ? 100 : sum;
        lastCare=now;
    }
    unsigned give(unsigned amount) {
        if (food>=MaxFood) return 0;
        if (amount>MaxFood-food) amount=MaxFood-food;
        food+=amount;
        return amount;
    }
};
} // namespace qiye
