#pragma once
#include "TaskBook.h"

namespace qiye {
struct GapPlan {
    unsigned mask = 0, minutes = 0, count = 0;
};

// At most eight tasks. Visit every pending subset, preferring fewer switches
// when totals match. Keeping the first equal score makes the result stable.
inline GapPlan planGap(const TaskBook &book, unsigned budget) {
    unsigned pending = 0;
    for (unsigned i = 0; i < book.count; ++i)
        if (!book.items[i].done && book.items[i].minutes <= budget) pending |= 1u << i;
    GapPlan best;
    for (unsigned mask = 1; mask <= pending; ++mask) {
        if (mask & ~pending) continue;
        GapPlan current{mask, 0, 0};
        for (unsigned i = 0; i < book.count; ++i) {
            if (!(mask & (1u << i))) continue;
            current.minutes += book.items[i].minutes;
            ++current.count;
        }
        if (current.minutes > budget) continue;
        if (current.minutes > best.minutes ||
            (current.minutes == best.minutes && current.count < best.count)) best = current;
    }
    return best;
}
}
