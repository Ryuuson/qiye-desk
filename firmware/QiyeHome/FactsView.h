// Included inside desk_home. Quick taps and recognized LAN speech read the same facts.
using qiye::Fact;
struct Topic { const char *label, *question, *source; Page target; };
static constexpr Topic topics[]={
    {"今日专注","今天专注了多久？","专注记录",WeekView},
    {"待办事项","还有几件事没做？","任务清单",Tasks},
    {"奶蛙心情","今天心情怎么样？","相伴日记",PetProfile},
    {"电脑负载","电脑现在忙吗？","电脑助手",Workbench},
    {"任务进度","电脑任务完成了吗？","工作台",Workbench},
    {"杭州天气","杭州现在天气如何？","电脑助手",WeatherDetails},
    {"杭州今日预报","","",WeatherDetails},
    {"杭州明日预报","","",WeatherDetails},
    {"杭州后天预报","","",WeatherDetails}
};
static Fact topic=Fact::Focus;
static lv_obj_t *factResult, *factsShortcut;

static void readFact(Fact which, char (&out)[100]) {
    const auto now=time(nullptr);
    const auto &pc=workbench::current;
    const auto &w=workbench::weather;
    if ((which==Fact::Computer || which==Fact::Job) && !workbench::online(millis())) {
        strcpy(out,"电脑离线\n请连接并启动电脑助手");
        return;
    }
    switch (which) {
        case Fact::Focus: {
            if (!board_clock::validEpoch(now)) {
                strcpy(out,"请先校时，再看今日专注");
                break;
            }
            unsigned sec=focusWeek.secondsOn(localDay(now));
            char detail[48];
            if (timer.active()) {
                char remaining[8];
                timer.formatRemaining(remaining);
                snprintf(detail,sizeof(detail),"%s  %s",timer.state==qiye::TimerState::Paused ? "已暂停" : "本轮还剩",remaining);
            } else {
                unsigned week=0;
                for (unsigned i=0;i<7;++i) week+=focusWeek.secondsOn(localDay(now)-i);
                snprintf(detail,sizeof(detail),"近七天共 %u 分钟",week/60);
            }
            snprintf(out,sizeof(out),"今天 %u 分 %u 秒\n%s",sec/60,sec%60,detail);
            break;
        }
        case Fact::Tasks: {
            unsigned pending=0, alerts=0;
            for (unsigned i=0;i<tasks.count;++i) {
                const auto &task=tasks.items[i];
                if (task.done) continue;
                ++pending;
                alerts+=task.reminderPending();
            }
            if (pending) snprintf(out,sizeof(out),"还有 %u 件待办\n其中 %u 件设有提醒",pending,alerts);
            else strcpy(out,"待办都清空啦!");
            break;
        }
        case Fact::Pet:
            snprintf(out,sizeof(out),"奶蛙很%s，见面 %u 天\n连续相伴 %u 天",
                     memory.mood(now),unsigned(memory.days),memory.consecutive(now));
            break;
        case Fact::Computer:
            snprintf(out,sizeof(out),"CPU %u%%   内存 %u%%\n系统盘已用 %u%%",pc.cpu,pc.memory,pc.disk);
            break;
        case Fact::Job:
            if (pc.state) snprintf(out,sizeof(out),"%s  %s\n用时 %u 分 %u 秒",
                                   pc.source,pcStatus(pc.state,pc.source),pc.seconds/60,pc.seconds%60);
            else strcpy(out,"工作台没有任务上报");
            break;
        case Fact::Weather:
            if (w.code<0 || millis()-w.updated>=1800000) strcpy(out,"暂无杭州天气\n请连接电脑助手更新");
            else snprintf(out,sizeof(out),"杭州  %s  %d°C\n湿度 %d%%，%u 分钟前",sky(w.code),
                          w.temperature,w.humidity,unsigned((millis()-w.updated)/60000));
            break;
        case Fact::Today:
        case Fact::Tomorrow:
        case Fact::AfterTomorrow: {
            const unsigned offset=(int)which-(int)Fact::Today;
            auto day=workbench::forecast(localDay(now)+offset,millis());
            if (!day) strcpy(out,"暂无预报，请连接电脑助手");
            else {
                char chance[48]="暂无降水概率";
                if (day->probability>=0)
                    snprintf(chance,sizeof(chance),"最高降水概率 %d%%",day->probability);
                snprintf(out,sizeof(out),"%s  %d 至 %d°C\n%s",sky(day->code),day->low,day->high,chance);
            }
            break;
        }
        case Fact::None: break;
    }
}
static void updateFacts() {
    char reply[100];
    readFact(topic,reply);
    updateLabel(factResult,reply);
}
static void factsPage() {
    text(body,"查数据",16,14,165);
    styleButton(button("回到助手",226,6,114,44,navigate,Assistant),ButtonTone::Ghost);
    styleButton(button("返回桌面",348,6,116,44,navigate,Home),ButtonTone::Ghost);
    const auto &item=topics[(int)topic];
    auto card=panel(body,16,58,448,126,hero,16);
    colorText(text(card,item.question,20,14,290),0xffb389);
    factResult=text(card,"",20,49,287);
    colorText(factResult,HeroInk);
    lv_obj_set_style_text_line_space(factResult,5,0);
    auto source=text(card,item.source,309,17,119);
    lv_obj_set_style_text_align(source,LV_TEXT_ALIGN_CENTER,0);
    colorText(source,HeroMuted);
    button("查看详情",325,114,119,48,navigate,item.target);
    for (int i=0;i<6;++i) {
        auto tile=button(topics[i].label,16+152*(i%3),196+57*(i/3),144,50,[](lv_event_t *e){
            topic=static_cast<Fact>(eventValue(e));
            render();
        },i,i==(int)topic);
        lv_obj_set_style_radius(tile,13,0);
    }
    updateFacts();
}

static lv_obj_t *weatherNow, *weatherAge, *weatherRows[3][4];
static void updateWeatherPage() {
    const auto now=time(nullptr);
    const auto ticks=millis();
    const auto &w=workbench::weather;
    char buf[84];
    if (w.code>=0 && ticks-w.updated<1800000) {
        snprintf(buf,sizeof(buf),"现在  %s   %d°C     湿度 %d%%",sky(w.code),w.temperature,w.humidity);
        updateLabel(weatherNow,buf);
        const unsigned mins=(ticks-w.updated)/60000;
        if (mins) snprintf(buf,sizeof(buf),"%u 分钟前同步",mins);
        else strcpy(buf,"刚刚同步");
        updateLabel(weatherAge,buf);
    } else {
        updateLabel(weatherNow,"暂无实况，请启动电脑助手");
        updateLabel(weatherAge,"等待同步");
    }
    const char *names[]={"今天","明天","后天"};
    for (unsigned i=0;i<3;++i) {
        auto &row=weatherRows[i];
        time_t at=now+i*86400;
        tm date{};
        if (board_clock::validEpoch(now) && localtime_r(&at,&date))
            snprintf(buf,sizeof(buf),"%s %02d/%02d",names[i],date.tm_mon+1,date.tm_mday);
        else strcpy(buf,names[i]);
        updateLabel(row[0],buf);
        auto d=workbench::forecast(localDay(now)+i,ticks);
        updateLabel(row[1],d ? sky(d->code) : "--");
        if (d) snprintf(buf,sizeof(buf),"%d 至 %d°C",d->low,d->high);
        updateLabel(row[2],d ? buf : "--");
        if (d && d->probability>=0) snprintf(buf,sizeof(buf),"%d%%",d->probability);
        else strcpy(buf,"--");
        updateLabel(row[3],buf);
    }
}
static void weatherPage() {
    text(body,"杭州天气",16,15,182);
    styleButton(button("查数据",230,6,108,44,[](lv_event_t *){
        topic=Fact::Weather; page=Facts; render();
    }),ButtonTone::Ghost);
    styleButton(button("返回桌面",348,6,116,44,navigate,Home),ButtonTone::Ghost);
    auto current=panel(body,16,55,448,77,hero,16);
    weatherNow=text(current,"",18,12,400);
    colorText(weatherNow,HeroInk);
    colorText(text(current,"Open-Meteo",18,43,235),0xffb389);
    weatherAge=text(current,"",256,43,173);
    colorText(weatherAge,HeroMuted);
    lv_obj_set_style_text_align(weatherAge,LV_TEXT_ALIGN_RIGHT,0);
    const int x[]={26,149,211,333};
    const int widths[]={118,58,120,126};
    const char *columns[]={"日期","预报","气温","最高降水概率"};
    auto list=panel(body,16,174,448,132,paper,14);
    for (int c=0;c<4;++c) {
        colorText(text(body,columns[c],x[c],143,widths[c]),muted);
        for (int i=0;i<3;++i) {
            auto item=text(list,"",x[c]-16,10+i*44,widths[c]);
            weatherRows[i][c]=item;
            if (c==3) {
                lv_obj_set_style_text_align(item,LV_TEXT_ALIGN_CENTER,0);
                colorText(item,signal);
            }
        }
    }
    for (int i=1;i<=2;++i) panel(list,12,44*i,424,1,line,0);
    updateWeatherPage();
}
