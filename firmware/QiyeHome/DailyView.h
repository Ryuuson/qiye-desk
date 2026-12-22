// Included in desk_home after NotesView. All suggestions are read-only.
static time_t briefMinute;

static const qiye::Task *suggestTask(time_t now, const char *&reason) {
    const bool synced=board_clock::validEpoch(now);
    const uint32_t today=synced ? qiye::taskDateFromEpoch(now) : 0;
    const qiye::Task *best=nullptr;
    unsigned bestRank=99;
    uint64_t bestTime=0;
    for (unsigned i=0;i<tasks.count;++i) {
        const auto &t=tasks.items[i];
        if (t.done) continue;
        unsigned rank;
        uint64_t order=0;
        const char *why;
        if (timer.active() && timerTaskId==t.id) {
            rank=0; why="本轮专注";
        } else if (synced && t.reminderAt && t.reminderAt<=uint64_t(now)) {
            rank=1; why="提醒已到";
        } else if (synced && t.reminderPending() && t.reminderAt<=uint64_t(now)+3600) {
            rank=2; why="提醒临近"; order=t.reminderAt;
        } else if (synced && t.date && t.date<today) {
            rank=3; why="往日待办"; order=t.date;
        } else if (synced && t.date==today) {
            rank=4; why="今日安排";
        } else if (synced && t.date) {
            rank=6; why="提前准备"; order=t.date;
        } else {
            rank=5; why="先做短任务";
        }
        if (!best || rank<bestRank || (rank==bestRank &&
            (order<bestTime || (order==bestTime && t.minutes<best->minutes)))) {
            best=&t; bestRank=rank; bestTime=order; reason=why;
        }
    }
    return best;
}

static const qiye::note_store::Meta *nextMarkedNote(uint32_t today) {
    namespace ns=qiye::note_store;
    const ns::Meta *next=nullptr;
    if (!today || !ns::available()) return nullptr;
    for (unsigned i=0;i<ns::count();++i) {
        const auto &m=ns::at(i);
        if (m.day>=today && (!next || m.day<next->day)) next=&m;
    }
    return next;
}

static int daysUntilNote(uint32_t day,time_t now) {
    tm target{};
    target.tm_year=int(day/10000)-1900;
    target.tm_mon=int(day/100%100)-1;
    target.tm_mday=day%100;
    target.tm_hour=12;
    target.tm_isdst=-1;
    return int(localDay(mktime(&target)))-int(localDay(now));
}

static void briefCard(int y,const char *caption,const char *value,const char *detail,
                      lv_event_cb_t callback,intptr_t id) {
    auto row=panel(body,16,y,448,72,paper,15,true);
    lv_obj_add_flag(row,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(row,lv_color_hex(surface),LV_STATE_PRESSED);
    lv_obj_add_event_cb(row,callback,LV_EVENT_CLICKED,reinterpret_cast<void *>(id));
    colorText(text(row,caption,15,10,130),signal);
    colorText(text(row,detail,144,10,273),muted);
    singleLine(row,value,15,39,389);
    arrow(row,415,26);
}

static void briefPage() {
    const time_t now=time(nullptr);
    briefMinute=now/60;
    tm local{};
    const bool valid=board_clock::validEpoch(now) && localtime_r(&now,&local);
    const bool evening=valid && (local.tm_hour>=18 || local.tm_hour<6);
    const auto summary=dailyBrief(now);
    text(body,evening?"晚间复盘":valid && local.tm_hour<12?"晨间简报":"今日概览",
         16,15,114,&qiye_label);
    const auto &job=workbench::current;
    auto pc=text(body,!workbench::online(millis())?"本机模式":job.state==2?"电脑等你确认":
                 job.state==1?"电脑任务进行中":"电脑已连接",139,16,198);
    colorText(pc,muted);
    pageBack("助手",AgentPage);

    char title[96],detail[96];
    auto top=panel(body,16,54,448,96,hero,16);
    lv_obj_add_flag(top,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(top,navigate,LV_EVENT_CLICKED,reinterpret_cast<void *>(PetProfile));
    pagePet=lv_image_create(top);
    lv_obj_set_pos(pagePet,5,3);
    lv_image_set_scale(pagePet,208);
    pet_player::attach(pagePet,evening?pet_player::Sleep:pet_player::Listening);
    if (valid) {
        const unsigned yesterday=focusWeek.secondsOn(localDay(now)-1)/60;
        if (evening && summary.minutes!=yesterday) {
            const bool more=summary.minutes>yesterday;
            snprintf(title,sizeof(title),"专注 %u 分钟 · 比昨天%s %u 分",summary.minutes,
                     more?"多":"少",more?summary.minutes-yesterday:yesterday-summary.minutes);
        } else snprintf(title,sizeof(title),"今天专注 %u 分钟 · 昨天 %u 分钟",summary.minutes,yesterday);
        if (summary.next) {
            char hhmm[8];
            formatReminder(summary.next,hhmm,sizeof(hhmm),"%H:%M");
            snprintf(detail,sizeof(detail),"待办 %u · 今日待提醒 %u · 下次 %s",summary.pending,summary.reminders,hhmm);
        } else snprintf(detail,sizeof(detail),"待办 %u 项 · 今日暂无后续提醒",summary.pending);
    } else {
        snprintf(title,sizeof(title),"待办 %u 项",summary.pending);
        strcpy(detail,"校时后显示专注对比和日期");
    }
    colorText(text(top,title,101,10,340),HeroInk);
    colorText(text(top,detail,101,38,340),HeroMuted);
    snprintf(detail,sizeof(detail),"%s · 见面 %u 天   查看成长",memory.bond(),unsigned(memory.days));
    colorText(text(top,detail,101,65,340),0xff995c);

    const char *why="";
    const auto *choice=suggestTask(now,why);
    if (choice) {
        snprintf(detail,sizeof(detail),"%s · %u 分钟",why,unsigned(choice->minutes));
        if (timer.active() && choice->id==timerTaskId)
            briefCard(158,"本轮专注",choice->title,"查看计时",navigate,Focus);
        else briefCard(158,evening?"接下来":"建议先做",choice->title,detail,editTask,choice->id);
    } else {
        briefCard(158,"任务清单",tasks.count?"待办都完成啦，休息一下吧":"还没有待办，点这里安排",
                  "查看任务",navigate,Tasks);
    }
    const auto *note=nextMarkedNote(valid?qiye::taskDateFromEpoch(now):0);
    if (!valid) {
        briefCard(238,"重要日期","点这里校准时间","未校时",openClockSettings,0);
    } else if (note) {
        const int days=daysUntilNote(note->day,now);
        if (days==0) strcpy(detail,"就是今天");
        else snprintf(detail,sizeof(detail),"还有 %d 天 · %u 月 %u 日",days,
                      unsigned(note->day/100%100),unsigned(note->day%100));
        briefCard(238,"重要日期",note->title,detail,[](lv_event_t *e){
            noteSelectedId=eventValue(e);
            noteOpen(Brief);
        },note->id);
    } else {
        briefCard(238,"重要日期",qiye::note_store::available()?"给便签标记日期，在这里查看倒数":"插入 TF 卡后可保存便签",
                  "我的便签",[](lv_event_t *){noteOpen(Brief);},0);
    }
}
