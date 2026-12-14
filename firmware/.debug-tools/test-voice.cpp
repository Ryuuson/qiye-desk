#include "../QiyeHome/VoiceState.h"
#include <assert.h>
#include <stdio.h>
using namespace voice_audio;
int main() {
    State state;
    assert(!state.press());
    state.ready();
    assert(!state.replay());
    assert(state.press());
    assert(!state.press());
    state.release(); // Release can arrive before the worker receives the notification.
    assert(state.takeCommand() == Command::Record);
    state.beginRecording();
    assert(!state.finishRecording());
    assert(state.phase == Phase::TooShort && !state.working);
    assert(state.press());
    assert(state.takeCommand() == Command::Record);
    state.beginRecording();
    assert(!state.addBytes(3, 0));
    assert(state.addBytes(MinBytes, 32768));
    state.release();
    assert(state.finishRecording());
    assert(state.phase == Phase::Playing && !state.press());
    state.ready();
    assert(state.replay());
    assert(state.takeCommand() == Command::Replay);
    state.cancel();
    assert(state.canceled && state.bytes == MinBytes);
    state.ready();
    assert(state.press() && !state.canceled);
    state.takeCommand();
    state.beginRecording();
    assert(state.addBytes(MaxBytes, 0));
    assert(state.limitReached && !state.addBytes(4, 0));
    assert(state.finishRecording());
    state.ready();
    assert(state.press());
    state.cancel(); // Canceled recording must not automatically replay or retain a partial clip.
    state.takeCommand();
    state.beginRecording();
    assert(!state.finishRecording());
    assert(state.phase == Phase::Ready && state.bytes == 0);
    assert(state.press());
    state.takeCommand();
    state.fail(Fault::Read);
    assert(state.working && state.phase == Phase::Error && !state.press());
    puts("PASS voice control: press/release race, short clip, frame alignment, minimum/maximum duration, replay, cancel, busy exclusion, fault lifecycle.");
}
