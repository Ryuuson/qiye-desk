#pragma once
#include "VoiceState.h"
#include "VoiceTask.h"

namespace voice_audio {
enum class ReminderOutput { Available, Muted, Unavailable };
bool begin();
State snapshot();
bool press(bool chat = false);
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
uint8_t volume();
void setVolume(uint8_t percent);
}
