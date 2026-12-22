#pragma once
#include "VoiceState.h"
#include "VoiceTask.h"

namespace voice_audio {
enum class ReminderOutput { Available, Muted, Unavailable };
bool begin();
State snapshot();
bool press(bool chat = false, bool agent = false);
bool reply(const uint8_t *mono, unsigned samples);
void release();
void cancel();
bool replay();
bool testSpeaker();
bool playReminder();
ReminderOutput reminderOutput();
bool takeTaskCommand(qiye::VoiceTask &task, uint64_t &gatewayEpoch);
bool retry();
void setGateway(const char *address);
bool gatewayConfigured();
void asrResponse(const char *line);
// Updated and checked by the main loop, latched at press.
inline uint32_t &asrBeat() { static uint32_t t; return t; }
inline bool usbAsr(uint32_t now) { return asrBeat() && now-asrBeat()<8500; }
uint8_t volume();
void setVolume(uint8_t percent);
}
