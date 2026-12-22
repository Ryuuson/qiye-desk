#include <Arduino.h>
#include <atomic>
#include <WiFi.h>
#include <ArduinoJson.h>
#include <ArduinoWebsockets.h>
#include <EspressifOpus.h>
#include <Xiaozhi.h>
#include "BoardClock.h"
#include "VoiceChat.h"
#include "VoiceGateway.h"

namespace voice_chat {
using namespace xiaozhi;
using voice_audio::SampleRate;

// Xiaozhi Client owns its protocol state. Keep it on the audio worker, including
// idle polling. No retained callback may reference a finished turn's PCM buffer.
static ArduinoWebSocketTransport transport;
static xiaozhi::Client client(transport);
static Callbacks *active;
static uint32_t lastTurn;
static bool draining, abortSent;
static std::atomic<bool> closeRequested{false};

void requestClose() { closeRequested=true; }

static Callbacks sessionCallbacks() {
    Callbacks cb;
    cb.on_error=[](ErrorCode code,const std::string &msg) {
        if (active) active->on_error(code,msg);
        else closeRequested=true;
    };
    cb.on_event=[](const Event &event) {
        if (active) active->on_event(event);
    };
    cb.on_audio=[](const AudioFrame &frame) {
        if (active) active->on_audio(frame);
    };
    cb.on_state_changed=[](State from,State to) {
        if (from==State::Speaking && to==State::Idle) draining=false;
        if (active) active->on_state_changed(from,to);
    };
    return cb;
}

bool pollSession() {
    const bool close=closeRequested.exchange(false);
    if (!client.ready()) return false;
    if (close || WiFi.status()!=WL_CONNECTED || millis()-lastTurn>=60000) {
        client.end();
        return false;
    }
    client.loop();
    if (closeRequested.exchange(false)) {
        client.end();
        return false;
    }
    // The PC answers after STT. Stop Xiaozhi's own reply outside its callback.
    if (draining && !abortSent && client.state()==State::Speaking) {
        abortSent=true;
        if (!client.abortSpeaking()) client.closeSession();
    }
    return true;
}

struct Turn {
    Callbacks events;
    bool keep=false;
    ~Turn() {
        active=nullptr;
        if (!keep) client.end();
        lastTurn=millis();
    }
};

struct Codec {
    void *encoder = nullptr;
    void *decoder = nullptr;
    ~Codec() {
        if (encoder) esp_opus_enc_close(encoder);
        if (decoder) esp_opus_dec_close(decoder);
    }
};

SpeechResult converse(const int16_t *stereo, size_t frames, const Output &out) {
    const uint32_t started=millis();
    const int slot=voice_gateway::microphoneSlot(stereo,frames);
    int64_t sum=0, energy=0;
    for (size_t i=0;i<frames;i++) {
        const int32_t v=stereo[i*2+slot];
        sum+=v;
        energy+=v*v;
    }
    const double mean=double(sum)/frames;
    Serial.printf("[CHAT] start ms=%u slot=%d rms=%.0f\n",unsigned(frames/16),slot,
                  sqrt(double(energy)/frames-mean*mean));
    auto error = [&](const char *reason) {
        Serial.printf("[CHAT] failed after=%lu ms\n",(unsigned long)(millis()-started));
        out.caption(reason);
        return SpeechResult::ChatError;
    };
    if (WiFi.status() != WL_CONNECTED) return error("请在设置中连接无线网络");
    if (!board_clock::validEpoch(time(nullptr))) return error("请先同步日期与时间");
    ClientConfig config;
    pollSession();
    if (client.ready() && (draining || client.state()!=State::Idle))
        client.closeSession(); // No stop acknowledgement yet. Isolate the next recording.
    draining=abortSent=false;
    if (!client.ready()) {
        ProvisioningResult provision;
        std::string why;
        OfficialServiceOptions board;
        board.board_type = "waveshare-esp32-s3-touch-lcd-3.5b";
        board.board_name = "Qiye";
        out.caption("正在连接小智");
        bool configured = ArduinoOfficialService::configure(config, provision, why, board);
        if (out.canceled()) return SpeechResult::None;
        if (!provision.activation.code.empty()) {
            String message = "xiaozhi.me 添加设备：";
            message += provision.activation.code.c_str();
            out.caption(message.c_str());
            return SpeechResult::Activation;
        }
        if (!configured || config.websocket_url.rfind("wss://", 0) != 0)
            return error("小智连接失败，请检查网络或更新电脑后台");
        config.enable_mcp = config.enable_server_aec = config.enable_voice_barge_in = false;
        transport.setCACertificate(ArduinoOfficialService::rootCACertificate());
    }

    Codec codec;
    esp_opus_enc_config_t enc = ESP_OPUS_ENC_CONFIG_DEFAULT();
    enc.sample_rate = SampleRate;
    enc.channel = 1;
    enc.bitrate = 24000;
    enc.frame_duration = ESP_OPUS_ENC_FRAME_DURATION_60_MS;
    enc.enable_vbr = true;
    int inputBytes, packetBytes;
    if (esp_opus_enc_open(&enc, sizeof(enc), &codec.encoder) != ESP_AUDIO_ERR_OK ||
        esp_opus_enc_get_frame_size(codec.encoder, &inputBytes, &packetBytes) != ESP_AUDIO_ERR_OK ||
        inputBytes != 1920 || packetBytes <= 0) return error("语音编码启动失败");
    esp_opus_dec_cfg_t dec = ESP_OPUS_DEC_CONFIG_DEFAULT();
    dec.sample_rate = SampleRate;  // Opus can decode directly to the board's 16 kHz rate.
    dec.channel = 1;
    if (esp_opus_dec_open(&dec, sizeof(dec), &codec.decoder) != ESP_AUDIO_ERR_OK)
        return error("语音播放启动失败");

    int16_t pcm[1920];  // 120 ms maximum decoded Opus packet
    std::vector<uint8_t> packet(packetBytes);
    bool done=false,localTask=false,played=false,heard=false,alert=false,speaking=false;
    unsigned packets=0, audioPackets=0, encodedBytes=0;
    const char *failure=nullptr;
    uint32_t lastActivity=millis();
    Turn turn;
    auto &events=turn.events;
    events.on_error = [&](ErrorCode code, const std::string &) {
        Serial.printf("[CHAT] %s\n", errorName(code));
        if (failure || done) return;
        if (code==ErrorCode::HandshakeTimeout) failure="小智握手超时，请检查网络";
        else if (code==ErrorCode::InvalidAudioFrame) failure="回复音频格式异常";
        else if (code==ErrorCode::InvalidMessage || code==ErrorCode::InvalidJson)
            failure="语音服务消息格式异常";
        else failure="语音连接中断，请重试";
    };
    events.on_event = [&](const Event &event) {
        Serial.printf("[CHAT] event=%d elapsed=%lu\n",int(event.type),(unsigned long)(millis()-started));
        if (event.type == EventType::Stt && !localTask && !out.canceled()) {
            lastActivity=millis();
            heard=!event.text.empty();
            if (heard) out.caption("已识别，正在生成回答");
            localTask = out.heard(event.text.c_str());
        }
        if (event.type == EventType::TtsSentence && !localTask) {
            lastActivity=millis();
            out.caption(event.text.c_str());
        }
        if (event.type == EventType::Alert) {
            out.caption(event.text.c_str());
            alert=true;
        }
    };
    events.on_audio = [&](const AudioFrame &frame) {
        if (localTask || out.canceled() || failure || alert) return;
        if (++audioPackets==1) Serial.printf("[CHAT] rx rate=%u duration=%u bytes=%u\n",
            unsigned(frame.format.sample_rate),unsigned(frame.format.frame_duration_ms),unsigned(frame.opus.size()));
        esp_audio_dec_in_raw_t raw{};
        raw.buffer = const_cast<uint8_t *>(frame.opus.data());
        raw.len = frame.opus.size();
        esp_audio_dec_out_frame_t samples{};
        samples.buffer = reinterpret_cast<uint8_t *>(pcm);
        samples.len = sizeof(pcm);
        esp_audio_dec_info_t info{};
        const auto result=esp_opus_dec_decode(codec.decoder,&raw,&samples,&info);
        if (result!=ESP_AUDIO_ERR_OK) {
            Serial.printf("[CHAT] decode error=%d\n",int(result));
            failure="语音解码失败";
        } else if (samples.decoded_size>0) {
            if (!out.play(pcm,samples.decoded_size/sizeof(int16_t))) failure="扬声器播放失败";
            else played=true;
        }
        lastActivity = millis();
    };
    events.on_state_changed = [&](State from, State to) {
        Serial.printf("[CHAT] %s -> %s elapsed=%lu\n",stateName(from),stateName(to),
                      (unsigned long)(millis()-started));
        if (to==State::Listening) out.caption("正在发送录音");
        if (to==State::Speaking) {
            speaking=true;
            lastActivity=millis();
            out.caption("正在接收语音");
        }
        if (from == State::Speaking && to == State::Idle) done = true;
    };
    active=&events;
    Serial.printf("[CHAT] reuse config=%d socket=%d\n",client.ready(),client.sessionReady());
    if ((!client.ready() && !client.begin(std::move(config),sessionCallbacks())) ||
        !client.startListening(ListeningMode::ManualStop))
        return error("语音服务连接失败");
    size_t sent = 0;
    bool stopped = false;
    lastActivity=millis();
    uint32_t nextSend=lastActivity;
    while (!done && !failure && !alert && !out.canceled() && !localTask && millis() - lastActivity < 30000) {
        client.loop();
        if (!stopped && !localTask && client.state()==State::Listening && !failure && !alert &&
            !out.canceled() && int32_t(millis()-nextSend)>=0) {
            size_t count = std::min(frames - sent, size_t(960));
            std::fill_n(pcm, 960, 0);
            for (size_t i = 0; i < count; ++i) pcm[i] = stereo[(sent+i)*2+slot];
            esp_audio_enc_in_frame_t in{reinterpret_cast<uint8_t *>(pcm), uint32_t(inputBytes)};
            esp_audio_enc_out_frame_t wire{packet.data(), uint32_t(packet.size())};
            if (esp_opus_enc_process(codec.encoder, &in, &wire) != ESP_AUDIO_ERR_OK || !wire.encoded_bytes ||
                !client.sendAudio(packet.data(), wire.encoded_bytes))
                return error("语音发送失败，请重试");
            ++packets;
            encodedBytes+=wire.encoded_bytes;
            // Send at the negotiated 60 ms cadence while polling for server events.
            nextSend=millis()+60;
            sent += count;
            lastActivity = millis();
            if (sent == frames) {
                if (!client.stopListening()) return error("语音发送失败，请重试");
                stopped = true;
                Serial.printf("[CHAT] sent packets=%u bytes=%u\n",packets,encodedBytes);
                if (!heard && !speaking) out.caption("等待语音识别");
            }
        }
        if (stopped && !client.sessionReady() && !done) break;
        delay(1);
    }
    Serial.printf("[CHAT] end sent=%u stt=%d tts=%d rx=%u played=%d done=%d connected=%d\n",
                  packets,heard,speaking,audioPackets,played,done,client.sessionReady());
    if (out.canceled()) return SpeechResult::None;
    if (localTask) {
        draining=!done;
        turn.keep=!failure && !alert;
        return SpeechResult::Recognized;
    }
    if (alert) return SpeechResult::ChatError;
    if (failure) return error(failure);
    if (!client.sessionReady() && !done) return error("语音连接已断开");
    if (!played && speaking) return error("未收到可播放的音频");
    if (!played && !heard) return error("识别超时，请试一下本地回放");
    if (!played) return error("已识别，等待回答超时");
    if (!done) return error("播放中断，未收到结束信号");
    turn.keep=true;
    return SpeechResult::ChatReply;
}
}
