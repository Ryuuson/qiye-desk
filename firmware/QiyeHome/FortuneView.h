// Included inside desk_home, alongside the other LVGL views.
struct DailySlip { const char *heading, *line1, *line2; };
static const DailySlip slips[] = {
    {"小吉 · 初晴", "先开一扇窗。", "好心情也需要透透气。"},
    {"大吉 · 顺风", "趁风还在，", "把想了很久的事开个头。"},
    {"中吉 · 萌芽", "今天种下一颗种子，", "不用急着看它开花。"},
    {"小吉 · 留白", "给日程留一点空，", "好让惊喜坐下来。"},
    {"吉 · 相逢", "给老朋友发句问候，", "下一段故事就有了开头。"},
    {"大吉 · 灵光", "随手写下一个念头，", "它可能比你想的有趣。"},
    {"中吉 · 山径", "眼前的路有点弯，", "正好看看两旁的风景。"},
    {"吉 · 归位", "把桌面收出一角，", "也给思绪腾个地方。"},
    {"小吉 · 午后", "慢慢喝完一杯茶，", "今天也有自己的节奏。"},
    {"吉 · 拾光", "拍下今天喜欢的光，", "留给以后的自己。"},
    {"中吉 · 破冰", "遇到卡住的地方，", "试着把问题说给我听。"},
    {"大吉 · 满月", "数一数做完的小事，", "原来已经走了这么远。"}
};
static lv_obj_t *slipPaper, *fortuneTag, *fortuneTitle, *fortuneLine1, *fortuneLine2, *blocks[2], *faces[2];
static bool cupsMode, drawing;
static uint32_t drawStart;
static unsigned toss;
static void showBlocks(unsigned bits) {
    for (int i=0; i<2; ++i)
        lv_obj_set_style_bg_color(faces[i], lv_color_hex(bits & (1u<<i) ? IndustrialOrange : 0xffdbad), 0);
}
static void startFortune(bool cups) {
    if (drawing) return;
    cupsMode = cups;
    lv_obj_set_y(fortuneLine1,88);
    drawing = true;
    drawStart = millis();
    toss = esp_random() & 3;
    hideWhen(pagePet, cups);
    for (auto block : blocks) hideWhen(block, !cups);
    pet_player::set(pet_player::Thinking);
    updateLabel(fortuneTag, cups ? "一念之间" : "今日一签");
    updateLabel(fortuneTitle, cups ? "杯落之前" : "摇签中");
    updateLabel(fortuneLine1, cups ? "心里默念一个问题。" : "看看今天有什么小惊喜。");
    updateLabel(fortuneLine2, "");
}
static void playFortune(lv_event_t *e) { startFortune(eventValue(e) != 0); }
static lv_obj_t *fortuneHint;
static void updateMotionHint() {
    using namespace desk_motion;
    const char *hint;
    if (!accelEnabled) hint="体感未连接，可点按  ·  仅供娱乐";
    else if (readError) hint="体感读取失败，可点按  ·  仅供娱乐";
    else hint="左右来回摇两下  ·  仅供娱乐";
    updateLabel(fortuneHint,hint);
}
static void updateFortune(uint32_t now) {
    updateMotionHint();
    if (!drawing) return;
    const unsigned frame = (now - drawStart)/100;
    if (frame < 9) {
        const int bounce[] = {0,9,16,19,16,9,0,6,0};
        if (cupsMode) {
            showBlocks(frame%4);
            lv_obj_set_y(blocks[0], 46-bounce[frame]);
            lv_obj_set_y(blocks[1], 57-bounce[8-frame]);
        } else {
            lv_obj_set_y(pagePet, 88-bounce[frame]/2);
            lv_obj_set_y(slipPaper,10+bounce[frame]);
        }
        return;
    }
    drawing = false;
    lv_obj_set_y(slipPaper,10);
    lv_obj_set_y(pagePet, 88);
    if (cupsMode) {
        lv_obj_set_y(blocks[0],46);
        lv_obj_set_y(blocks[1],57);
        showBlocks(toss);
        updateLabel(fortuneTag, "杯落有声");
        updateLabel(fortuneTitle, toss==0 ? "笑杯" : toss==3 ? "阴杯" : "圣杯");
        updateLabel(fortuneLine1, toss==0 ? "两平面朝上" : toss==3 ? "两凸面朝上" : "一平一凸");
        updateLabel(fortuneLine2, toss==0 ? "换个问法，再试一次。" : toss==3 ? "先缓一缓，喝口水。" : "好兆头，迈出第一步吧。");
        return;
    }
    pet_player::set(pet_player::Speaking);
    tm date{};
    if (!clockNow(date)) {
        updateLabel(fortuneTag, "今日一签");
        updateLabel(fortuneTitle, "时间还没准备好");
        updateLabel(fortuneLine1, "回桌面校时后再抽签。");
        updateLabel(fortuneLine2, "现在也可以先掷杯。");
        return;
    }
    unsigned day = (date.tm_year+1900)*10000u + (date.tm_mon+1)*100 + date.tm_mday;
    day = (day ^ (day >> 16)) * 0x45d9f3bu;
    if (desk_pack::info.slips) {
        const unsigned choice = (day ^ (day >> 16)) % desk_pack::info.slips;
        char custom[desk_pack::TextBytes];
        if (desk_pack::caption(desk_pack::info.meals+choice,custom)) {
            updateLabel(fortuneTag,"今日一签");
            lv_label_set_text_fmt(fortuneTitle,"第 %u 签",choice+1);
            lv_obj_set_y(fortuneLine1,70);
            updateLabel(fortuneLine1,custom);
            updateLabel(fortuneLine2,"");
            return;
        }
    }
    const unsigned idx = (day ^ (day >> 16)) % (sizeof(slips)/sizeof(slips[0]));
    const auto &s = slips[idx];
    char tag[48];
    snprintf(tag,sizeof(tag),"%02d / %02d    第 %02u 签",date.tm_mon+1,date.tm_mday,idx+1);
    updateLabel(fortuneTag, tag);
    updateLabel(fortuneTitle, s.heading);
    updateLabel(fortuneLine1, s.line1);
    updateLabel(fortuneLine2, s.line2);
}
static void fortunePage() {
    drawing = cupsMode = false;
    text(body,"今日运势",16,16,140,&qiye_label);
    styleButton(button("工具箱",240,6,100,44,navigate,Toolbox),ButtonTone::Ghost);
    auto back = button("返回桌面",350,6,114,44,navigate,Home);
    styleButton(back,ButtonTone::Ghost);
    auto card = panel(body,16,56,448,176,hero,18);
    ring(card,10,16,144,0x423933);
    ring(card,22,28,120,0x584535);
    panel(card,74,14,16,5,IndustrialOrange,3);
    for (int i=0;i<2;i++) {
        // Clip an ellipse to a rounded half, with a contrasting rim.
        blocks[i] = panel(card,36+48*i,46+11*i,43,82,hero,0);
        faces[i] = panel(blocks[i], i ? -39 : 0,0,82,82,IndustrialOrange,41);
        lv_obj_set_style_border_width(faces[i],3,0);
        lv_obj_set_style_border_color(faces[i],lv_color_hex(0xc45722),0);
        hideWhen(blocks[i],true);
    }
    petAt(50,88,pet_player::Idle);
    slipPaper=panel(card,162,10,276,156,saved.dark?0x39312a:0xfff4df,12);
    panel(slipPaper,14,15,4,16,IndustrialOrange,2);
    fortuneTag=text(slipPaper,"栖页小签",26,11,244);
    colorText(fortuneTag,saved.dark?0xffb389:0xa64112);
    fortuneTitle=text(slipPaper,"今天，想问点什么？",14,39,252,&qiye_label);
    colorText(fortuneTitle,saved.dark?HeroInk:0x30251d);
    fortuneLine1=text(slipPaper,"抽一支签，收下今日寄语。",14,88,254);
    fortuneLine2=text(slipPaper,"或想好一个问题再掷杯。",14,115,254);
    colorText(fortuneLine1,saved.dark?HeroMuted:0x564538);
    colorText(fortuneLine2,saved.dark?HeroMuted:0x564538);
    button("抽今日签",16,242,218,46,playFortune,0,true);
    button("掷杯",246,242,218,46,playFortune,1);
    fortuneHint = text(body,"",0,292,480);
    lv_obj_set_style_text_align(fortuneHint,LV_TEXT_ALIGN_CENTER,0);
    colorText(fortuneHint,muted);
    updateMotionHint();
}
