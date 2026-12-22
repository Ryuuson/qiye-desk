// Included in desk_home. The tools use the same touch and shake paths.
enum class PocketTool { Task, Meal, Answer, Dice, Coin, Slip };
struct PocketEntry { const char *title, *detail, *action; };
static const PocketEntry pocketEntries[] = {
    {"抽个任务", "从待办开始", "帮我选一件"},
    {"今天吃什么", "随机选餐", "帮我选一份"},
    {"答案之书", "先想一个问题", "翻开一页"},
    {"双骰子", "两颗一起掷", "掷骰子"},
    {"抛硬币", "正面或反面", "抛一次"},
    {"今日运势", "抽签和掷杯", ""}
};
static PocketTool pocket;
static lv_obj_t *rollTitle, *rollDetail, *rollTag, *rollButton, *pickButton, *dicePips[2][9];
static uint32_t pickId, rollStart;
static unsigned rollCount;
static bool rolling;
static int lastChoice;
static const char *const meals[]={"番茄鸡蛋面","黄焖鸡米饭","牛肉粉","咖喱鸡排饭","麻辣烫","鲜肉小馄饨",
    "香菇滑鸡饭","素三鲜水饺","拌川","片儿川","豆腐煲","葱油拌面"};
static constexpr unsigned mealCount=sizeof(meals)/sizeof(meals[0]);
static int mealFrame;

static void enterTool(lv_event_t *e) {
    pocket = static_cast<PocketTool>(eventValue(e));
    page = pocket == PocketTool::Slip ? Fortune : ToolPlay;
    render();
}
// Draw at native resolution without allocating a canvas or a widget for each stroke.
static uint32_t toolboxBaseColor(int index) {
    static const uint32_t light[] = {0x37312c, 0xffe9d8, 0xf5e7c8, 0xffe2cf, 0xffefc6, 0xfce0d8};
    static const uint32_t dark[] = {0x3b3530, 0x45362a, 0x423c2c, 0x46352a, 0x463f2a, 0x45302b};
    return (saved.dark ? dark : light)[index];
}
static void drawPocket(lv_event_t *e) {
    auto layer=lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(static_cast<lv_obj_t *>(lv_event_get_target(e)),&a);
    const int index=eventValue(e);
    const bool dark=saved.dark;
    uint32_t fg, hot;
    switch (PocketTool(index)) {
        case PocketTool::Task:   fg=dark ? 0xf5f2ec : 0xffffff; hot=dark ? 0xff965f : 0xff8a4b; break;
        case PocketTool::Meal:   fg=dark ? 0xe9e3da : 0x453a30; hot=dark ? 0xff965f : 0xe85d04; break;
        case PocketTool::Answer: fg=dark ? 0xd8bd91 : 0x7a5730; hot=dark ? 0xffa06b : 0xe85d04; break;
        case PocketTool::Dice:   fg=dark ? 0xff965f : 0xe85d04; hot=dark ? 0xffc49b : 0xf08a45; break;
        case PocketTool::Coin:   fg=dark ? 0xd8b36b : 0x9a7326; hot=dark ? 0xffe2a8 : 0xf0c45a; break;
        default:                 fg=dark ? 0xe6a08c : 0xc2452e; hot=dark ? 0xff8b70 : 0xda5a34; break;
    }
    auto box=[&](int x,int y,int w,int h,int r,uint32_t color,bool fill=false) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.radius=r;
        d.bg_opa=fill?LV_OPA_COVER:LV_OPA_TRANSP;
        d.bg_color=d.border_color=lv_color_hex(color);
        d.border_width=fill?0:2;
        lv_area_t rect={a.x1+x,a.y1+y,a.x1+x+w-1,a.y1+y+h-1};
        lv_draw_rect(layer,&d,&rect);
    };
    auto pen=[&](int x,int y,int u,int v,uint32_t color,int width=2) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color=lv_color_hex(color); d.width=width;
        d.round_start=d.round_end=1;
        d.p1.x=a.x1+x; d.p1.y=a.y1+y; d.p2.x=a.x1+u; d.p2.y=a.y1+v;
        lv_draw_line(layer,&d);
    };
    switch (PocketTool(index)) {
        case PocketTool::Task:
            box(10,8,16,19,3,fg);
            box(14,6,8,5,2,hot,true);
            pen(13,15,16,18,hot,2); pen(16,18,22,12,hot,2);
            pen(13,22,23,22,hot,2);
            break;
        case PocketTool::Meal:
            pen(7,12,19,6,hot,2); pen(9,13,22,8,hot,2);
            pen(6,15,30,15,hot,2);
            pen(6,15,9,22,fg,2); pen(9,22,15,26,fg,2);
            pen(15,26,21,26,fg,2); pen(21,26,27,22,fg,2); pen(27,22,30,15,fg,2);
            pen(13,29,23,29,hot,2);
            break;
        case PocketTool::Answer:
            box(7,8,11,19,3,fg); box(18,8,11,19,3,fg);
            pen(18,11,18,26,fg,2);
            box(22,8,4,9,1,hot,true);
            pen(10,14,14,14,hot,2); pen(10,19,14,19,hot,2);
            break;
        case PocketTool::Dice:
            box(7,8,15,15,4,fg);
            box(11,12,3,3,1,fg,true); box(16,17,3,3,1,fg,true);
            box(17,15,13,13,3,hot,true);
            box(21,19,3,3,1,0xffffff,true); box(25,23,3,3,1,0xffffff,true);
            break;
        case PocketTool::Coin:
            box(7,7,22,22,11,fg);
            box(10,10,16,16,8,hot,true);
            pen(14,15,18,11,0xffffff,2); pen(22,15,18,11,0xffffff,2);
            pen(18,11,18,23,0xffffff,2); pen(14,19,22,19,0xffffff,2);
            break;
        case PocketTool::Slip:
            pen(13,13,10,6,hot,2); pen(18,13,18,5,hot,2); pen(23,13,26,6,hot,2);
            pen(8,14,29,14,fg,2);
            pen(8,14,11,29,fg,2); pen(11,29,25,29,fg,2); pen(25,29,29,14,fg,2);
            box(15,20,7,6,3,hot,true);
            break;
    }
}
static void toolboxPage() {
    text(body,"工具箱",16,16,90,&qiye_label);
    const bool album = desk_pack::info.count != 0;
    auto notes = button(album ? "便签" : "我的便签", 112, 6, album ? 92 : 132, 44,
                        [](lv_event_t *) { noteOpen(Toolbox); });
    styleButton(notes, ButtonTone::Ghost);
    noteIconButton(notes, 12, 14, 16, 0, signal);
    lv_obj_align(lv_obj_get_child(notes,0), LV_ALIGN_LEFT_MID, album ? 34 : 36, 0);
    lv_obj_set_width(lv_obj_get_child(notes,0), album ? 50 : 86);
    lv_obj_set_style_text_align(lv_obj_get_child(notes,0), LV_TEXT_ALIGN_LEFT, 0);
    if (album)
        styleButton(button("相册时钟",210,6,126,44,navigate,Album),ButtonTone::Ghost);
    auto back=button("返回桌面",348,6,116,44,navigate,Home);
    lv_obj_set_style_border_width(back,0,0);
    lv_obj_align(lv_obj_get_child(back,0),LV_ALIGN_CENTER,10,0);
    lv_obj_align(symbol(back,LV_SYMBOL_HOME,ink),LV_ALIGN_LEFT_MID,10,0);
    for (int i=0; i<6; ++i) {
        const auto &item = pocketEntries[i];
        auto tile = button("",16+152*(i%3),56+116*(i/3),144,108,enterTool,i);
        const uint32_t cardColor = i ? paper : hero;
        const uint32_t pressed = i ? (saved.dark ? 0x333333 : 0xf0eee8)
                                   : (saved.dark ? 0x0b0b0b : 0x1b1c1a);
        lv_obj_set_style_bg_color(tile,lv_color_hex(cardColor),0);
        lv_obj_set_style_bg_color(tile,lv_color_hex(pressed),LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(tile,lv_color_hex(cardColor),LV_STATE_DISABLED);
        lv_obj_set_style_translate_y(tile,2,LV_STATE_PRESSED);
        lv_obj_set_style_border_width(tile,0,0);
        lv_obj_set_style_radius(tile,16,0);
        auto base=panel(tile,12,9,36,36,toolboxBaseColor(i),11);
        auto art=panel(base,0,0,36,36,0,0);
        lv_obj_set_style_bg_opa(art,LV_OPA_TRANSP,0);
        lv_obj_add_event_cb(art,drawPocket,LV_EVENT_DRAW_MAIN,reinterpret_cast<void *>(intptr_t(i)));
        const uint32_t arrowColor = saved.dark ? (i ? 0x666666 : 0xa0a0a0)
                                               : (i ? 0xb9b4ab : 0x9a948b);
        lv_obj_align(symbol(tile,LV_SYMBOL_RIGHT,arrowColor),LV_ALIGN_TOP_RIGHT,-14,17);
        colorText(text(tile,item.title,14,49,116,&qiye_label),i ? ink : HeroInk);
        colorText(text(tile,item.detail,14,78,116,&qiye_caption),i ? muted : HeroMuted);
    }
    auto hint = text(body,"选好玩法后，点按或左右摇两下",0,290,480,&qiye_caption);
    lv_obj_set_style_text_align(hint,LV_TEXT_ALIGN_CENTER,0);
    colorText(hint,muted);
}
static void showDie(int index, unsigned value) {
    // A nine-bit mask represents the three rows of pips.
    static const unsigned masks[] = {0,16,257,273,325,341,365};
    for (int j=0; j<9; ++j) hideWhen(dicePips[index][j], !(masks[value] & (1u<<j)));
}
static int chooseOther(int count) {
    if (count == 1) return 0;
    if (lastChoice < 0 || lastChoice >= count) return esp_random()%count;
    return (lastChoice+1+esp_random()%(count-1))%count;
}
static void acceptPick(lv_event_t *) {
    if (timer.active()) { page=Focus; render(); return; }
    const int index=tasks.find(pickId);
    if (index<0 || tasks.items[index].done) { page=Tasks; render(); return; }
    beginTaskFocus(index);
}
static void rollTool(lv_event_t *) {
    if (rolling) return;
    rolling=true;
    rollStart=millis();
    mealFrame=-1;
    if (pocket==PocketTool::Task) hideWhen(pickButton,true);
    if (pagePet) pet_player::set(pet_player::Thinking);
    updateLabel(rollTag,pocket==PocketTool::Meal?"正在选餐":"摇一摇");
    updateLabel(rollTitle,pocket==PocketTool::Answer ? "翻页中..." : "马上揭晓...");
    updateLabel(rollDetail,"");
}
static void updateTool(uint32_t now) {
    if (!rolling) return;
    const unsigned step = (now-rollStart)/90;
    if (step<7) {
        if (pocket==PocketTool::Meal) {
            // Slow down before settling. Read each preview only once from the card.
            const int frame=step<3?int(step):step<5?3:4;
            if (frame!=mealFrame) {
                mealFrame=frame;
                const unsigned index=rollCount+frame;
                char name[desk_pack::TextBytes];
                const auto count=desk_pack::info.meals;
                updateLabel(rollTitle,count && desk_pack::caption(index%count,name)?name:meals[index%mealCount]);
            }
        }
        if (pagePet) lv_obj_set_y(pagePet,96-(int)(step*(6-step)*2));
        else { showDie(0,1+step%6); showDie(1,6-step%6); }
        return;
    }
    rolling=false;
    if (pagePet) { lv_obj_set_y(pagePet,96); pet_player::set(pet_player::Speaking); }
    lv_label_set_text_fmt(rollTag,"第 %u 次",++rollCount);
    updateLabel(lv_obj_get_child(rollButton,0),"再来一次");
    switch (pocket) {
        case PocketTool::Task: {
            int candidates[8], n=0;
            for (uint32_t i=0;i<tasks.count;++i)
                if (!tasks.items[i].done) candidates[n++]=i;
            if (!n) {
                pickId=0;
                updateLabel(rollTitle,"待办已清空");
                updateLabel(rollDetail,"去任务页添加一件小事吧。");
            } else {
                lastChoice=chooseOther(n);
                const auto &task=tasks.items[candidates[lastChoice]];
                pickId=task.id;
                updateLabel(rollTitle,task.title);
                lv_label_set_text_fmt(rollDetail,"%d 件待办  /  专注 %u 分钟",n,(unsigned)task.minutes);
            }
            updateLabel(lv_obj_get_child(pickButton,0),timer.active() ? "返回专注" : pickId ? "开始专注" : "查看任务");
            hideWhen(pickButton,false);
            break;
        }
        case PocketTool::Meal: {
            updateLabel(rollTag,"今天就吃");
            updateLabel(lv_obj_get_child(rollButton,0),"换一份");
            pet_player::hop();
            if (desk_pack::info.meals) {
                lastChoice=chooseOther(desk_pack::info.meals);
                char name[desk_pack::TextBytes];
                if (desk_pack::caption(lastChoice,name)) {
                    updateLabel(rollTitle,name);
                    updateLabel(rollDetail,"不合口味？再摇一次。");
                    break;
                }
            }
            lastChoice=chooseOther(mealCount);
            updateLabel(rollTitle,meals[lastChoice]);
            updateLabel(rollDetail,"不合口味？再摇一次。");
            break;
        }
        case PocketTool::Answer: {
            static const char *const answers[]={"先做最小的一步。","你已经有答案了。","把问题倒过来想。","明早再看一遍。",
                "问问那个了解你的人。","允许自己改变主意。","给它十分钟试试。","去窗边站一会儿。","少做一件事也可以。",
                "今天适合主动一点。","先把你的想法写下来。","想想你希望抽到哪句。"};
            lastChoice=chooseOther(sizeof(answers)/sizeof(answers[0]));
            lv_label_set_text_fmt(rollTag,"第 %02d 页",lastChoice+1);
            updateLabel(rollTitle,answers[lastChoice]);
            updateLabel(rollDetail,"下一页，也许有另一种想法。");
            break;
        }
        case PocketTool::Dice: {
            unsigned a=1+esp_random()%6,b=1+esp_random()%6;
            showDie(0,a); showDie(1,b);
            lv_label_set_text_fmt(rollTitle,"%u + %u = %u",a,b,a+b);
            updateLabel(rollDetail,a==b ? "两颗相同，掷出了对子!" : "两颗骰子的点数之和");
            break;
        }
        case PocketTool::Coin: {
            bool heads=esp_random()&1;
            updateLabel(rollTitle,heads ? "正面" : "反面");
            updateLabel(rollDetail,heads ? "选第一个方案。" : "选第二个方案。");
            break;
        }
        case PocketTool::Slip: break;
    }
}
static void toolPlayPage() {
    const auto &item=pocketEntries[(int)pocket];
    rolling=false; rollCount=0; lastChoice=-1;
    text(body,item.title,16,16,210,&qiye_label);
    styleButton(button("工具箱",232,6,108,44,navigate,Toolbox),ButtonTone::Ghost);
    styleButton(button("返回桌面",348,6,116,44,navigate,Home),ButtonTone::Ghost);
    auto card=panel(body,16,58,448,177,hero,18);
    if (pocket==PocketTool::Dice) {
        for (int i=0;i<2;++i) {
            auto die=panel(card,16+72*i,57,63,63,i ? 0xffb389 : 0xfff6e8,13);
            for (int j=0;j<9;++j)
                dicePips[i][j]=panel(die,9+18*(j%3),9+18*(j/3),9,9,0x241f1a,5);
            showDie(i,i ? 6 : 1);
        }
    } else {
        ring(card,16,19,138,0x493a31);
        petAt(53,96,pet_player::Idle);
    }
    rollTag=text(card,"栖页工具箱",171,24,267);
    rollTitle=singleLine(card,item.detail,171,70,267);
    lv_obj_set_style_text_font(rollTitle,&qiye_label,0);
    lv_obj_set_height(rollTitle,26);
    rollDetail=text(card,"左右摇两下，或点下方按钮。",171,120,270);
    if (pocket==PocketTool::Meal) {
        lv_label_set_long_mode(rollTitle,LV_LABEL_LONG_SCROLL);
        lv_obj_set_pos(rollTitle,171,65);
        panel(card,171,102,36,3,IndustrialOrange,2);
    }
    colorText(rollTag,0xffb389);
    colorText(rollTitle,HeroInk);
    colorText(rollDetail,HeroMuted);
    const bool task=pocket==PocketTool::Task;
    rollButton=button(item.action,16,250,task ? 216 : 448,52,rollTool,0,true);
    lv_obj_set_style_text_font(lv_obj_get_child(rollButton,0),&qiye_label,0);
    if (task) {
        pickButton=button("开始专注",244,250,220,52,acceptPick);
        hideWhen(pickButton,true);
        rollTool(nullptr);
    }
}

