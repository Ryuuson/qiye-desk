#include "Arduino.h"
#include "Workbench.h"
#include "MotionGesture.h"
namespace desk_motion {
    static bool gyroEnabled=true, accelEnabled=true, readError=false;
    static bool recording;
    static uint32_t recordStart;
    static Gesture gesture;
}
static unsigned esp_random(){return 1;}
#include "ExperimentState.h"
#include "Companion.h"
#include "DeskPack.h"
#include "TaskBook.h"
#include "GapPlan.h"
#include "DesktopArt.h"
#include "PetPlayer.h"
#include "VoiceAudio.h"
#include <cassert>
namespace voice_audio {
State audio;
State snapshot(){return audio;}
void setVolume(uint8_t){}
uint8_t volume(){return 50;}
bool retry(){return false;}
bool press(bool,bool){return audio.press();}
bool reply(const uint8_t*,unsigned){return true;}
void release(){audio.release();}
void cancel(){audio.cancel();}
bool replay(){return false;}
bool testSpeaker(){return false;}
bool gatewayConfigured(){return false;}
}
static time_t demoNow(time_t*) {
    tm t{}; t.tm_year=126; t.tm_mon=11; t.tm_mday=13; t.tm_hour=14; t.tm_min=20;
    return mktime(&t);
}
#define time demoNow
#include "screen.inc"
#undef time
static uint16_t pixels[480*320];
static lv_display_t *screen;
static lv_indev_t *touch;
static lv_point_t point;
static bool down;
static void tap(int x,int y, unsigned hold=65) {
    point={x,y};
    down=true;
    lv_indev_read(touch);
    lv_tick_inc(hold);
    if (hold>65) lv_indev_read(touch);
    down=false;
    lv_indev_read(touch);
    lv_refr_now(screen);
}
static void frame(const char *name){
    char file[96];snprintf(file,sizeof(file),"zig-cache/%s.rgb",name);
    FILE *f=fopen(file,"wb");
    fwrite(pixels,sizeof(pixels),1,f);
    fclose(f);
}
static void capture(desk_home::Page p, const char *name) {
    printf("Render %s\n",name);fflush(stdout);
    desk_home::page=p;
    desk_home::render();
    lv_refr_now(screen);
    frame(name);
}
int main(int argc, char** argv) {
    using namespace desk_home;
    lv_init();
    screen=lv_display_create(480,320);
    lv_display_set_buffers(screen,pixels,nullptr,sizeof(pixels),LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(screen,[](lv_display_t *d,const lv_area_t *,uint8_t*) {lv_display_flush_ready(d);});
    touch=lv_indev_create();
    lv_indev_set_type(touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(touch,[](lv_indev_t *,lv_indev_data_t *data) {
        data->point=point;
        data->state=down?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
    });
    applyTheme();
    voice_audio::audio.ready();
    withCard=argc>1;
    const bool toolsDemo=argc==2 && !strcmp(argv[1],"tools");
    const bool weekDemo=argc==2 && !strcmp(argv[1],"week");
    const bool aiDemo=argc==2 && !strcmp(argv[1],"ai");
    const bool diaryDemo=argc==2 && !strcmp(argv[1],"diary");
    frog=diaryDemo || aiDemo || toolsDemo || weekDemo || (argc==2 && !strcmp(argv[1],"report"));
    pet_player::begin();
    assert(pet_player::availableStates()==(withCard?6:0));
    tasks.put(0,"整理设计草图",25);
    tasks.put(0,"提交实验报告",5);
    tasks.put(0,"准备课堂展示",15);
    tasks.setReminder(2,demoNow(nullptr)+600);
    if (argc==2 && !strcmp(argv[1],"voice")) {
        storageReady=true;
        voice_bridge::beat=millis();
        capture(AgentPage,"voice-home");
        agentListening=true;
        voice_audio::audio.speech=voice_audio::SpeechResult::Recognized;
        strcpy(voice_audio::audio.transcript,"十分钟后提醒我交报告，再开始二十五分钟专注");
        updateAgent();
        assert(voice_bridge::waiting && voice_bridge::id==1);
        char line[256];
        while (fgets(line,sizeof(line),stdin))
            for (const char *c=line;*c;++c) workbench::feed(*c,millis());
        updateAgent();
        assert(voice_bridge::count==2 && tasks.count==3 && !timer.active());
        lv_refr_now(screen);
        frame("voice-preview");
        tap(300,278);
        assert(tasks.count==4 && tasks.items[3].reminderPending() && timer.active());
        assert(timer.duration==1500000 && !voice_bridge::count);
        frame("voice-done");
        return 0;
    }
    if (argc==2 && !strcmp(argv[1],"gap")) {
        storageReady=true;
        tasks.items[0].minutes=18;
        capture(Tasks,"gap-entry");
        tap(230,235);
        assert(page==Gap && gapBudget==20 && qiye::planGap(tasks,20).mask==6);
        frame("gap-plan");
        tap(56,80);
        assert(gapBudget==10 && qiye::planGap(tasks,10).mask==2);
        tap(180,80); tap(340,282);
        assert(page==Focus && timer.active() && timerTaskId==2 && gapLeft==15);
        tap(180,288); tap(230,235); tap(340,282);
        assert(page==Focus && timerTaskId==2 && timer.active());
        timer.lastTick=millis()-timer.duration;
        advance(); lv_refr_now(screen);
        assert(tasks.items[1].done && timer.state==qiye::TimerState::Finished);
        frame("gap-next");
        tap(215,26);
        assert(page==Gap && gapBudget==15 && qiye::planGap(tasks,15).mask==4);
        tap(340,282);
        assert(timerTaskId==3 && gapLeft==0 && timer.active());
        assert(!qiye::planGap(tasks,10).count);
        tasks.items[1].done=0;
        tasks.items[0].minutes=20;
        assert(qiye::planGap(tasks,20).mask==1);
        puts("PASS gap: best fit, duration switch, active timer, completion, replan, empty and tie");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"weather")) {
        unsigned day=localDay(demoNow(nullptr));
        auto feed=[](const std::string &msg) {
            for (char c:msg) workbench::feed(c,millis());
        };
        feed("@HZ|12|64|3\n");
        feed("@HD|"+std::to_string(day)+"|9|14|28|3\n");
        feed("@HD|"+std::to_string(day+1)+"|6|13|78|61\n");
        feed("@HD|"+std::to_string(day+2)+"|4|15|8|1\n");
        capture(Home,"weather-home");
        tap(88,81);
        assert(page==WeatherDetails);
        assert(!strcmp(lv_label_get_text(weatherRows[1][3]),"78%"));
        frame("weather-detail");
        char reply[100];
        readFact(qiye::parseVoiceFact("明天要带伞吗？"),reply);
        assert(strstr(reply,"78%"));
        hostMillis+=1800000;
        updateWeatherPage();
        assert(!strcmp(lv_label_get_text(weatherRows[1][3]),"--"));
        tap(281,26);
        assert(page==Facts && topic==Fact::Weather);
        puts("PASS weather: dates, home, forecast, voice and expiry");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"rest")) {
        capture(Home,"rest-base");
        auto feed=[](const char *msg){
            for (char c:std::string(msg)) workbench::feed(c,millis());
            refreshHome(millis(),0);
        };
        feed("@QF|0\n@QR|30\n@QY1|9|52|45|30|1|0|0|AI\n");
        assert(surprised && strstr(lv_label_get_text(clockCaption),"半小时"));
        lv_refr_now(screen);frame("rest-cue");
        hostMillis+=2300;
        feed("@QF|1\n@QR|30\n");
        assert(!surprised && !workbench::restRequested);
        timer.configure(600000,false);timer.start(millis());
        feed("@QF|0\n@QR|30\n");
        assert(!surprised && timer.active());
        puts("PASS rest: once, quiet and timer");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"facts")) {
        voice_audio::audio.speech=voice_audio::SpeechResult::Recognized;
        strcpy(voice_audio::audio.transcript,"还有几个待办");
        voice_audio::audio.fact=qiye::parseVoiceFact(voice_audio::audio.transcript);
        assert(qiye::parseVoiceFact("请帮我查一下，杭 州 天 气。")==Fact::Weather);
        assert(qiye::parseVoiceFact("明天上海天气怎么样")==Fact::None);
        assert(qiye::parseVoiceFact("添加任务查杭州天气")==Fact::None);
        capture(Assistant,"facts-voice");
        assert(strstr(lv_label_get_text(voiceHint),"3 件待办"));
        tap(126,28);
        assert(page==Facts);
        tap(230,218);
        assert(topic==Fact::Tasks);
        frame("facts-tasks");
        tap(412,282);
        assert(strstr(lv_label_get_text(factResult),"暂无杭州天气"));
        auto feed=[](const char *msg){
            for (char c:std::string(msg)) workbench::feed(c,millis());
        };
        feed("@HZ|14|73|3\n");
        updateFacts();
        assert(strstr(lv_label_get_text(factResult),"14°C"));
        feed("@QY1|9|52|45|30|1|2|48|Build\n");
        tap(226,278);
        assert(strstr(lv_label_get_text(factResult),"等待处理"));
        tap(361,138);
        assert(page==Workbench);
        puts("PASS facts: recognition, local data, weather, PC event, details");
        return 0;
    }
    if(argc==2 && !strcmp(argv[1],"album")) {
        desk_pack::load("zig-cache/album-test.qyp");
        assert(desk_pack::info.count==2 && desk_pack::current==1);
        for (char c:std::string("@QY1|21|34|45|0|0|2|120|Codex\n")) workbench::feed(c,millis());
        capture(Home,"album-home");
        assert(loadedPhoto==1 && !lv_obj_has_flag(toolShortcut,LV_OBJ_FLAG_HIDDEN));
        refreshHome(millis(),0);
        tap(81,84);
        assert(page==PcEvents && !workbench::unread);
        capture(Home,"album-home");
        tap(100,130);
        assert(page==Album && lv_image_get_src(albumPhoto));
        frame("album-clock");
        tap(278,280);
        assert(desk_pack::current==0);
        tap(175,280);
        tap(392,185);
        assert(playing && controlsHidden);
        hostMillis+=10000; updateAlbum(millis());
        assert(desk_pack::current==1);
        tap(392,185); tap(397,280);
        assert(page==Home);
        tap(160,25); tap(230,101); tap(230,280);
        updateTool(millis()+750);
        assert(!strcmp(lv_label_get_text(rollDetail),"香菇滑鸡饭"));
        tap(284,25); tap(385,225); tap(100,262);
        updateFortune(millis()+1200);
        assert(!strcmp(lv_label_get_text(fortuneLine1),"今天适合主动一点。先把你的想法写下来，再从一件小事开始。"));
        lv_refr_now(screen);frame("album-slip");
        puts("PASS album: cover, wrap, slideshow, controls, meal and slip");
        return 0;
    }
    if(diaryDemo) {
        storageReady=true;
        const auto now=demoNow(nullptr);
        const auto today=localDay(now);
        const char *path="zig-cache/diary-test.csv";
        FILE *empty=fopen(path,"w");assert(empty);fclose(empty);
        memory.begin(path,petWeek);
        for(int ago: {10,8,7,6,5,3,2,1}) {
            memory.remember(now-ago*86400,0);
            memory.remember(now-ago*86400+1800,1500);
        }
        memory=qiye::Companion{};
        memory.begin(path,petWeek);
        assert(memory.days==8 && memory.streak==3 && memory.energy(now)==0);
        capture(Home,"diary-home");
        tap(173,201,650);
        assert(page==PetDiary && !petWeek.visits(today));
        tap(410,25);
        assert(page==Home);
        tap(173,201);
        assert(page==Home && petWeek.visits(today)==4 && !petWeek.visits(today-7));
        assert(!strcmp(lv_label_get_text(clockCaption),"连续见面 4 天啦!"));
        assert(!petWeek.greet(today,17) && memory.energy(now)==30);
        qiye::FocusTimer session;
        session.demo=true;recordFocus(session);
        session.demo=false;recordFocus(session);
        tap(173,201);
        assert(!strcmp(lv_label_get_text(clockCaption),"辛苦啦，歇一会"));
        memory=qiye::Companion{};
        petWeek=qiye::PetWeek{};
        memory.begin(path,petWeek);
        assert(memory.sessions==9 && memory.days==9 && memory.focusSeconds==13500);
        assert(memory.energy(now)==65 && memory.energy(now+10800)==32);
        tap(173,201,650);
        assert(page==PetDiary && petWeek.visits(today)==4);
        frame("pet-diary");
        tap(425,162);
        assert(page==PetDay && diaryDay==today);
        const auto &afternoon=memory.on(today)->periods[2];
        assert(afternoon.count==1 && afternoon.seconds==1500 && afternoon.greeting==now);
        frame("pet-day");
        tap(195,26);
        assert(diaryDay==today-1 && memory.on(diaryDay)->periods[2].seconds==1500);
        tap(290,26);
        assert(diaryDay==today && !memory.on(today-7));
        tap(405,25);
        assert(page==PetDiary);
        tap(382,290);assert(page==PetProfile);
        frame("pet-profile");
        char frameText[192];formatSummary(frameText);
        puts(frameText);
        puts("PASS diary: TF replay, daily periods, date navigation, mood, focus and profile");
        return 0;
    }
    if(aiDemo) {
        capture(Home,"ai-base");
        auto send=[](int state,uint32_t at) {
            char msg[80];
            snprintf(msg,sizeof(msg),"@QY1|32|61|48|824|56|%d|12|Codex\n",state);
            for (char c:std::string(msg)) workbench::feed(c,at);
        };
        uint32_t t=millis();
        send(2,t);refreshHome(t,0);updateWorkbench();
        assert(pet_player::pose==pet_player::Listening);
        assert(!strcmp(lv_label_get_text(lv_obj_get_child(pcShortcut,0)),"等你确认"));
        lv_refr_now(screen);frame("ai-wait");
        send(2,t+2000);refreshHome(t+2300,0);
        assert(pet_player::pose==pet_player::Idle);
        send(1,t+3000);send(2,t+4000);
        timer.configure(1500000,false);timer.start(t+4000);
        refreshHome(t+4000,0);
        assert(pet_player::pose==pet_player::Focus && timer.remaining==1500000);
        timer.reset();refreshHome(t+4100,0);
        assert(pet_player::pose==pet_player::Idle);
        send(1,t+4200);send(2,t+4300);
        reminderOverlay=body;refreshHome(t+4300,0);reminderOverlay=nullptr;
        refreshHome(t+4400,0);assert(pet_player::pose==pet_player::Idle);
        assert(!workbench::online(t+10800));
        send(2,t+11000);refreshHome(t+11000,0);assert(pet_player::pose==pet_player::Idle);
        send(1,t+11100);send(2,t+11200);refreshHome(t+11200,0);
        assert(pet_player::pose==pet_player::Listening);
        send(1,t+11300);refreshHome(t+11300,0);assert(pet_player::pose==pet_player::Idle);
        assert(workbench::eventCount==4);
        hostMillis=t+11400;
        auto job=[](unsigned state, const char *source) {
            char msg[96];
            snprintf(msg,sizeof(msg),"@QY1|32|61|48|824|56|%u|91|%s\n",state,source);
            for (char c:std::string(msg)) workbench::feed(c,millis());
            if (page==Home) refreshHome(millis(),0);
            updateWorkbench();
        };
        job(3,"Build"); job(3,"Build");
        assert(workbench::eventCount==5 && workbench::recent[1].state==2);
        assert(pet_player::pose==pet_player::Speaking);
        assert(!strcmp(lv_label_get_text(clockCaption),"电脑任务已结束"));
        lv_refr_now(screen);frame("job-done");
        job(4,"Render");
        assert(pet_player::pose==pet_player::Thinking);
        assert(!strcmp(lv_label_get_text(clockCaption),"电脑任务已中断"));
        timer.configure(600000,false);timer.start(millis());
        job(3,"Export");
        assert(pet_player::pose==pet_player::Focus && timer.remaining==600000);
        assert(!lv_obj_has_flag(pcDot,LV_OBJ_FLAG_HIDDEN));
        job(0,"AI");
        tap(294,288);assert(page==Workbench);
        hostMillis+=7000;
        updateWorkbench();assert(!workbench::online(millis()));
        tap(158,24);assert(page==PcEvents && !workbench::unread);
        assert(!strcmp(workbench::recent[0].source,"Export"));
        hostMillis+=120000;
        job(2,"Long task name 123456789");
        assert(!workbench::unread && workbench::recent[1].state==3);
        lv_refr_now(screen);frame("job-recent");
        tap(268,25);
        assert(page==Focus && timer.remaining==600000 && timer.active());
        assert(lv_obj_has_flag(pcDot,LV_OBJ_FLAG_HIDDEN));
        timer.reset();
        tap(55,291);
        auto policy=[](bool quiet) {
            for (char c:std::string(quiet ? "@QF|1\n" : "@QF|0\n")) workbench::feed(c,millis());
        };
        policy(true);
        job(3,"Build");
        job(4,"Render");
        assert(workbench::unread==2 && pet_player::pose==pet_player::Idle);
        policy(false);job(0,"AI");
        assert(pet_player::pose==pet_player::Listening);
        assert(!strcmp(lv_label_get_text(clockCaption),"工作台有新动态"));
        lv_refr_now(screen);frame("job-return");
        hostMillis+=2400;
        policy(false);job(0,"AI");
        assert(pet_player::pose==pet_player::Idle);
        policy(true);hostMillis+=7000;job(3,"Build");
        assert(!workbench::quietNow(millis()) && pet_player::pose==pet_player::Speaking);
        puts("PASS workbench: cues, focus, reminder, reconnect, recent events, quiet, recap and expiry");
        return 0;
    }
    if(weekDemo) {
        const auto today=localDay(demoNow(nullptr));
        qiye::FocusTimer session;
        session.duration=60000;
        focusWeek.add(today-7,session);
        assert(focusWeek.secondsOn(today)==0);
        session.demo=true;recordFocus(session);assert(focusWeek.secondsOn(today)==0);
        session.demo=false;
        int minutes[]={25,50,0,80,35,60};
        for (int i=0;i<6;++i) {
            session.duration=minutes[i]*60000;
            if(minutes[i]) focusWeek.add(today-6+i,session);
        }
        session.duration=25*60000;recordFocus(session);
        timer.configure(1500000,false);timer.start(millis());timer.remaining=300000;
        finishFocus(nullptr);
        assert(focusWeek.secondsOn(today)==2700 && focusWeek.secondsOn(today-7)==0);
        lv_refr_now(screen);tap(290,60);assert(page==WeekView);frame("focus-week");
        tap(290,28);assert(page==History);
        puts("PASS week: rollover, demo excluded, repeated sessions, early finish and navigation");
        return 0;
    }
    if(toolsDemo) {
        capture(Home,"tools-home");
        tap(160,25);
        assert(page==Toolbox);
        frame("tools-menu");
        const char *names[]={"tools-pick","tools-meal","tools-answer","tools-dice","tools-coin"};
        auto settle=[](){updateTool(millis()+750);lv_refr_now(screen);assert(!rolling);};
        for(int i=1;i<5;i++) {
            tap(82+152*(i%3),105+115*(i/3));
            assert(page==ToolPlay && int(pocket)==i);
            tap(232,271);
            assert(rolling);
            settle();frame(names[i]);
            std::string previous=lv_label_get_text(rollTitle);
            motionFeedback(millis());settle();
            assert(rollCount==2);
            if(i<3) assert(previous!=lv_label_get_text(rollTitle));
            if(i==3) assert(previous=="2 + 2 = 4");
            tap(286,25);assert(page==Toolbox);
        }
        tap(394,210);assert(page==Fortune);
        tap(290,28);assert(page==Toolbox);
        tasks.items[1].done=true;
        tap(87,110);settle();frame("tools-first");
        assert(pickId==3);
        motionFeedback(millis());settle();assert(pickId==1);frame(names[0]);
        tap(315,275);assert(page==Focus && timer.active() && timerTaskId==1 && timer.duration==1500000);
        frame("tools-focus");
        timer.reset();
        tasks.items[0].done=tasks.items[2].done=true;
        capture(Toolbox,"tools-menu");
        tap(87,110);settle();assert(!pickId);
        tap(315,275);assert(page==Tasks);
        puts("PASS toolbox: five tools, tap, shake, fortune, unfinished tasks, focus and empty list");
        return 0;
    }
    if(frog) {
        if(pet_player::availableStates()!=6) return 50;
        for(char c:std::string("@HZ|16|62|2\n")) workbench::feed(c,millis());
        capture(Home,"report-home");
        tap(173,201);
        if(!surprised || page!=Home) return 51;
        frame("report-pat");
        refreshHome(millis()+123000,123000);
        if (!sleeping) return 52;
        lv_refr_now(screen);frame("report-nap");
        timer.configure(3600000,false);
        timer.start(millis());
        timer.remaining=900000;
        timerTaskId=1;
        capture(Home,"report-break");
        return 0;
    }
    capture(Home,withCard?"home":"no-card");
    for(int i=0;i<6;i++){
        pet_player::set(static_cast<pet_player::Pose>(i));
        const auto *actual=lv_image_get_src(pet_player::image);
        if(withCard){
            assert(actual==&pet_player::frame);
            assert(!memcmp(pet_player::frame.data,pet_player::fallback[i]->data,39936));
        }else assert(actual==pet_player::fallback[i]);
    }
    if(!withCard){puts("PASS no SD card");return 0;}
    pet_player::set(pet_player::Idle);
    capture(Settings,"sdstatus");
    capture(Home,"home");
    if (argc==2 && !strcmp(argv[1],"motion")) {
        FILE *samples=fopen("motion.csv","r");
        if(samples) {
            desk_motion::Gesture replay;
            char line[200];
            float ms,a,g,x,y,z,u,v,w;
            int count=0;
            while(fgets(line,sizeof(line),samples)) {
                if(sscanf(line,"%f,%f,%f,%f,%f,%f,%f,%f,%f",&ms,&a,&g,&x,&y,&z,&u,&v,&w)!=9) return 31;
                if(a && g && replay.sample(uint32_t(ms),x,y,z,u,v,w)) {
                    printf("motion replay hit %.0f ms\n",ms);
                    ++count;
                }
            }
            fclose(samples);
            printf("motion replay count %d\n",count);
        }
        auto &sensor=desk_motion::gesture;
        for(unsigned t=0;t<180;t+=15)
            if(sensor.sample(t,0,0,1,0,0,1)) return 21;
        // A short bump and a small persistent desk vibration must both be ignored.
        for(unsigned t=180;t<240;t+=15)
            if(sensor.sample(t,0,0,1.4f,0,0,40)) return 22;
        for(unsigned t=240;t<540;t+=15)
            if(sensor.sample(t,0,0,t%30 ? 1.06f : 0.94f,0,0,5)) return 22;
        // Picking up, turning and sliding once do not constitute a shake.
        for(unsigned t=540;t<1080;t+=15)
            if(sensor.sample(t,t<720 ? 0.9f : 0,0,1,0,0,120)) return 22;
        for(unsigned t=1080;t<1600;t+=130) {
            bool hit=sensor.sample(t,(t-1080)/130%2 ? -0.85f : 0.85f,0,1,0,0,0);
            if(hit!=(t==1470)) return 23;
        }
        motionFeedback(millis());
        if(!surprised || strcmp(lv_label_get_text(clockCaption),"感应到了!")) return 24;
        lv_font_glyph_dsc_t glyph{};
        if (!lv_font_get_glyph_dsc(&qiye_cn,&glyph,'!',0) || glyph.is_placeholder) return 32;
        for(unsigned t=1600;t<3000;t+=120)
            if(sensor.sample(t,(t-1600)/120%2 ? -1 : 1,0,1,0,0,60)) return 25;
        for(unsigned t=3100;t<3850;t+=15)
            if(sensor.sample(t,0,0,1,0,0,0)) return 26;
        for(int i=0;i<5;++i) tap(35,25);
        if(page!=Fortune) return 27;
        for(unsigned t=3850;t<4240;t+=130)
            if(sensor.sample(t,(t-3850)/130%2 ? 1 : -1,0,1,0,0,0)) return 28;
        if(!sensor.sample(4240,1,0,1,0,0,0)) return 29;
        motionFeedback(millis());
        if(!drawing || cupsMode || strcmp(lv_label_get_text(fortuneTag),"感应到了")) return 30;
        puts("PASS: ignore turns, bumps and a slide; one hit per shake, rearm, pet and fortune feedback");
        return 0;
    }
    for(int i=0;i<4;++i) tap(35,25);
    if(page!=Home) return 10;
    tap(35,25);
    if(page!=Fortune) return 11;
    frame("fortune");
    tap(100,265);
    if(!drawing || cupsMode) return 12;
    updateFortune(millis()+950);lv_refr_now(screen);frame("slip");
    std::string slip = lv_label_get_text(fortuneTitle);
    tap(350,265);
    if(!drawing || !cupsMode) return 13;
    updateFortune(millis()+950);lv_refr_now(screen);frame("cups");
    if(strcmp(lv_label_get_text(fortuneTitle),"圣杯")) return 14;
    tap(100,265);updateFortune(millis()+950);
    if(slip!=lv_label_get_text(fortuneTitle)) return 15;
    tap(400,30);
    if(page!=Home) return 16;
    puts("PASS fortune");
    if(argc==2 && !strcmp(argv[1],"fortune")) return 0;
    tap(296,290);
    assert(page==Workbench);
    frame("offline");
    for(char c: std::string("@QY1|32|61|48|824|56|2|832|Codex\n")) if(workbench::feed(c,millis())) return 2;
    if(!workbench::online(millis()) || workbench::online(millis()+6500)) return 3;
    updateWorkbench();lv_refr_now(screen);frame("workbench");
    tap(66,290);tap(156,26);if(page!=Workbench) return 4;
    tap(180,290);
    assert(page==Tasks);
    frame("tasks");
    tap(414,84);
    assert(page==Focus && timer.active() && timerTaskId==1);
    timer.lastTick=0;
    timer.tick(millis());
    updateTimer();lv_refr_now(screen);frame("running");
    tap(80,290);
    assert(page==Home && timer.active());
    frame("active");
    tap(408,199);
    assert(page==Focus);
    tap(350,165);
    assert(timer.state==qiye::TimerState::Paused);
    timer.reset();
    timerTaskId=0;
    capture(Focus,"focus");
    tap(388,290);
    assert(page==Assistant);
    frame("assistant");
    tap(418,24);
    assert(page==Settings);
    frame("settings");
    tap(110,222);
    assert(page==TouchCheck);
    frame("touch");
    static uint16_t rotated[320*480];
    lv_draw_sw_rotate(pixels,rotated,480,320,480*2,320*2,LV_DISPLAY_ROTATION_270,LV_COLOR_FORMAT_RGB565);
    for(lv_point_t target: {lv_point_t{32,32},{448,32},{448,288},{32,288},{240,160}}) {
        const int u=319-target.y,v=target.x;
        assert(rotated[v*320+u]==pixels[target.y*480+target.x]);
        tap(v,319-u);
    }
    assert(lv_obj_has_flag(lv_obj_get_child(body,2),LV_OBJ_FLAG_HIDDEN));
    frame("touched");
    tap(232,276);
    assert(page==Settings);
    shortRead=true;
    capture(Home,"sd-short");
    assert(lv_image_get_src(pet_player::image)==&pet_idle);
    assert(pet_player::availableStates()==5);
    puts("PASS: six external states and fallback on short read");
}
