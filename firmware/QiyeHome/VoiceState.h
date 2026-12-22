#pragma once
#include <stdint.h>
#include "VoiceFact.h"

namespace voice_audio {
enum class Phase { Unavailable, Ready, Recording, Recognizing, Playing, TooShort, Error };
enum class SpeechResult { None, Recognized, NoSpeech, GatewayUnavailable, Activation, ChatReply, ChatError };
enum class Command { None, Record, Replay, TestTone, Reminder };
enum class Fault { None, Memory, Codec, I2S, Worker, Read, Write };
constexpr uint32_t SampleRate = 16000;
constexpr uint32_t BytesPerSecond = SampleRate * 2 * 2;
constexpr uint32_t MaxBytes = BytesPerSecond * 10;
constexpr uint32_t MinBytes = BytesPerSecond / 4;
constexpr uint32_t TranscriptCapacity = 361;

// All device access to this state is protected by the audio engine's short critical section.
struct State {
    Phase phase = Phase::Unavailable;
    Command pending = Command::None;
    Fault fault = Fault::None;
    bool held = false;
    bool canceled = false;
    bool limitReached = false;
    bool working = false;
    bool reminderPlaying = false;
    uint32_t bytes = 0;
    uint16_t peak = 0;
    SpeechResult speech = SpeechResult::None;
    qiye::Fact fact = qiye::Fact::None;
    char transcript[TranscriptCapacity] = {};
    char chatText[220] = {};
    bool chatTurn = false;

    void ready() {
        phase = Phase::Ready;
        peak = 0;
        pending = Command::None;
        held = false;
        working = false;
        reminderPlaying = false;
    }
    bool press() {
        if (working || (phase != Phase::Ready && phase != Phase::TooShort)) return false;
        held = true;
        canceled = false;
        limitReached = false;
        bytes = 0;
        peak = 0;
        speech = SpeechResult::None;
        fact = qiye::Fact::None;
        transcript[0] = '\0';
        chatText[0] = '\0';
        chatTurn = false;
        phase = Phase::Recording;
        pending = Command::Record;
        return true;
    }
    void release() { held = false; }
    void cancel() {
        canceled = true;
        held = false;
    }
    bool replay() {
        if (working || phase != Phase::Ready || bytes < MinBytes) return false;
        canceled = false;
        chatTurn = false;
        phase = Phase::Playing;
        pending = Command::Replay;
        return true;
    }
    bool queueTone(Command tone) {
        if (working || (phase != Phase::Ready && phase != Phase::TooShort)) return false;
        canceled = false;
        chatTurn = false;
        phase = Phase::Playing;
        pending = tone;
        reminderPlaying = tone == Command::Reminder;
        return true;
    }
    Command takeCommand() {
        const Command result = pending;
        pending = Command::None;
        if (result != Command::None) working = true;
        return result;
    }
    void beginRecording() {
        bytes = 0;
        peak = 0;
    }
    bool addBytes(uint32_t count, uint16_t level) {
        if (count % 4 || count > MaxBytes - bytes) return false;
        bytes += count;
        peak = level;
        limitReached = bytes == MaxBytes;
        return true;
    }
    bool finishRecording(bool recognize = false) {
        held = false;
        peak = 0;
        if (canceled) { bytes = 0; ready(); return false; }
        if (bytes < MinBytes) { bytes = 0; working = false; phase = Phase::TooShort; return false; }
        phase = recognize ? Phase::Recognizing : Phase::Playing;
        return true;
    }
    void fail(Fault value) {
        fault = value;
        phase = Phase::Error;
        held = false;
        peak = 0;
        pending = Command::None;
        reminderPlaying = false;
    }
};
}
