#pragma once
// Included inside desk_home. Only the LVGL thread consumes USB plans.
static lv_obj_t *agentTitle, *agentMessage, *agentMic, *agentConfirm, *agentCancel;
static bool agentListening, agentIdle;
static void agentShow(const char *status, const char *message) {
    agentIdle=false;
    updateLabel(agentTitle,status);
    updateLabel(agentMessage,message);
    lv_obj_scroll_to_y(lv_obj_get_parent(agentMessage),0,LV_ANIM_OFF);
    hideWhen(agentConfirm,!voice_bridge::count);
    hideWhen(agentCancel,!voice_bridge::count && !voice_bridge::waiting);
    hideWhen(agentMic,voice_bridge::count || voice_bridge::waiting);
}
static void agentDismiss(lv_event_t *) {
    voice_audio::cancel();
    voice_bridge::reset();
    agentListening=false;
    agentShow("已取消","没有执行操作。");
}
static void agentApply(lv_event_t *) {
    namespace v=voice_bridge;
    if (!v::count || reminderOverlay) return;
    voice_audio::cancel();
    advance();
    unsigned done=0;
    const char *error=nullptr;
    for (;done<v::count;++done) {
        const auto &cmd=v::steps[done];
        const time_t now=time(nullptr);
        const char *result=cmd.apply(tasks,timer,board_clock::validEpoch(now)?now:0,millis(),saveTasks);
        if (strcmp(result,"ok")) {
            error=!strcmp(result,"active")?"已有专注，请先结束上一轮":
                  !strcmp(result,"full")?"任务已满，请清理后再试":
                  !strcmp(result,"time")?"请检查提醒时间和设备时间":
                  !strcmp(result,"storage")?"保存失败，请重试":"请检查当前专注状态";
            break;
        }
        if (cmd.op=='F') { timerTaskId=0; gapLeft=0; }
    }
    char message[220];
    snprintf(message,sizeof(message),"已完成 %u 项操作。\n%s",done,error?error:
        timer.active()?"可在桌面查看专注时间。":"可在任务列表查看提醒。");
    v::reset(esp_random()|1u);
    agentShow(error?"执行中止":"已执行",message);
    Serial.printf("@QV6|%08x|%u|%u\n",v::id,done,error?1:0);
}
static void agentHold(lv_event_t *event) {
    namespace v=voice_bridge;
    if (lv_event_get_code(event)==LV_EVENT_PRESSED) {
        if (agentListening || v::waiting || v::count) return;
        if (!v::online(millis())) { agentShow("等待电脑","请连接 USB 数据线并启动语音后台。"); return; }
        if (voice_audio::snapshot().phase==voice_audio::Phase::Playing) {
            voice_audio::cancel(); v::reset(); agentShow("已停止","按住说话可继续。"); return;
        }
        if (WiFi.status()!=WL_CONNECTED) { agentShow("等待网络","请先在设置中连接无线网络。"); return; }
        voice_audio::retry();
        if (voice_audio::press(cloudVoice || !voice_audio::gatewayConfigured(),true)) {
            v::reset();
            agentListening=true;
            agentShow("正在听","松开发送，最长 10 秒。");
        }
    } else if (agentListening) {
        if (lv_event_get_code(event)==LV_EVENT_PRESS_LOST) agentDismiss(nullptr);
        else { voice_audio::release(); updateLabel(agentTitle,"正在识别"); }
    }
}
static void updateAgent() {
    namespace v=voice_bridge;
    if (agentListening) {
        const auto state=voice_audio::snapshot();
        using voice_audio::Phase;
        if (state.working || state.phase==Phase::Recording || state.phase==Phase::Recognizing) return;
        agentListening=false;
        if (state.canceled || state.speech!=voice_audio::SpeechResult::Recognized || !state.transcript[0]) {
            agentShow("未收到文字",state.chatText[0]?state.chatText:"请再说一次，或检查语音服务。");
            return;
        }
        v::reset(esp_random()|1u);
        v::waiting=true; v::since=millis();
        char hex[voice_audio::TranscriptCapacity*2]={};
        for (size_t i=0;state.transcript[i];++i) snprintf(hex+2*i,3,"%02x",uint8_t(state.transcript[i]));
        Serial.printf("@QV1|%08x|%s\n",v::id,hex);
        agentShow("正在处理",state.transcript);
    }
    if (v::received) {
        v::received=false;
        agentShow(v::count?"请确认计划":"栖页回答",v::packet);
    }
    if (v::waiting && (!v::online(millis()) || millis()-v::since>45000)) {
        v::reset(); agentShow("没有收到回答","请检查电脑连接后重试，未执行操作。");
    }
    if (v::readyAudio && !voice_audio::snapshot().working) {
        voice_audio::reply(v::audio,v::readyAudio);
        v::readyAudio=0;
    }
    if (agentIdle) updateLabel(agentTitle,v::online(millis())?"电脑已连接":"等待电脑");
}
static void agentPage() {
    text(body,"智能助手",20,17,160);
    button("普通对话",224,6,126,44,[](lv_event_t*){page=Assistant; render();});
    button("桌面",360,6,104,44,navigate,Home);
    agentTitle=text(body,"语音助手",22,62,430);
    colorText(agentTitle,signal);
    auto box=panel(body,16,92,448,146,paper,15);
    lv_obj_add_flag(box,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(box,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(box,LV_DIR_VER);
    agentMessage=text(box,"",12,9,420);
    agentMic=button("按住说话",16,252,448,54,agentHold,0,true);
    lv_obj_remove_event_cb(agentMic,agentHold);
    for (auto code:{LV_EVENT_PRESSED,LV_EVENT_RELEASED,LV_EVENT_PRESS_LOST})
        lv_obj_add_event_cb(agentMic,agentHold,code,nullptr);
    agentCancel=button("取消",16,252,148,54,agentDismiss);
    agentConfirm=button("确认执行",176,252,288,54,agentApply,0,true);
    agentShow("语音助手","试着说十分钟后提醒我交报告，再开始二十五分钟专注。\n识别文字发给模型，操作由你确认。");
    agentIdle=true;
}
