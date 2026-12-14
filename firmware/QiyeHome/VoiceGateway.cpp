#include "VoiceGateway.h"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClient.h>
#include <esp_heap_caps.h>
#include <memory>

namespace voice_gateway {
using voice_audio::SampleRate;

static void le32(uint8_t *out, uint32_t value) {
    for (int i = 0; i < 4; ++i) out[i] = value >> (8*i);
}

int microphoneSlot(const int16_t *samples, uint32_t frames) {
    if (!frames) return 0;
    // The inactive I2S slot can carry a constant bias. Compare energy around
    // each slot's mean rather than letting its DC level determine selection.
    int64_t energy[2] = {}, sums[2] = {};
    for (uint32_t i = 0; i < frames; ++i) {
        for (int ch = 0; ch < 2; ++ch) {
            const int32_t v = samples[2*i+ch];
            energy[ch] += v * v;
            sums[ch] += v;
        }
    }
    for (int ch = 0; ch < 2; ++ch) {
        const int64_t mean = sums[ch] / frames;
        energy[ch] -= mean * (2 * sums[ch] - mean * frames);
    }
    return energy[1] > energy[0] ? 1 : 0;
}

SpeechResult transcribe(const char *host, const uint8_t *stereo, uint32_t bytes,
                        char (&result)[voice_audio::TranscriptCapacity], uint64_t &gatewayEpoch) {
    gatewayEpoch = 0;
    const auto samples = reinterpret_cast<const int16_t *>(stereo);
    const uint32_t frames = bytes / 4;
    const int slot = microphoneSlot(samples, frames);
    const uint32_t monoBytes = frames * 2;
    constexpr size_t headerSize = 44;
    std::unique_ptr<uint8_t, decltype(&heap_caps_free)> wav(
        static_cast<uint8_t *>(heap_caps_malloc(headerSize + monoBytes,
                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), heap_caps_free);
    if (!wav) return SpeechResult::GatewayUnavailable;

    uint8_t header[headerSize] = {
        'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',
        16,0,0,0,1,0,1,0,0,0,0,0,0,0,0,0,2,0,16,0,'d','a','t','a',0,0,0,0
    };
    le32(header + 4, monoBytes + 36);
    le32(header + 24, SampleRate);
    le32(header + 28, SampleRate * 2);
    le32(header + 40, monoBytes);
    memcpy(wav.get(), header, headerSize);
    auto mono = reinterpret_cast<int16_t *>(wav.get() + headerSize);
    for (uint32_t i = 0; i < frames; ++i) mono[i] = samples[2*i+slot];

    NetworkClient transport;
    HTTPClient http;
    http.setConnectTimeout(1800);
    http.setTimeout(12000);
    if (!http.begin(transport, host, 8765, "/transcribe")) return SpeechResult::GatewayUnavailable;
    const char *headers[] = {"X-Qiye-Unix-Time"};
    http.collectHeaders(headers, 1);
    http.addHeader("Content-Type", "audio/wav");
    const int code = http.POST(wav.get(), headerSize + monoBytes);
    wav.reset();
    if (code == 204) return SpeechResult::NoSpeech;
    const int length = http.getSize();
    if (code != 200 || length <= 0 || length >= int(sizeof(result))) {
        Serial.printf("[VOICE] gateway HTTP %d\n", code);
        return SpeechResult::GatewayUnavailable;
    }
    const String text = http.getString();
    if (text.length() != unsigned(length)) return SpeechResult::GatewayUnavailable;
    text.toCharArray(result, sizeof(result));
    const String timestamp = http.header(headers[0]);
    char *end;
    const uint64_t seconds = strtoull(timestamp.c_str(), &end, 10);
    if (*end == '\0' && seconds >= 1704067200ULL && seconds < 4102444800ULL) gatewayEpoch = seconds;
    return SpeechResult::Recognized;
}
}
