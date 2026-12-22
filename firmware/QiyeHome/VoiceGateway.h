#pragma once
#include <stdint.h>
#include "VoiceState.h"

namespace voice_gateway {
using voice_audio::SpeechResult;
int microphoneSlot(const int16_t *stereo, uint32_t frames);
SpeechResult transcribe(const char *host, const uint8_t *stereo, uint32_t bytes,
                        char (&result)[voice_audio::TranscriptCapacity], uint64_t &gatewayEpoch);
}
