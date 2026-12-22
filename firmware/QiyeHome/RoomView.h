// Included inside namespace desk_home in ExperimentUI.h.
// Christmas Frog Room (480x320) reusing PetCare state and PetPlayer poses.

namespace room_view {
static bool night = false;
static bool nightInit = false;
static lv_obj_t *sayLabel = nullptr;
static lv_obj_t *foodLabel = nullptr;
static lv_obj_t *bondLabel = nullptr;
static lv_obj_t *pointsLabel = nullptr;
static lv_obj_t *bar = nullptr;
static lv_obj_t *modeLabel = nullptr;
static uint8_t *psramBuf = nullptr;
static bool psramNight = false;
static bool psramValid = false;
static lv_image_dsc_t psramImg = {};

constexpr size_t RoomBytes = 480 * 320 * 2;  // RGB565

inline const lv_image_dsc_t *loadBg(bool isNight) {
    if (pet_player::mounted) {
        if (psramValid && psramNight == isNight) return &psramImg;
        const char *path = isNight ? "/qiye/room/night.rgb565" : "/qiye/room/day.rgb565";
        if (SD_MMC.exists(path)) {
            if (!psramBuf) {
                psramBuf = (uint8_t *)heap_caps_malloc(RoomBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            }
            if (psramBuf) {
                File f = SD_MMC.open(path, FILE_READ);
                psramValid=false;
                lv_image_cache_drop(&psramImg);
                if (f && f.size() == RoomBytes && f.read(psramBuf, RoomBytes) == RoomBytes) {
                    psramImg.header.magic = LV_IMAGE_HEADER_MAGIC;
                    psramImg.header.cf = LV_COLOR_FORMAT_RGB565;
                    psramImg.header.flags = 0;
                    psramImg.header.w = 480;
                    psramImg.header.h = 320;
                    psramImg.header.stride = 480 * 2;
                    psramImg.data_size = RoomBytes;
                    psramImg.data = psramBuf;
                    psramNight = isNight;
                    psramValid = true;
                    return &psramImg;
                }
            }
        }
    }
    return &room_xmas_day;
}

inline void refreshHud(time_t now, const char *speech = nullptr) {
    const unsigned pts = memory.growth();
    const unsigned goal = qiye::PetCare::nextBond(pts);
    if (bondLabel) lv_label_set_text(bondLabel, memory.bond());
    if (pointsLabel) {
        if (goal) lv_label_set_text_fmt(pointsLabel, "%u/%u", pts, goal);
        else lv_label_set_text_fmt(pointsLabel, "%u", pts);
    }
    if (bar) {
        lv_bar_set_range(bar, 0, goal ? goal : (pts ? pts : 1));
        lv_bar_set_value(bar, pts, LV_ANIM_OFF);
    }
    if (foodLabel) lv_label_set_text_fmt(foodLabel, "投喂 · %u 份", unsigned(memory.care.food));
    if (modeLabel) lv_label_set_text(modeLabel, night ? "白天" : "夜晚");
    if (sayLabel && speech) lv_label_set_text(sayLabel, speech);
}

// One touch surface keeps the gesture even when the pet moves under a finger.
enum Scene { Rest, Walk, Nap, Window, Eat, Catch };
enum Touch { None, Tap, Stroke, Carry, Meal, Furniture };
static Scene scene,arrival;
static Touch touchMode;
static int x,y,target,roundNo,score,combo,fruitX,mealX,mealY;
static uint32_t since,lastTick,pressed,lastPat;
static lv_point_t origin,last;
static bool moved,lit=true;
static lv_obj_t *fruit,*hat,*lights[6],*controls[2],*bubble,*playLabel;
static char message[80];
static int hatX,hatY;
static uint32_t hatFrame;
// Follow the first opaque row of the decoded TF frame. No second frame buffer.
inline void alignHat() {
    using namespace pet_player;
    if (lv_image_get_src(pagePet)!=&frame) {
        hatX=hatY=0;
    } else if(hatFrame!=lastFrame) {
        hatFrame=lastFrame;
        for(int row=0;row<48;++row) {
            int total=0,n=0;
            for(int col=0;col<96;++col) {
                if(buffer[4*(row*96+col)+3]>160) { total+=col; ++n; }
            }
            if(n>=9) { hatX=total/n-48; hatY=row-2; break; }
        }
    }
    lv_obj_set_pos(hat,x-21+hatX,y-123+hatY);
}

inline void say(const char *s) { lv_label_set_text(sayLabel,s); }
inline int limit(int n,int low,int high) { return n<low?low:n>high?high:n; }
inline void place(int cx,int feet) {
    x=limit(cx,46,434); y=limit(feet,143,252);
    lv_obj_set_pos(pagePet,x-48,y-104);
    alignHat();
    lv_obj_set_y(bubble,y<211?218:55);
}
inline void start(Scene s) {
    scene=s; since=lv_tick_get();
    auto pose=pet_player::Idle;
    if (s==Nap || (s==Rest && night)) pose=pet_player::Sleep;
    if (s==Window) pose=pet_player::Focus;
    if (s==Walk) pose=pet_player::Run;
    pet_player::set(pose);
}
inline void walk(int goal,Scene next=Rest) {
    target=limit(goal,46,434); arrival=next;
    pet_player::clearLayer(pet_player::Reaction,millis());
    start(Walk);
}
inline void showFruit(int cx,int cy) {
    lv_obj_remove_flag(fruit,LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_pos(fruit,cx-10,cy-10);
}
inline void hideFruit() { lv_obj_add_flag(fruit,LV_OBJ_FLAG_HIDDEN); }

inline void care(CareAction action) {
    const time_t now=time(nullptr);
    const uint32_t at=board_clock::validEpoch(now)?uint32_t(now):0;
    const unsigned goal=memory.nextBond();
    auto pose=pet_player::Listening;
    const char *msg;
    if (action==FeedPet) {
        if (!memory.care.feed(at)) {
            hideFruit();
            say("完成任务补充食物吧");
            pet_player::hold(pet_player::Reaction,pet_player::Sad,millis(),1300);
            return;
        }
        msg="真好吃! 成长 +1";
        pose=pet_player::Task;
        start(Eat);
    } else if (action==PatHead) {
        combo=lv_tick_get()-lastPat<1600?combo+1:1;
        lastPat=lv_tick_get();
        memory.care.pat(at);
        if(combo>=3) pose=pet_player::Laugh;
        msg=combo>=3?"哈哈，好痒呀!":combo==2?"再摸一下嘛!":patReply(now,pose);
    } else {
        memory.care.play(at);
        pose=pet_player::Laugh;
        snprintf(message,sizeof(message),"接住 %d/5 个，%s",score,score==5?"全接住啦!":"一起玩真开心!");
        msg=message;
    }
    tm local{};
    if((action!=PatHead || combo!=1) && at && localtime_r(&now,&local) && petWeek.greet(localDay(now),local.tm_hour))
        memory.remember(now,0);
    if(goal && memory.growth()>=goal) {
        snprintf(message,sizeof(message),"升级啦! 我们是%s",memory.bond());
        msg=message;
        pose=pet_player::Laugh;
    }
    refreshHud(now,saveCare()?msg:"已互动，暂未存档");
    pet_player::hold(pet_player::Reaction,pose,millis(),1500);
}

inline void game(bool on) {
    for(int i=0;i<2;++i) {
        if(on) lv_obj_add_flag(controls[i],LV_OBJ_FLAG_HIDDEN);
        else lv_obj_remove_flag(controls[i],LV_OBJ_FLAG_HIDDEN);
    }
    lv_label_set_text(playLabel,on?"结束":"玩耍");
    hideFruit();
    touchMode=None;
    place(240,238);
    pet_player::clearLayer(pet_player::Reaction,millis());
    start(on?Catch:Rest);
    if(on) {
        roundNo=score=0; fruitX=240;
        say("左右滑动，接住果子!");
    } else say("下次再玩吧!");
}

inline void tick() {
    const uint32_t now=lv_tick_get(), age=now-since;
    if(now-lastTick<32) return;
    const int step=limit(int(now-lastTick)/6,1,14);
    lastTick=now;
    alignHat();
    if(scene==Catch) {
        const int ms=roundNo?1550-roundNo*80:2050;
        const int fall=limit(int(age),0,ms);
        const int fy=94+170*fall*fall/(ms*ms);
        showFruit(fruitX,fy);
        const bool hit=fy>=142 && fy<=226 && abs(x-fruitX)<41;
        if(hit || age>=unsigned(ms)) {
            if(hit) ++score;
            hideFruit();
            if(++roundNo==5) { game(false); care(PlayPet); return; }
            fruitX=roundNo%2?80+esp_random()%95:306+esp_random()%94;
            since=now;
            snprintf(message,sizeof(message),"第 %d/5 个 · 接住 %d 个",roundNo+1,score);
            say(message);
        }
        return;
    }
    if(touchMode!=None) return;
    if(scene==Eat) {
        const int t=limit(int(age),0,420);
        showFruit(mealX+(x-6-mealX)*t/420,mealY+(y-78-mealY)*t/420-30*t*(420-t)/44100);
        if(age>=420) { hideFruit(); place(x,236); start(Rest); }
    } else if(scene==Walk) {
        int dx=limit(target-x,-step,step);
        place(x+dx,235-abs(int(age%360)-180)/30);
        if(x==target) {
            start(arrival);
            if(scene==Nap) { place(405,202); say("借我沙发睡一会儿…"); }
            else if(scene==Window) { place(91,222); say("快看，窗外下雪啦!"); }
            else { place(x,236); say("我来啦!"); }
        }
    } else if(scene==Rest && age>5200) {
        static unsigned route=0;
        switch(route++%4) {
            case 0: walk(320); break;
            case 1: walk(91,Window); break;
            case 2: walk(405,Nap); break;
            default: walk(240); break;
        }
    } else if((scene==Window || scene==Nap) && age>4000) walk(240);
}

inline void toggleDayNight(lv_event_t *) {
    night=!night;
    render();
}
inline void input(lv_event_t *e) {
    const auto code=lv_event_get_code(e);
    if(code==LV_EVENT_PRESS_LOST) {
        touchMode=None;
        if(scene!=Catch && scene!=Eat) {hideFruit();place(x,236);start(Rest);}
        return;
    }
    if(code!=LV_EVENT_PRESSED && code!=LV_EVENT_PRESSING && code!=LV_EVENT_RELEASED) return;
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(),&p);
    if(scene==Catch) { place(p.x,238); return; }
    if(scene==Eat) return;
    const auto now=lv_tick_get();
    if(code==LV_EVENT_PRESSED) {
        origin=last=p; moved=false; pressed=now;
        if(scene==Walk) start(Rest);
        if(p.y>=266 || (p.x<80 && p.y>=204)) touchMode=Meal;
        else if(abs(p.x-x)<44 && p.y>=y-120 && p.y<=y+4) touchMode=Tap;
        else touchMode=Furniture;
        return;
    }
    if(touchMode==None) return;
    const int dx=p.x-origin.x,dy=p.y-origin.y;
    moved=moved || abs(dx)>9 || abs(dy)>9;
    if(touchMode==Tap && (now-pressed>=300 || (abs(dy)>9 && abs(dy)>abs(dx)))) {
        touchMode=Carry;
        place(x,y-18);
        say("抱我去哪儿?");
    }
    if(touchMode==Tap && abs(dx)>9) touchMode=Stroke;
    if(touchMode==Carry) place(x+p.x-last.x,y+p.y-last.y);
    if(touchMode==Meal && moved && memory.care.food) {
        showFruit(p.x,p.y-10);
        say(abs(p.x-x)<49 && abs(p.y-y+78)<50?"松手，啊呜!":"拖到我嘴边吧!");
    }
    if(touchMode==Stroke && abs(p.x-last.x)>=13) {
        if(now-lastPat>180) care(PatHead);
        last=p;
    } else if(touchMode!=Stroke) last=p;
    if(code!=LV_EVENT_RELEASED) return;
    const Touch done=touchMode;
    touchMode=None; since=now;
    if(done==Meal) {
        hideFruit();
        if(moved && (abs(p.x-x)>=49 || abs(p.y-y+78)>=50)) { say("先放回碗里吧"); return; }
        mealX=moved?p.x:46; mealY=moved?p.y-10:222;
        care(FeedPet);
    } else if(done==Tap) care(PatHead);
    else if(done==Carry) {
        if(p.x>340 && p.y>115 && p.y<225) walk(405,Nap);
        else if(p.x<105 && p.y<175) walk(91,Window);
        else {place(x,236);start(Rest);say("稳稳落地!");}
    } else if(done==Furniture && !moved) {
        if(p.x<98 && p.y<174) walk(91,Window);
        else if(p.x>338 && p.y>120 && p.y<224) walk(405,Nap);
        else if(p.x>=93 && p.x<=185 && p.y<211) {
            lit=!lit;
            for(auto lamp:lights) lv_obj_set_style_bg_opa(lamp,lit?LV_OPA_COVER:LV_OPA_70,0);
            for(auto lamp:lights) lv_obj_set_style_bg_color(lamp,lv_color_hex(lit?0xffeb74:0x28583e),0);
            say(lit?"圣诞快乐!":"再点一下，点亮它吧!");
        } else if(p.x>=275 && p.x<=337 && p.y<147) toggleDayNight(nullptr);
        else if(p.y>=195) walk(p.x);
    }
}
inline void draw() {
    const time_t now=time(nullptr);
    if(!nightInit) {
        nightInit=true;
        tm local{};
        const bool valid=board_clock::validEpoch(now) && localtime_r(&now,&local);
        night=valid && (local.tm_hour>=19 || local.tm_hour<6);
    }
    const auto *bgImg=loadBg(night);
    auto bgObj=lv_image_create(body);
    lv_image_set_src(bgObj,bgImg);
    lv_obj_set_pos(bgObj,0,0);
    if(night && bgImg==&room_xmas_day) {
        auto tint=panel(body,0,0,480,320,0x162038,0);
        lv_obj_set_style_bg_opa(tint,LV_OPA_40,0);
    }
    auto statusCard=panel(body,10,10,178,42,0xfffbef,13);
    lv_obj_add_flag(statusCard,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(statusCard,navigate,LV_EVENT_CLICKED,reinterpret_cast<void *>(PetProfile));
    lv_obj_set_style_border_width(statusCard,1,0);
    lv_obj_set_style_border_color(statusCard,lv_color_hex(0xdcc9ad),0);
    bondLabel=text(statusCard,"",11,5,106,&qiye_ui);
    colorText(bondLabel,0x453121);
    pointsLabel=text(statusCard,"",91,6,59,&qiye_ui);
    lv_obj_align(symbol(statusCard,LV_SYMBOL_RIGHT,0x9b5429),LV_ALIGN_TOP_RIGHT,-7,9);
    lv_obj_set_style_text_align(pointsLabel,LV_TEXT_ALIGN_RIGHT,0);
    colorText(pointsLabel,0x9b5429);
    bar=lv_bar_create(statusCard);
    lv_obj_remove_flag(bar,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(bar,11,29);
    lv_obj_set_size(bar,156,6);
    lv_obj_set_style_bg_color(bar,lv_color_hex(0xe8dece),0);
    lv_obj_set_style_bg_color(bar,lv_color_hex(0xf38439),LV_PART_INDICATOR);
    for(int i=0;i<2;++i) {
        const int w=i?76:72;
        auto b=panel(body,i?394:314,10,w,36,!i&&night?0x354537:0xfffbef,13);
        lv_obj_set_style_border_width(b,1,0);
        lv_obj_set_style_border_color(b,lv_color_hex(0xdcc9ad),0);
        lv_obj_add_flag(b,LV_OBJ_FLAG_CLICKABLE);
        auto label=text(b,i?"桌面":"",0,0,w,&qiye_ui);
        lv_obj_center(label);
        lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
        colorText(label,!i&&night?0xfffcf1:0x453121);
        if(i) lv_obj_add_event_cb(b,navigate,LV_EVENT_CLICKED,reinterpret_cast<void *>(Home));
        else {
            modeLabel=label;
            lv_obj_add_event_cb(b,toggleDayNight,LV_EVENT_CLICKED,nullptr);
        }
    }
    bubble=panel(body,112,55,256,36,0xfffdf2,14);
    lv_obj_set_style_border_width(bubble,1,0);
    lv_obj_set_style_border_color(bubble,lv_color_hex(0xe2ceb2),0);
    sayLabel=text(bubble,"",8,7,240,&qiye_ui);
    lv_obj_set_style_text_align(sayLabel,LV_TEXT_ALIGN_CENTER,0);
    colorText(sayLabel,0x453121);
    pagePet=lv_image_create(body);
    lv_image_set_scale(pagePet,270);
    pet_player::attach(pagePet,night?pet_player::Sleep:pet_player::Idle);
    hat=panel(body,0,0,45,28,0,0);
    lv_obj_set_style_bg_opa(hat,LV_OPA_TRANSP,0);
    panel(hat,9,3,24,19,0xc83026,10);
    panel(hat,22,3,16,10,0xd53e2a,5);
    panel(hat,34,6,10,10,0xfff8ea,5);
    panel(hat,6,17,30,7,0xfff9e9,4);
    const int bulbs[][2]={{117,118},{142,102},{130,130},{161,146},{108,161},{148,163}};
    for(int i=0;i<6;++i) lights[i]=panel(body,bulbs[i][0]-4,bulbs[i][1]-4,8,8,lit?0xffeb74:0x28583e,4);
    lv_obj_move_foreground(pagePet);
    lv_obj_move_foreground(hat);
    fruit=panel(body,0,0,20,20,0xff7425,10);
    lv_obj_set_style_border_width(fruit,2,0);
    lv_obj_set_style_border_color(fruit,lv_color_hex(0x9c441b),0);
    panel(fruit,7,0,7,4,0x30713a,2);
    panel(fruit,2,4,4,4,0xffdd84,2);
    hideFruit();
    touchMode=None; combo=0;
    place(240,236); start(Rest);
    auto touchArea=panel(body,0,48,480,216,0,0);
    lv_obj_set_style_bg_opa(touchArea,LV_OPA_TRANSP,0);
    lv_obj_add_flag(touchArea,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(touchArea,LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(touchArea,input,LV_EVENT_ALL,nullptr);

    // Bottom action buttons
    auto feedBtn = lv_button_create(body);
    lv_obj_remove_style_all(feedBtn);
    lv_obj_set_pos(feedBtn, 12, 266);
    lv_obj_set_size(feedBtn, 174, 44);
    lv_obj_set_style_radius(feedBtn, 15, 0);
    lv_obj_set_style_bg_opa(feedBtn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(feedBtn, lv_color_hex(0x354537), 0);
    lv_obj_set_style_bg_color(feedBtn, lv_color_hex(0x233025), LV_STATE_PRESSED);
    room_view::foodLabel = text(feedBtn, "", 0, 0, 174, &qiye_ui);
    lv_obj_center(room_view::foodLabel);
    lv_obj_set_style_text_align(room_view::foodLabel, LV_TEXT_ALIGN_CENTER, 0);
    colorText(room_view::foodLabel, 0xfffcf1);
    lv_obj_add_flag(feedBtn,LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(feedBtn,input,LV_EVENT_ALL,nullptr);

    auto patBtn = lv_button_create(body);
    lv_obj_remove_style_all(patBtn);
    lv_obj_set_pos(patBtn, 196, 266);
    lv_obj_set_size(patBtn, 130, 44);
    lv_obj_set_style_radius(patBtn, 15, 0);
    lv_obj_set_style_bg_opa(patBtn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(patBtn, lv_color_hex(0xfffaf0), 0);
    lv_obj_set_style_bg_color(patBtn, lv_color_hex(0xf0e4cf), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(patBtn, 1, 0);
    lv_obj_set_style_border_color(patBtn, lv_color_hex(0xcda682), 0);
    auto patLbl = text(patBtn, "摸摸", 0, 0, 130, &qiye_ui);
    lv_obj_center(patLbl);
    lv_obj_set_style_text_align(patLbl, LV_TEXT_ALIGN_CENTER, 0);
    colorText(patLbl, 0x453121);
    lv_obj_add_event_cb(patBtn, [](lv_event_t *){room_view::care(PatHead);}, LV_EVENT_CLICKED,nullptr);

    auto playBtn = lv_button_create(body);
    lv_obj_remove_style_all(playBtn);
    lv_obj_set_pos(playBtn, 336, 266);
    lv_obj_set_size(playBtn, 132, 44);
    lv_obj_set_style_radius(playBtn, 15, 0);
    lv_obj_set_style_bg_opa(playBtn, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(playBtn, lv_color_hex(0xfffaf0), 0);
    lv_obj_set_style_bg_color(playBtn, lv_color_hex(0xf0e4cf), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(playBtn, 1, 0);
    lv_obj_set_style_border_color(playBtn, lv_color_hex(0xcda682), 0);
    auto playLbl = text(playBtn, "玩耍", 0, 0, 132, &qiye_ui);
    lv_obj_center(playLbl);
    lv_obj_set_style_text_align(playLbl, LV_TEXT_ALIGN_CENTER, 0);
    colorText(playLbl, 0x453121);
    lv_obj_add_event_cb(playBtn, [](lv_event_t *){room_view::game(room_view::scene!=room_view::Catch);}, LV_EVENT_CLICKED,nullptr);

    controls[0]=feedBtn; controls[1]=patBtn;
    playLabel=playLbl;
    refreshHud(now,night?"晚安，圣诞灯串真暖呀":"长按抱起，拖动投喂");
}
} // namespace room_view

static void petRoomPage() { room_view::draw(); }
