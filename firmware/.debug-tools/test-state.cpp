#include "../QiyeHome/ExperimentState.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main() {
    qiye::FocusTimer timer;
    assert(timer.configure(10000, true));
    timer.start(100);
    assert(!timer.tick(1100));
    assert(timer.remaining == 9000);
    timer.pause();
    assert(!timer.tick(90000));
    assert(timer.remaining == 9000);
    assert(!timer.configure(300000, false));
    timer.start(90000);
    assert(!timer.tick(98999));
    assert(timer.tick(99000));
    assert(!timer.tick(100000)); // Completion is emitted once.
    assert(timer.state == qiye::TimerState::Finished);
    qiye::SavedState saved;
    saved.record(timer);
    assert(saved.count == 1 && saved.completed == 0 && saved.seconds == 0);
    timer.configure(300000, false);
    timer.start(0);
    assert(timer.tick(300000));
    saved.record(timer);
    assert(saved.completed == 1 && saved.seconds == 300);
    assert(saved.records[0].demo == 0 && saved.records[1].demo == 1);
    for (int i=0; i<10; ++i) saved.record(timer);
    assert(saved.count == 6 && saved.completed == 11);
    timer.reset();
    assert(timer.remaining == 300000 && timer.state == qiye::TimerState::Ready);
    timer.configure(10000, true);
    timer.start(UINT32_MAX - 500);
    assert(!timer.tick(499));
    assert(timer.remaining == 9000); // millis wraparound.
    assert(timer.tick(9499));
    saved.tasks = 5;
    saved.brightness = 45;
    saved.dark = 1;
    unsigned char bytes[sizeof(saved)];
    memcpy(bytes, &saved, sizeof(saved));
    qiye::SavedState restored;
    memcpy(&restored, bytes, sizeof(restored));
    assert(restored.valid() && restored.tasks == 5 && restored.brightness == 45 && restored.dark == 1);
    restored.count = 7;
    assert(!restored.valid());
    restored = saved;
    restored.version = 99;
    assert(!restored.valid());
    puts("PASS native C++: pause/resume, locked duration, delayed ticks, one completion, demo exclusion, six-record bound, reset, millis wrap, snapshot roundtrip, corrupt snapshot rejection.");
}
