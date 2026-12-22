#pragma once
#include <stddef.h>
#include <functional>
#include "VoiceState.h"

namespace voice_chat {
using voice_audio::SpeechResult;
// The existing audio worker owns recording, transport and playback for the turn.
struct Output {
    bool (*canceled)();
    bool (*play)(const int16_t *mono, size_t frames);
    void (*caption)(const char *text);
    std::function<bool(const char *text)> heard;  // true when handled as a device command
};
SpeechResult converse(const int16_t *stereo, size_t frames, const Output &output);
// Called only by the audio worker between commands.
bool pollSession();
void requestClose();
}
