#pragma once
// Included inside desk_home. Only the LVGL thread consumes USB plans.
static lv_obj_t *agentTitle, *agentMessage, *agentMic, *agentMicIcon, *agentConfirm, *agentCancel;
static lv_obj_t *agentFacts, *agentTasks, *agentBox, *agentShadow, *agentLevels[2][5];
static bool agentListening, agentIdle, agentConnected, agentWifi;
static unsigned agentContext, displayedPlan;
// Kept so a saved answer survives a trip to the notes or the task editor.
static unsigned agentAnswerTurn = 0;
static bool keepAnswer = false;
static char agentQuestion[voice_audio::TranscriptCapacity] = {};
static String noteAnswerText;
static void syncAgentPet(uint32_t now) {
    using Phase = voice_audio::Phase;
    syncTimerPet(now);
    const auto audio = voice_audio::snapshot();
    if (!audio.canceled && agentListening && audio.phase == Phase::Recording && audio.held)
        pet_player::hold(pet_player::Voice, pet_player::Listening, now, 0);
    else if (!audio.canceled && ((agentListening && (audio.working || audio.phase == Phase::Recording ||
                                                     audio.phase == Phase::Recognizing)) || voice_bridge::waiting))
        pet_player::hold(pet_player::Voice, pet_player::Thinking, now, 0);
    else if (!audio.canceled && audio.phase == Phase::Playing && !audio.reminderPlaying)
        pet_player::hold(pet_player::Voice, pet_player::Speaking, now, 0);
    else
        pet_player::clearLayer(pet_player::Voice, now);
}
static void agentClear(const char *reason) {
    namespace v=voice_bridge;
    const unsigned key=v::id ? v::id : agentContext;
    v::reset();
    displayedPlan=agentContext=0;
    agentListening=false;
    agentAnswerTurn=0;
    noteAnswerText="";
    voice_chat::requestClose();
    if (!voice_audio::snapshot().reminderPlaying) voice_audio::cancel();
    if (key) Serial.printf("@QV7|%08x|%s\n",key,reason);
}
static lv_obj_t *agentRows, *agentSeconds, *agentAgain, *agentView, *agentSound;
static bool agentMuted, agentViewFocus, agentPrompt, agentHoldPending;
static lv_obj_t *agentStop, *agentDots[3];
static void stopAnswer(lv_event_t *) {
    const auto audio=voice_audio::snapshot();
    if (audio.phase!=voice_audio::Phase::Playing || audio.reminderPlaying) return;
    voice_audio::cancel();
    hideWhen(agentStop,true);
    syncAgentPet(millis());
}
static void agentActivity(uint32_t now, bool thinking, bool speaking) {
    hideWhen(agentStop,!speaking);
    for (unsigned i=0;i<3;++i) {
        auto dot=agentDots[i];
        hideWhen(dot,!thinking && !speaking);
        if (!thinking && !speaking) continue;
        const unsigned beat=(now/(thinking?180:95)+3-i)%3;
        const int height=speaking?(beat==0?19:beat==1?12:6):6;
        lv_obj_set_height(dot,height);
        lv_obj_set_y(dot,78-height/2-(thinking && beat==0?5:0));
        lv_obj_set_style_bg_opa(dot,beat==0?LV_OPA_COVER:LV_OPA_50,0);
    }
}
static void showLevels(bool visible) {
    for(auto &side:agentLevels) for(auto bar:side) hideWhen(bar,!visible);
}
static void agentShow(const char *status, const char *message, bool centered=false, bool prompt=false) {
    namespace v=voice_bridge;
    agentIdle=false;
    agentHoldPending=false;
    agentPrompt=prompt;
    agentActivity(millis(),v::waiting,false);
    lv_obj_set_x(agentCancel,19);
    showLevels(agentListening);
    const bool pending=v::count || v::waiting;
    const bool offline=!agentConnected || !agentWifi;
    lv_obj_clean(agentRows);
    for(auto obj:{agentRows,agentSeconds,agentAgain,agentView}) hideWhen(obj,true);
    hideWhen(pagePet,v::count);
    hideWhen(agentShadow,v::count);
    const int petX=centered?192:22, petY=centered?56:96;
    lv_obj_set_pos(pagePet,petX,petY);
    lv_obj_set_pos(agentShadow,petX+16,petY+94);
    // Center a short answer beside the character. Long answers keep the full scroll area.
    lv_point_t size{};
    if (!centered && !v::count)
        lv_text_get_size(&size,message,&qiye_label,0,7,314,LV_TEXT_FLAG_NONE);
    const int top=centered?166:std::max(62,148-(31+int(size.y))/2);
    lv_obj_set_pos(agentTitle,centered?20:139,top);
    lv_obj_set_style_text_font(agentTitle,centered?&qiye_label:&qiye_ui,0);
    lv_obj_set_width(agentTitle,centered?440:320);
    lv_obj_set_style_text_align(agentTitle,centered?LV_TEXT_ALIGN_CENTER:LV_TEXT_ALIGN_LEFT,0);
    colorText(agentTitle,centered?ink:signal);
    hideWhen(agentBox,v::count);
    lv_obj_set_pos(agentBox,centered?16:139,centered?199:top+31);
    lv_obj_set_size(agentBox,centered?448:322,centered?43:207-top);
    lv_obj_set_width(agentMessage,centered?448:314);
    lv_obj_set_style_text_font(agentMessage,centered?&qiye_ui:&qiye_label,0);
    lv_obj_set_style_text_line_space(agentMessage,centered?1:7,0);
    lv_obj_set_style_text_align(agentMessage,centered?LV_TEXT_ALIGN_CENTER:LV_TEXT_ALIGN_LEFT,0);
    colorText(agentMessage,centered?muted:ink);
    updateLabel(agentTitle,status);
    updateLabel(agentMessage,message);
    lv_obj_scroll_to_y(agentBox,0,LV_ANIM_OFF);
    hideWhen(agentConfirm,!v::count);
    hideWhen(agentCancel,agentListening || (!pending && !agentContext));
    hideWhen(agentFacts,pending || agentContext || agentListening);
    hideWhen(agentMic,offline);
    lv_obj_set_width(agentCancel,v::count?102:148);
    lv_obj_set_x(agentConfirm,321);
    lv_obj_set_width(agentConfirm,140);
    hideWhen(agentTasks,pending || !offline);
    updateLabel(lv_obj_get_child(agentCancel,0),pending?"取消":"结束对话");
    updateLabel(lv_obj_get_child(agentMic,0),agentListening?"松开发送":v::count?"按住修改":v::waiting?"按住重说":"按住说话");
    lv_obj_set_pos(agentMic,agentListening?19:v::count?129:179,249);
    lv_obj_set_width(agentMic,agentListening?442:v::count?184:282);
    const bool orange=agentListening || prompt;
    lv_obj_clean(agentMicIcon);
    dockIcon(agentMicIcon,3,orange?0xffffff:saved.dark?signal:0xff9158);
    lv_obj_set_style_bg_color(agentMic,lv_color_hex(orange?0xd84f14:accent),0);
    colorText(lv_obj_get_child(agentMic,0),orange?0xffffff:onAccent);
    syncAgentPet(millis());
}
// Render the same typed operations that will be applied on confirmation.
static void agentList(unsigned done=0, const char *error=nullptr) {
    namespace v=voice_bridge;
    const bool preview=!done && !error;
    hideWhen(pagePet,true);
    hideWhen(agentShadow,true);
    hideWhen(agentBox,true);
    hideWhen(agentRows,false);
    hideWhen(agentSeconds,!preview);
    lv_obj_set_pos(agentTitle,22,60);
    lv_obj_set_width(agentTitle,350);
    char caption[64];
    if (preview) snprintf(caption,sizeof(caption),"请确认 %u 项操作",v::count);
    else snprintf(caption,sizeof(caption),"已完成 %u / %u 项操作",done,v::count);
    updateLabel(agentTitle,caption);
    if (!preview) {
        hideWhen(agentMic,true);
        hideWhen(agentConfirm,true);
        hideWhen(agentCancel,true);
        hideWhen(agentAgain,false);
        hideWhen(agentView,false);
        agentViewFocus=done && v::steps[done-1].op!='A';
        updateLabel(lv_obj_get_child(agentView,0),agentViewFocus?"查看专注":"查看任务");
    }
    int y=0;
    for(unsigned i=0;i<v::count;++i) {
        const auto &cmd=v::steps[i];
        const bool task=cmd.op=='A', failed=!preview && i>=done;
        const char *title=task?cmd.title:cmd.op=='F'?(preview?"开始专注":failed?"未开始":"正在专注"):cmd.op=='P'?"暂停专注":"继续专注";
        const char *glyph=task?(cmd.due?LV_SYMBOL_BELL:LV_SYMBOL_LIST):cmd.op=='P'?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY;
        char detail[96]={};
        if (failed) snprintf(detail,sizeof(detail),"%s",i==done?error:"未执行");
        else if (cmd.due) {
            char at[36];
            const auto today=localDay(time(nullptr));
            formatReminder(cmd.due,at,sizeof(at),localDay(cmd.due)==today?"今天 %H:%M":"%Y/%m/%d %H:%M");
            snprintf(detail,sizeof(detail),"%s 提醒 · 预计 %u 分钟",at,cmd.minutes);
        } else if (cmd.minutes) snprintf(detail,sizeof(detail),task?"预计 %u 分钟":"%u 分钟",cmd.minutes);
        else if (!preview) snprintf(detail,sizeof(detail),"%s",cmd.op=='P'?"已暂停":"已继续");
        if(i) panel(agentRows,0,y,432,1,line,0);
        auto badge=panel(agentRows,0,y+10,41,41,saved.dark?surface:failed?0xf6dddd:preview?0xffeadd:0xdcefe5,13);
        symbol(badge,preview?glyph:failed?LV_SYMBOL_CLOSE:LV_SYMBOL_OK,preview||failed?signal:saved.dark?ink:0x276347);
        auto meta=text(agentRows,detail,0,0,LV_SIZE_CONTENT);
        colorText(meta,failed?signal:muted);
        auto name=text(agentRows,title,53,0,LV_SIZE_CONTENT,&qiye_label);
        const int w=lv_text_get_width(detail,strlen(detail),&qiye_ui,0);
        if(lv_text_get_width(title,strlen(title),&qiye_label,0)+w<=367) {
            lv_obj_set_pos(name,53,y+17);
            lv_obj_set_pos(meta,432-w,y+20);
            y+=61;
        } else {
            lv_obj_set_pos(name,53,y+6);
            lv_obj_set_width(name,378);
            lv_point_t bounds{};
            lv_text_get_size(&bounds,title,&qiye_label,0,0,378,LV_TEXT_FLAG_NONE);
            y+=bounds.y+10;
            lv_obj_set_pos(meta,53,y);
            y+=30;
        }
    }
    // Keep query results when one utterance also requested an action.
    if(preview && strncmp(v::packet,"1. ",3)) {
        char *end=strstr(v::packet,"\n1. ");
        if(end) {
            *end=0;
            text(agentRows,v::packet,0,y+6,430);
            *end='\n';
        }
    }
    lv_obj_scroll_to_y(agentRows,0,LV_ANIM_OFF);
}
static void agentDismiss(lv_event_t *) {
    const bool pending=voice_bridge::count || voice_bridge::waiting || agentPrompt || agentListening;
    agentClear("cancel");
    agentShow(pending?"已取消":"对话已结束",pending?"没有执行操作。":"可以开始新的对话。");
}
static bool agentNetworkReady() {
    return WiFi.status()==WL_CONNECTED || (!voice_audio::gatewayConfigured() && voice_audio::usbAsr(millis()));
}
static bool agentExpired(uint32_t now) {
    namespace v=voice_bridge;
    const bool disconnected=v::interrupted || !v::online(now) || !agentNetworkReady();
    const bool expired=(v::waiting && now-v::since>=v::ReplyMs) ||
                       (v::count && !v::received && (displayedPlan!=v::id || now-v::since>=v::ConfirmMs));
    if (!disconnected && !expired) return false;
    const bool plan=v::count;
    agentClear(disconnected?"disconnect":"timeout");
    agentConnected=v::online(now);
    agentWifi=agentNetworkReady();
    agentShow(disconnected?"连接已断开":plan?"计划已过期":"等待回答超时","没有执行操作，请重新说一次。");
    return true;
}
static void agentApply(lv_event_t *) {
    namespace v=voice_bridge;
    if (!v::count || v::received || reminderOverlay || agentExpired(millis())) return;
    const unsigned plan=displayedPlan;
    displayedPlan=agentContext=0;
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
        if (cmd.op=='F') timerTaskId=0;
    }
    char message[220];
    snprintf(message,sizeof(message),"已完成 %u / %u 项操作。\n%s",done,v::count,error?error:
        timer.active()?"可在桌面查看专注时间。":"可在任务列表查看提醒。");
    const unsigned audio=esp_random()|1u;
    agentShow(error?"执行中止":"已执行",message);
    agentList(done,error);
    v::reset(audio==plan ? audio^2u : audio);
    Serial.printf("@QV6|%08x|%u|%u|%08x\n",plan,done,error?1:0,v::id);
}
static void agentBeginRecording() {
    voice_audio::retry();
    if (voice_audio::press(!voice_audio::gatewayConfigured(),true)) {
        voice_bridge::reset();
        agentListening=true;
        keepAnswer=false;
        agentAnswerTurn=0;
        noteAnswerText="";
        agentShow("我在听","松开发送，最长 10 秒。",true);
    } else agentShow("暂时无法录音","请稍后重试，或到设置检查音频。");
}
static void agentHold(lv_event_t *event) {
    namespace v=voice_bridge;
    if (lv_event_get_code(event)==LV_EVENT_PRESSED) {
        if (agentListening || agentHoldPending || v::received || reminderOverlay) return;
        if (!v::online(millis())) { agentShow("等待电脑","请连接 USB 数据线并启动语音后台。"); return; }
        const auto audio=voice_audio::snapshot();
        if (!agentNetworkReady()) { agentShow("等待网络","请先在设置中连接无线网络。"); return; }
        if (audio.reminderPlaying || (v::count && agentExpired(millis()))) return;
        // The prior preview cannot be applied once revision recording starts.
        if (v::count) {
            displayedPlan=0;
            v::reset();
            hideWhen(agentConfirm,true);
            hideWhen(agentSeconds,true);
        }
        // Retire an unanswered turn before recording. An already delivered reply
        // keeps its topic or clarification when only its playback is interrupted.
        if (v::waiting) agentClear("cancel");
        if (audio.phase==voice_audio::Phase::Playing) {
            voice_audio::cancel();
            v::readyAudio=0;
            agentHoldPending=true;
            updateLabel(lv_obj_get_child(agentMic,0),"请按住");
        } else agentBeginRecording();
    } else if (agentHoldPending) {
        agentHoldPending=false;
        updateLabel(lv_obj_get_child(agentMic,0),agentPrompt?"按住补充":"按住说话");
    } else if (agentListening) {
        if (lv_event_get_code(event)==LV_EVENT_PRESS_LOST) agentDismiss(nullptr);
        else voice_audio::release();
    }
}
static void updateAgent() {
    namespace v=voice_bridge;
    const uint32_t now=millis();
    const bool online=v::online(now), wifi=agentNetworkReady();
    if ((agentListening || v::waiting || v::count || v::received) && agentExpired(now)) return;
    syncAgentPet(now);
    if (agentIdle || online!=agentConnected || wifi!=agentWifi || v::interrupted) {
        if (v::id || agentContext) agentClear("disconnect");
        agentConnected=online; agentWifi=wifi;
        const time_t stamp=time(nullptr);
        const auto brief=dailyBrief(stamp);
        char summary[96];
        if (board_clock::validEpoch(stamp))
            snprintf(summary,sizeof(summary),"待办 %u 项 · 今日待提醒 %u · 专注 %u 分钟",
                     brief.pending,brief.reminders,brief.minutes);
        else snprintf(summary,sizeof(summary),"待办 %u 项 · 请先校时查看今日记录",brief.pending);
        agentShow(!online ? "本机模式 · 连接电脑可对话" : !wifi ? "本机模式 · 请连接无线网络" :
                  "今天想聊点什么？",summary,true);
    }
    if (agentHoldPending) {
        const auto state=voice_audio::snapshot();
        if (!state.working && state.phase!=voice_audio::Phase::Playing) agentBeginRecording();
        syncAgentPet(millis());
        return;
    }
    if (agentListening) {
        const auto state=voice_audio::snapshot();
        using voice_audio::Phase;
        if (state.phase==Phase::Recording && state.held) {
            // Use measured microphone peaks, with a short trail on either side.
            for(auto &side:agentLevels) {
                for(int i=4;i>0;--i) lv_obj_set_height(side[i],lv_obj_get_style_height(side[i-1],0));
                lv_obj_set_height(side[0],4+std::min(36u,unsigned(state.peak)/240u));
            }
            char hint[64];
            snprintf(hint,sizeof(hint),"松开发送 · 还可说 %u 秒",
                     unsigned((voice_audio::MaxBytes-state.bytes+voice_audio::BytesPerSecond-1)/voice_audio::BytesPerSecond));
            updateLabel(agentMessage,hint);
            return;
        }
        if (state.working || state.phase==Phase::Recording || state.phase==Phase::Recognizing) {
            if (!lv_obj_has_flag(agentMic,LV_OBJ_FLAG_HIDDEN)) {
                syncAgentPet(millis());
                updateLabel(agentTitle,"正在识别");
                hideWhen(agentMic,true);
                hideWhen(agentCancel,false);
                lv_obj_set_x(agentCancel,166);
                updateLabel(lv_obj_get_child(agentCancel,0),"取消");
            }
            for (auto &side:agentLevels) for (unsigned i=0;i<5;++i)
                lv_obj_set_height(side[i],(now/140)%5==i?18:5);
            updateLabel(agentMessage,state.chatText[0]?state.chatText:"正在听清你说的话…");
            return;
        }
        agentListening=false;
        if (state.canceled || state.speech!=voice_audio::SpeechResult::Recognized || !state.transcript[0]) {
            agentShow("未收到文字",state.chatText[0]?state.chatText:"请再说一次，或检查语音服务。");
            return;
        }
        const unsigned next=esp_random()|1u;
        v::reset(next==agentContext ? next^2u : next);
        agentContext=v::id;
        v::waiting=true; v::since=millis();
        strlcpy(agentQuestion,state.transcript,sizeof(agentQuestion));
        char hex[voice_audio::TranscriptCapacity*2]={};
        for (size_t i=0;state.transcript[i];++i) snprintf(hex+2*i,3,"%02x",uint8_t(state.transcript[i]));
        Serial.printf("@QV1|%08x|%s|2\n",v::id,hex);
        agentShow("正在思考",state.transcript);
    }
    if (v::received) {
        v::received=false;
        displayedPlan=v::count?v::id:0;
        v::since=now;
        constexpr char prompt[]="请补充\n";
        if (!v::count && !strncmp(v::packet,prompt,sizeof(prompt)-1)) {
            agentShow("请补充",v::packet+sizeof(prompt)-1,false,true);
            updateLabel(lv_obj_get_child(agentMic,0),"按住补充");
            updateLabel(lv_obj_get_child(agentCancel,0),"取消");
        } else {
            // Keep this turn for the bookmark; a plan is not an answer to save.
            if (!v::count) { agentAnswerTurn=v::id; noteAnswerText=v::packet; }
            else { agentAnswerTurn=0; noteAnswerText=""; }
            agentShow(v::count?"请确认计划":"栖页回答",v::packet);
        }
        if (v::count) agentList();
    }
    if (agentPrompt && now-v::since>=v::ConfirmMs) {
        agentClear("timeout");
        agentShow("对话已过期","没有执行操作，请重新说一次。");
        return;
    }
    if (v::count) {
        char caption[64];
        snprintf(caption,sizeof(caption),"%lu 秒",
                 (unsigned long)((v::ConfirmMs-(now-v::since)+999)/1000));
        updateLabel(agentSeconds,caption);
    }
    static uint32_t audioRetrySince = 0;
    if (v::readyAudio && !voice_audio::snapshot().working) {
        if (agentMuted) {
            v::readyAudio = 0;
            audioRetrySince = 0;
        } else if (voice_audio::reply(v::audio, v::readyAudio)) {
            v::readyAudio = 0;
            audioRetrySince = 0;
        } else {
            if (!audioRetrySince) audioRetrySince = now;
            if (now - audioRetrySince >= 1500) {
                Serial.println("[VOICE] drop readyAudio: player busy");
                v::readyAudio = 0;
                audioRetrySince = 0;
            }
        }
    } else if (!v::readyAudio) {
        audioRetrySince = 0;
    }
    const auto audio=voice_audio::snapshot();
    const bool speaking=audio.phase==voice_audio::Phase::Playing && !audio.canceled &&
                        !audio.reminderPlaying && !lv_obj_has_flag(pagePet,LV_OBJ_FLAG_HIDDEN);
    agentActivity(now,v::waiting,speaking);
    if (!v::waiting && !v::count)
        updateLabel(lv_obj_get_child(agentMic,0),speaking?"按住打断":agentPrompt?"按住补充":"按住说话");
    syncAgentPet(now);
    updateAgentNotes();
}
static void agentPage() {
    auto back=button("桌面",14,7,84,44,navigate,Home);
    styleButton(back,ButtonTone::Ghost);
    lv_obj_align(lv_obj_get_child(back,0),LV_ALIGN_CENTER,8,0);
    lv_obj_align(symbol(back,LV_SYMBOL_LEFT,ink),LV_ALIGN_LEFT_MID,4,0);
    auto heading=text(body,"助手",200,16,80,&qiye_label);
    lv_obj_set_style_text_align(heading,LV_TEXT_ALIGN_CENTER,0);
    auto settings=button("设置",326,7,80,44,navigate,Settings);
    shortcutStyle(settings,false);
    auto sound=button("",413,7,50,44,[](lv_event_t *){
        agentMuted=!agentMuted;
        updateLabel(agentSound,agentMuted?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX);
        const auto state=voice_audio::snapshot();
        if(agentMuted && state.phase==voice_audio::Phase::Playing && !state.reminderPlaying)
            voice_audio::cancel();
    });
    styleButton(sound,ButtonTone::Ghost);
    agentSound=symbol(sound,agentMuted?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX,ink);
    agentShadow=panel(body,38,190,64,9,saved.dark?0x101010:0xe2d3b2,LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(agentShadow,LV_OPA_40,0);
    petAt(22,96,pet_player::Idle);
    lv_obj_add_flag(pagePet,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pagePet,stopAnswer,LV_EVENT_SHORT_CLICKED,nullptr);
    agentStop=button("停止播报",18,201,104,44,stopAnswer);
    lv_obj_set_style_radius(agentStop,22,0);
    for (int i=0;i<3;++i) agentDots[i]=panel(body,55+12*i,75,6,6,IndustrialOrange,3);
    for(int side=0;side<2;++side) for(int i=0;i<5;++i) {
        auto bar=agentLevels[side][i]=panel(body,0,0,5,4,IndustrialOrange,3);
        lv_obj_align(bar,LV_ALIGN_CENTER,(side?1:-1)*(64+i*10),-50);
    }
    agentTitle=text(body,"",20,62,440,&qiye_label);
    agentSeconds=text(body,"",365,62,93);
    lv_obj_set_style_text_align(agentSeconds,LV_TEXT_ALIGN_RIGHT,0);
    colorText(agentSeconds,muted);
    agentBox=panel(body,16,92,448,146,bg,0);
    agentRows=panel(body,22,92,440,146,bg,0);
    for(auto obj:{agentBox,agentRows}) {
        lv_obj_add_flag(obj,LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(obj,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_scroll_dir(obj,LV_DIR_VER);
    }
    agentMessage=text(agentBox,"",0,0,420);
    agentFacts=button("本机记录",19,249,148,56,navigate,Facts);
    agentTasks=button("查看任务",179,249,282,56,navigate,Tasks,true);
    agentAgain=button("继续对话",19,249,148,56,[](lv_event_t *) {
        // Stop the receipt audio locally. Leaving the page would send QV7
        // and discard the just-confirmed topic on the PC.
        if (!voice_audio::snapshot().reminderPlaying) voice_audio::cancel();
        agentContext=voice_bridge::id;
        voice_bridge::reset();
        agentShow("继续对话","可以接着问，也可以说新的任务。",true);
    });
    agentView=button("查看任务",179,249,282,56,[](lv_event_t *){
        showCompleted=false;
        page=agentViewFocus?Focus:Tasks;
        render();
    },0,true);
    agentMic=button("按住说话",179,249,282,56,agentHold,0,true);
    lv_obj_remove_event_cb(agentMic,agentHold);
    for (auto code:{LV_EVENT_PRESSED,LV_EVENT_RELEASED,LV_EVENT_PRESS_LOST})
        lv_obj_add_event_cb(agentMic,agentHold,code,nullptr);
    agentCancel=button("取消",19,249,148,56,agentDismiss);
    agentConfirm=button("确认执行",179,249,282,56,agentApply,0,true);
    for(auto btn:{agentMic,agentCancel,agentTasks,agentFacts,agentConfirm,agentAgain,agentView}){
        lv_obj_set_style_radius(btn,18,0);
        lv_obj_set_style_border_width(btn,0,0);
        lv_obj_set_style_text_font(lv_obj_get_child(btn,0),&qiye_label,0);
    }
    lv_obj_align(lv_obj_get_child(agentMic,0),LV_ALIGN_CENTER,15,0);
    agentMicIcon=panel(agentMic,0,0,46,46,0,0);
    lv_obj_set_style_bg_opa(agentMicIcon,LV_OPA_TRANSP,0);
    lv_obj_align(agentMicIcon,LV_ALIGN_CENTER,-57,0);
    lv_obj_set_style_bg_color(agentConfirm,lv_color_hex(0xd84f14),0);
    colorText(lv_obj_get_child(agentConfirm,0),0xffffff);
    agentNoteWidgets();
    agentIdle=true;
    if (keepAnswer && agentAnswerTurn) agentRestoreAnswer();
    else updateAgent();
    keepAnswer=false;
    updateAgentNotes();
}
