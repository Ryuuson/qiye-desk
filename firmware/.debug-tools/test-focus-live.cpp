// Host-only, real-time focus check. Uses the same timer and label as the device.
#include "../QiyeHome/ExperimentState.h"
#include <assert.h>
#include <string.h>
#include <windows.h>

int main() {
    qiye::FocusTimer timer;
    qiye::SavedState history;
    char display[8];
    assert(timer.configure(60 * 60 * 1000, false));
    timer.start(GetTickCount());
    timer.formatRemaining(display);
    assert(!strcmp(display, "60:00"));
    printf("Starting %s\n", display);
    fflush(stdout);
    bool paused = false;
    unsigned previous = 60;
    while (timer.active()) {
        Sleep(200);
        if (timer.tick(GetTickCount())) history.record(timer);
        timer.formatRemaining(display);
        const unsigned minutes = (timer.remaining + 59999) / 60000;
        if (minutes != previous) {
            previous = minutes;
            printf("Remaining %s\n", display);
            fflush(stdout);
        }
        if (!paused && minutes == 59) {
            timer.pause();
            const auto held = timer.remaining;
            Sleep(2000);
            assert(!timer.tick(GetTickCount()) && timer.remaining == held);
            assert(!timer.configure(25000, false));
            timer.start(GetTickCount());
            paused = true;
        }
    }
    assert(paused && !strcmp(display, "00:00"));
    assert(!timer.tick(GetTickCount()));
    assert(history.completed == 1 && history.count == 1 && history.seconds == 3600);
    puts("PASS: one 3600 s focus record");
}
