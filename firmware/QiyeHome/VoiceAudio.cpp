#include "VoiceAudio.h"
#include <Arduino.h>
#include <ESP_I2S.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "es8311.h"
#include "VoiceGateway.h"
#include "VoiceChat.h"

namespace voice_audio {
static I2SClass audio;
static es8311_handle_t codec = nullptr;
static uint8_t *clip = nullptr;
static TaskHandle_t workerTask = nullptr;
static portMUX_TYPE stateLock = portMUX_INITIALIZER_UNLOCKED;
static State state;
static qiye::VoiceTask unreadTask;
static bool agentTurn, usbTurn;
static unsigned asrKey, asrUsed;
static bool asrDone;
static char asrText[TranscriptCapacity];

void asrResponse(const char *line) {
    if(!strcmp(line,"@QV8|asr")) { asrBeat()=millis(); return; }
    unsigned key,offset;
    int pos=0;
    if(sscanf(line+4,"|%8x|%u%n",&key,&offset,&pos)!=2 || !key) return;
    const char *hex=line+4+pos;
    uint8_t chunk[96];
    size_t size=0;
    if(line[3]=='8'){
        if(*hex++!='|')return;
        size_t n=strlen(hex);
        if(n%2 || n>2*sizeof(chunk))return;
        for(;size<n/2;size++){
            unsigned v;
            if(sscanf(hex+2*size,"%2x",&v)!=1 || !v)return;
            chunk[size]=v;
        }
    }
    portENTER_CRITICAL(&stateLock);
    if(key==asrKey && offset==asrUsed && !asrDone && asrUsed+size<sizeof(asrText)){
        memcpy(asrText+asrUsed,chunk,size);
        asrUsed+=size;
        asrText[asrUsed]=0;
        asrDone=line[3]=='9';
    }
    portEXIT_CRITICAL(&stateLock);
}
static uint64_t recognitionEpoch = 0;
static uint8_t playbackVolume = 50;
uint8_t volume() {
    portENTER_CRITICAL(&stateLock);
    const uint8_t result = playbackVolume;
    portEXIT_CRITICAL(&stateLock);
    return result;
}
void setVolume(uint8_t percent) {
    portENTER_CRITICAL(&stateLock);
    playbackVolume = percent;
    portEXIT_CRITICAL(&stateLock);
}
static char gateway[16] = {};

void setGateway(const char *address) {
    portENTER_CRITICAL(&stateLock);
    strlcpy(gateway, address, sizeof(gateway));
    portEXIT_CRITICAL(&stateLock);
}

bool gatewayConfigured() {
    portENTER_CRITICAL(&stateLock);
    const bool configured = gateway[0] != '\0';
    portEXIT_CRITICAL(&stateLock);
    return configured;
}

State snapshot() {
    portENTER_CRITICAL(&stateLock);
    const State result = state;
    portEXIT_CRITICAL(&stateLock);
    return result;
}

bool takeTaskCommand(qiye::VoiceTask &task, uint64_t &gatewayEpoch) {
    portENTER_CRITICAL(&stateLock);
    const bool available = unreadTask.action != qiye::VoiceTaskAction::None;
    if (available) {
        task = unreadTask;
        gatewayEpoch = recognitionEpoch;
        unreadTask.action = qiye::VoiceTaskAction::None;
    }
    portEXIT_CRITICAL(&stateLock);
    return available;
}

static void fail(Fault fault) {
    portENTER_CRITICAL(&stateLock);
    state.fail(fault);
    portEXIT_CRITICAL(&stateLock);
    Serial.printf("[VOICE] error=%d\n", static_cast<int>(fault));
}

bool press(bool chat, bool agent) {
    portENTER_CRITICAL(&stateLock);
    const bool accepted = state.press();
    if (accepted) { state.chatTurn = chat; agentTurn = agent; usbTurn = chat && agent && usbAsr(millis()); }
    portEXIT_CRITICAL(&stateLock);
    if (accepted && workerTask) xTaskNotifyGive(workerTask);
    return accepted;
}

bool reply(const uint8_t *mono, unsigned samples) {
    if (!clip || samples<2000 || samples>80000) return false;
    portENTER_CRITICAL(&stateLock);
    const bool available=!state.working && state.phase==Phase::Ready;
    if (available) state.working=true;
    portEXIT_CRITICAL(&stateLock);
    if (!available) return false;
    // 8 kHz unsigned mono to the codec's 16 kHz signed stereo stream.
    auto out=reinterpret_cast<int16_t*>(clip);
    for (unsigned i=0;i<samples;++i) {
        const int16_t v=(int(mono[i])-128)*256;
        for (unsigned j=0;j<4;++j) *out++=v;
    }
    portENTER_CRITICAL(&stateLock);
    state.bytes=samples*8;
    state.working=false;
    const bool queued=state.replay();
    portEXIT_CRITICAL(&stateLock);
    if (queued) xTaskNotifyGive(workerTask);
    return queued;
}

void release() {
    portENTER_CRITICAL(&stateLock);
    state.release();
    portEXIT_CRITICAL(&stateLock);
}

void cancel() {
    portENTER_CRITICAL(&stateLock);
    state.cancel();
    portEXIT_CRITICAL(&stateLock);
}

bool replay() {
    portENTER_CRITICAL(&stateLock);
    const bool accepted = state.replay();
    portEXIT_CRITICAL(&stateLock);
    if (accepted && workerTask) xTaskNotifyGive(workerTask);
    return accepted;
}

bool retry() {
    portENTER_CRITICAL(&stateLock);
    const bool recoverable = !state.working && state.phase == Phase::Error &&
        (state.fault == Fault::Read || state.fault == Fault::Write);
    if (recoverable) {
        state.bytes = 0;
        state.fault = Fault::None;
        state.ready();
    }
    portEXIT_CRITICAL(&stateLock);
    return recoverable;
}

static void record() {
    portENTER_CRITICAL(&stateLock);
    state.beginRecording();
    portEXIT_CRITICAL(&stateLock);
    // Remove old DMA samples accumulated while the microphone was idle.
    uint8_t discard[640];
    for (int i = 0; i < 64; ++i) {
        size_t received = 0;
        i2s_channel_read(audio.rxChan(), discard, sizeof(discard), &received, 0);
        if (!received) break;
    }
    Serial.println("[VOICE] recording");
    int timeouts = 0;
    while (true) {
        const State current = snapshot();
        if (!current.held || current.canceled || current.bytes == MaxBytes) break;
        const size_t wanted = min(size_t(640), size_t(MaxBytes - current.bytes));
        size_t received = 0;
        const esp_err_t result = i2s_channel_read(audio.rxChan(), clip + current.bytes, wanted, &received, 80);
        if ((result != ESP_OK && result != ESP_ERR_TIMEOUT) || received % 4) { fail(Fault::Read); return; }
        if (!received) {
            if (++timeouts >= 3) { fail(Fault::Read); return; }
            continue;
        }
        timeouts = 0;
        int peak = 0;
        const int16_t *samples = reinterpret_cast<const int16_t *>(clip + current.bytes);
        for (size_t i = 0; i < received / 2; ++i) peak = max(peak, abs(static_cast<int>(samples[i])));
        portENTER_CRITICAL(&stateLock);
        const bool valid = state.addBytes(received, static_cast<uint16_t>(peak));
        portEXIT_CRITICAL(&stateLock);
        if (!valid) { fail(Fault::Read); return; }
    }
}

static bool queueTone(Command tone) {
    portENTER_CRITICAL(&stateLock);
    const bool idle = state.queueTone(tone);
    portEXIT_CRITICAL(&stateLock);
    if (idle) xTaskNotifyGive(workerTask);
    return idle;
}

bool testSpeaker() { return queueTone(Command::TestTone); }
bool playReminder() { return queueTone(Command::Reminder); }

ReminderOutput reminderOutput() {
    portENTER_CRITICAL(&stateLock);
    const bool unavailable = state.phase == Phase::Unavailable || state.phase == Phase::Error;
    const bool muted = playbackVolume == 0;
    portEXIT_CRITICAL(&stateLock);
    if (unavailable) return ReminderOutput::Unavailable;
    return muted ? ReminderOutput::Muted : ReminderOutput::Available;
}

static int16_t toneSample(Command command, uint32_t frame) {
    const bool reminder = command == Command::Reminder;
    const uint32_t interval = reminder ? SampleRate / 3 : SampleRate;
    const uint32_t position = frame % interval;
    const uint32_t sustain = interval * 3 / 4;
    if (position >= sustain) return 0;
    constexpr int frequencies[] = {640, 800, 1000};
    const int frequency = reminder ? frequencies[frame / interval] : (frame < SampleRate ? 500 : 800);
    // Ramp over 5 ms at note boundaries to avoid an audible click.
    constexpr uint32_t ramp = SampleRate / 200;
    const uint32_t edge = min(position, sustain - position);
    const float gain = float(min(edge, ramp)) / ramp;
    const float angle = float(2 * PI) * frequency * (position % (SampleRate / frequency)) / SampleRate;
    return int16_t((reminder ? 10000 : 7000) * gain * sinf(angle));
}

static void play(Command command) {
    const bool tonePlayback = command == Command::TestTone || command == Command::Reminder;
    const State recorded = snapshot();
    if (recorded.canceled || (!tonePlayback && recorded.bytes < MinBytes)) return;
    uint8_t level = volume();
    if (!level) return;
    if (es8311_voice_volume_set(codec, level, nullptr) != ESP_OK ||
        es8311_voice_mute(codec, false) != ESP_OK) { fail(Fault::Write); return; }
    uint32_t total = recorded.bytes;
    if (command == Command::TestTone) total = BytesPerSecond * 2;
    if (command == Command::Reminder) total = (SampleRate / 3) * 3 * 4;
    Serial.printf("[VOICE] playback %lu ms\n", (unsigned long)(total * 1000 / BytesPerSecond));
    uint32_t offset = 0;
    int timeouts = 0;
    while (offset < total && !snapshot().canceled) {
        const uint8_t requested = volume();
        if (requested != level) {
            if (es8311_voice_volume_set(codec, requested, nullptr) != ESP_OK) { fail(Fault::Write); break; }
            level = requested;
        }
        size_t written = 0;
        const size_t amount = min(size_t(640), size_t(total - offset));
        int16_t tone[320];
        const void *samples = clip + offset;
        if (tonePlayback) {
            for (size_t i = 0; i < amount / 4; ++i) {
                const int16_t sample = toneSample(command, offset / 4 + i);
                tone[2 * i] = sample;
                tone[2 * i + 1] = sample;
            }
            samples = tone;
        }
        const esp_err_t result = i2s_channel_write(audio.txChan(), samples, amount, &written, 80);
        if ((result != ESP_OK && result != ESP_ERR_TIMEOUT) || written % 4) { fail(Fault::Write); break; }
        if (!written) {
            if (++timeouts >= 3) { fail(Fault::Write); break; }
            continue;
        }
        timeouts = 0;
        offset += written;
    }
    // A short zero tail lets the last queued DMA samples reach the codec.
    const uint8_t silence[640] = {};
    if (!snapshot().canceled && snapshot().phase != Phase::Error) {
        size_t remaining = sizeof(silence) * 12;
        timeouts = 0;
        while (remaining && !snapshot().canceled) {
            size_t written = 0;
            const esp_err_t result = i2s_channel_write(audio.txChan(), silence,
                min(remaining, sizeof(silence)), &written, 80);
            if ((result != ESP_OK && result != ESP_ERR_TIMEOUT) || written % 4) { fail(Fault::Write); break; }
            if (!written) {
                if (++timeouts >= 3) { fail(Fault::Write); break; }
                continue;
            }
            timeouts = 0;
            remaining -= written;
        }
    }
    if (es8311_voice_mute(codec, true) != ESP_OK) fail(Fault::Write);
    if (snapshot().canceled || snapshot().phase == Phase::Error) vTaskDelay(pdMS_TO_TICKS(100));
}

// Send only this press's selected 16 kHz microphone channel. A transcript
// comes back to the screen first, then follows the ordinary QV1 confirmation path.
static void usbRecognize(uint32_t bytes) {
    const unsigned key=esp_random()|1u;
    const int slot=voice_gateway::microphoneSlot(reinterpret_cast<const int16_t*>(clip),bytes/4);
    portENTER_CRITICAL(&stateLock);
    asrKey=key; asrDone=false; asrUsed=0; asrText[0]=0;
    strlcpy(state.chatText,"USB · 正在识别",sizeof(state.chatText));
    portEXIT_CRITICAL(&stateLock);
    const char *digits="0123456789abcdef";
    const unsigned total=bytes/2;
    bool sent=true;
    for(unsigned offset=0;offset<total && !snapshot().canceled;){
        char buf[804];
        int used=snprintf(buf,sizeof(buf),"@QV8|%08x|%u|",key,offset);
        unsigned end=std::min(total,offset+384);
        for(;offset<end;offset++){
            uint8_t v=clip[4*(offset/2)+2*slot+offset%2];
            buf[used++]=digits[v>>4];buf[used++]=digits[v&15];
        }
        buf[used++]='\n';
        if(Serial.write(reinterpret_cast<const uint8_t*>(buf),used)!=size_t(used)){sent=false;break;}
        vTaskDelay(1);
    }
    if(!snapshot().canceled) Serial.printf("@QV9|%08x|%u\n",key,total);
    const uint32_t started=millis();
    while(sent && !snapshot().canceled && millis()-started<20000){
        portENTER_CRITICAL(&stateLock);
        bool done=asrDone;
        portEXIT_CRITICAL(&stateLock);
        if(done) break;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    portENTER_CRITICAL(&stateLock);
    asrKey=0;
    state.chatText[0]=0;
    if(!state.canceled){
        if(!asrDone || !asrUsed || asrText[0]=='\x01'){
            state.speech=SpeechResult::GatewayUnavailable;
            strlcpy(state.chatText,!sent?"USB 发送失败，请重试":!asrDone?"电脑识别超时，请检查后台和网络":
                    !asrUsed?"没有听清，请再说一次":asrText+1,sizeof(state.chatText));
        }else{
            strlcpy(state.transcript,asrText,sizeof(state.transcript));
            state.speech=SpeechResult::Recognized;
        }
    }
    state.ready();
    portEXIT_CRITICAL(&stateLock);
}

static void cloudTurn(uint32_t bytes) {
    static int lastVolume;
    lastVolume = -1;
    voice_chat::Output output;
    qiye::VoiceTask task;
    qiye::Fact query=qiye::Fact::None;
    output.canceled = [] { return snapshot().canceled; };
    output.caption = [](const char *text) {
        portENTER_CRITICAL(&stateLock);
        // Keep long captions on a UTF-8 character boundary.
        size_t n = strnlen(text, sizeof(state.chatText));
        if (n == sizeof(state.chatText)) {
            --n;
            while (n && (uint8_t(text[n]) & 0xc0) == 0x80) --n;
        }
        memcpy(state.chatText, text, n);
        state.chatText[n] = '\0';
        portEXIT_CRITICAL(&stateLock);
    };
    output.heard = [&](const char *text) {
        if (agentTurn) {
            portENTER_CRITICAL(&stateLock);
            if (*text && strlen(text)<TranscriptCapacity) strcpy(state.transcript,text);
            portEXIT_CRITICAL(&stateLock);
            return true;
        }
        if (strlen(text) >= TranscriptCapacity) return false;
        task = qiye::parseVoiceTask(text);
        if (task.action != qiye::VoiceTaskAction::None) return true;
        query=qiye::parseVoiceFact(text);
        return query!=qiye::Fact::None;
    };
    output.play = [](const int16_t *mono, size_t frames) {
        int level = volume();
        if (level != lastVolume) {
            if (es8311_voice_volume_set(codec, level, nullptr) != ESP_OK ||
                es8311_voice_mute(codec, level == 0) != ESP_OK) return false;
            lastVolume = level;
        }
        portENTER_CRITICAL(&stateLock);
        state.phase = Phase::Playing;
        portEXIT_CRITICAL(&stateLock);
        int16_t stereo[320];
        while (frames && !snapshot().canceled) {
            const size_t count = std::min(frames, size_t(160));
            for (size_t i=0; i<count; ++i) stereo[2*i] = stereo[2*i+1] = mono[i];
            size_t written;
            if (i2s_channel_write(audio.txChan(), stereo, count*4, &written, 120) != ESP_OK ||
                written != count*4) return false;
            mono += count;
            frames -= count;
        }
        return true;
    };
    const auto result = voice_chat::converse(reinterpret_cast<const int16_t *>(clip), bytes/4, output);
    if (lastVolume >= 0) {
        // Flush the codec's DMA queue before muting the last syllable.
        int16_t silence[160] = {};
        for (int i=0; i<12 && !snapshot().canceled; ++i) {
            if (!output.play(silence, 160)) break;
        }
        es8311_voice_mute(codec, true);
    }
    portENTER_CRITICAL(&stateLock);
    if (!state.canceled) {
        state.speech = result;
        if (result == SpeechResult::Recognized) {
            state.fact = query;
            unreadTask = task;
            recognitionEpoch = 0;
        }
    }
    else state.chatText[0] = '\0';
    state.ready();
    portEXIT_CRITICAL(&stateLock);
}

static void worker(void *) {
    while (true) {
        // Keep the existing worker as the single owner of the Xiaozhi client.
        const auto wait=voice_chat::pollSession()?pdMS_TO_TICKS(40):portMAX_DELAY;
        if (!ulTaskNotifyTake(pdTRUE,wait)) continue;
        portENTER_CRITICAL(&stateLock);
        const Command command = state.takeCommand();
        portEXIT_CRITICAL(&stateLock);
        if (command == Command::None) continue;
        if (command == Command::Record) {
            record();
            if (snapshot().phase == Phase::Error) {
                portENTER_CRITICAL(&stateLock);
                state.working = false;
                portEXIT_CRITICAL(&stateLock);
                continue;
            }
            char host[sizeof(gateway)];
            portENTER_CRITICAL(&stateLock);
            memcpy(host, gateway, sizeof(host));
            const bool chat = state.chatTurn;
            const bool hasClip = state.finishRecording(chat || host[0] != '\0');
            portEXIT_CRITICAL(&stateLock);
            if (!hasClip) continue;
            if (chat) {
                if(usbTurn) usbRecognize(snapshot().bytes);
                else cloudTurn(snapshot().bytes);
                continue;
            }
            if (host[0]) {
                const State captured = snapshot();
                char transcript[TranscriptCapacity] = {};
                uint64_t gatewayEpoch = 0;
                const auto recognized = captured.canceled ? SpeechResult::None :
                    voice_gateway::transcribe(host, clip, captured.bytes, transcript, gatewayEpoch);
                const auto task = !agentTurn && recognized == SpeechResult::Recognized ?
                    qiye::parseVoiceTask(transcript) : qiye::VoiceTask{};
                const auto query = !agentTurn && recognized == SpeechResult::Recognized &&
                    task.action == qiye::VoiceTaskAction::None ? qiye::parseVoiceFact(transcript) : qiye::Fact::None;
                portENTER_CRITICAL(&stateLock);
                if (!state.canceled) {
                    state.speech = recognized;
                    state.fact = query;
                    memcpy(state.transcript, transcript, sizeof(transcript));
                    if (task.action != qiye::VoiceTaskAction::None) {
                        unreadTask = task;
                        recognitionEpoch = gatewayEpoch;
                    }
                }
                state.ready();
                portEXIT_CRITICAL(&stateLock);
                continue;
            }
        }
        play(command);
        if (command == Command::TestTone) {
            const State result = snapshot();
            Serial.println(result.phase == Phase::Error || result.canceled ? "[TEST] interrupted" : "[TEST] tone sent");
        }
        portENTER_CRITICAL(&stateLock);
        if (state.phase != Phase::Error) state.ready();
        state.working = false;
        portEXIT_CRITICAL(&stateLock);
    }
}

bool begin() {
    // Wire is already initialized for the display/touch I2C bus (SDA8/SCL7).
    clip = static_cast<uint8_t *>(heap_caps_malloc(MaxBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!clip) { fail(Fault::Memory); return false; }
    audio.setPins(13, 15, 16, 14, 44);
    if (!audio.begin(I2S_MODE_STD, SampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        heap_caps_free(clip); clip = nullptr;
        fail(Fault::I2S); return false;
    }
    codec = es8311_create(I2C_NUM_0, ES8311_ADDRESS_0);
    const es8311_clock_config_t clocks = {false, false, true, int(SampleRate * 256), int(SampleRate)};
    if (!codec || es8311_init(codec, &clocks, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK ||
        es8311_microphone_config(codec, false) != ESP_OK || es8311_voice_volume_set(codec, 50, nullptr) != ESP_OK ||
        es8311_voice_mute(codec, true) != ESP_OK) {
        audio.end(); heap_caps_free(clip); clip = nullptr;
        if (codec) { es8311_delete(codec); codec = nullptr; }
        fail(Fault::Codec); return false;
    }
    state.ready();
    // Opus decoding needs a larger stack than local PCM playback.
    if (xTaskCreate(worker, "qiye-audio", 40 * 1024, nullptr, 2, &workerTask) != pdPASS) {
        audio.end(); es8311_delete(codec); codec = nullptr;
        heap_caps_free(clip); clip = nullptr;
        fail(Fault::Worker); return false;
    }
    Serial.println("[VOICE] ready: 16000Hz 16bit stereo, max 10s, PSRAM");
    return true;
}
}
