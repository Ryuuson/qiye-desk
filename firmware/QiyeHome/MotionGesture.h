#pragma once
#include <stdint.h>

namespace desk_motion {
// Landscape X is the axis that alternates during the recorded left-right shake.
// Angular rate can delay rearming, but turning alone never counts as a stroke.
struct Gesture {
    float accelLimit=0.45f, gyroLimit=30;
    float baseX=0;
    uint32_t last=0, strokeTime=0, trigger=0, quietSince=0;
    int direction=0;
    unsigned strokes=0;
    bool seeded=false, latched=false;

    bool sample(uint32_t now, float ax, float, float, float gx, float gy, float gz) {
        const uint32_t dt=now-last;
        last=now;
        if (!seeded || dt>230) {
            baseX=ax;
            seeded=true;
            strokes=0;
            quietSince=0;
        }
        const float dx=ax-baseX;
        baseX += dx*dt/(240.f+dt);
        const float magnitude=dx<0 ? -dx : dx;
        if (latched) {
            const float rotation=gx*gx+gy*gy+gz*gz;
            if (magnitude>=accelLimit*0.5f || rotation>=gyroLimit*gyroLimit) quietSince=0;
            else if (!quietSince) quietSince=now;
            if (now-trigger>=1000 && quietSince && now-quietSince>=320) latched=false;
            return false;
        }
        if (magnitude<accelLimit) return false;

        const int sign=dx>0 ? 1 : -1;
        const uint32_t interval=now-strokeTime;
        if (interval>310) strokes=0;
        if (strokes && sign==direction) return false;
        if (interval<65) strokes=0;  // Reject rapid chatter from a single impact.
        direction=sign;
        strokeTime=now;
        if (++strokes<4) return false;
        strokes=0;
        latched=true;
        trigger=now;
        quietSince=0;
        return true;
    }
};
}
