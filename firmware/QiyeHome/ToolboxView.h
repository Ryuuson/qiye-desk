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

static void enterTool(lv_event_t *e) {
    pocket = static_cast<PocketTool>(eventValue(e));
    page = pocket == PocketTool::Slip ? Fortune : ToolPlay;
    render();
}
static void toolboxPage() {
    text(body,"工具箱",16,15,175);
    if (desk_pack::info.count)
        styleButton(button("相册时钟",210,6,126,44,navigate,Album),ButtonTone::Ghost);
    styleButton(button("返回桌面",348,6,116,44,navigate,Home),ButtonTone::Ghost);
    for (int i=0; i<6; ++i) {
        const auto &item = pocketEntries[i];
        auto tile = button("",16+152*(i%3),58+115*(i/3),144,106,enterTool,i);
        lv_obj_set_style_bg_color(tile,lv_color_hex(i ? paper : hero),0);
        lv_obj_set_style_border_width(tile,0,0);
        lv_obj_set_style_radius(tile,16,0);
        auto num = text(tile,"",12,8,114);
        lv_label_set_text_fmt(num,"0%d",i+1);
        colorText(num,i ? signal : 0xffb389);
        colorText(text(tile,item.title,12,39,124),i ? ink : HeroInk);
        colorText(text(tile,item.detail,12,70,124),i ? muted : HeroMuted);
    }
    auto hint = text(body,"选好玩法后，点按或左右摇两下",0,285,480);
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
    if (pocket==PocketTool::Task) hideWhen(pickButton,true);
    if (pagePet) pet_player::set(pet_player::Thinking);
    updateLabel(rollTag,"摇一摇");
    updateLabel(rollTitle,pocket==PocketTool::Answer ? "翻页中..." : "马上揭晓...");
    updateLabel(rollDetail,"");
}
static void updateTool(uint32_t now) {
    if (!rolling) return;
    const unsigned step = (now-rollStart)/90;
    if (step<7) {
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
            if (desk_pack::info.meals) {
                lastChoice=chooseOther(desk_pack::info.meals);
                char name[desk_pack::TextBytes];
                if (desk_pack::caption(lastChoice,name)) {
                    updateLabel(rollTitle,"今天就吃");
                    lv_obj_set_y(rollTitle,55);
                    lv_obj_set_y(rollDetail,87);
                    updateLabel(rollDetail,name);
                    break;
                }
            }
            static const char *const meals[]={"番茄鸡蛋面","黄焖鸡米饭","牛肉粉","咖喱鸡排饭","麻辣烫","鲜肉小馄饨",
                "香菇滑鸡饭","素三鲜水饺","拌川","片儿川","豆腐煲","葱油拌面"};
            lastChoice=chooseOther(sizeof(meals)/sizeof(meals[0]));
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
    text(body,item.title,16,16,210);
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
    rollDetail=text(card,"左右摇两下，或点下方按钮。",171,120,270);
    colorText(rollTag,0xffb389);
    colorText(rollTitle,HeroInk);
    colorText(rollDetail,HeroMuted);
    const bool task=pocket==PocketTool::Task;
    rollButton=button(item.action,16,250,task ? 216 : 448,52,rollTool,0,true);
    if (task) {
        pickButton=button("开始专注",244,250,220,52,acceptPick);
        hideWhen(pickButton,true);
        rollTool(nullptr);
    }
}

