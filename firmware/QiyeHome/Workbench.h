#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "AgentCommand.h"
#include "VoiceBridge.h"

namespace workbench {
struct Snapshot {
    unsigned cpu, memory, disk, down, up, state, seconds;
    char source[25];
};
static Snapshot current{};
static uint32_t received;
// Keep only the latest status changes, even if the PC has gone idle or offline.
struct Event {
    uint32_t at;
    unsigned state, seconds;
    char source[25];
};
constexpr unsigned EventLimit = 5;
static Event recent[EventLimit];
static unsigned eventCount, unread;
static bool cueActive, recap, quiet, deferred;
static const char *quietReason;
static uint32_t cueSince, policyReceived;
static bool quietNow(uint32_t now) {
    return quiet && now - policyReceived < 6500;
}
static void setQuiet(bool value, uint32_t now) {
    quietReason = nullptr;
    if (!quietNow(now)) deferred = false;
    if (value) cueActive = false;
    else if (deferred && unread) {
        cueActive = recap = true;
        cueSince = now;
    }
    if (!value) deferred = false;
    quiet = value;
    policyReceived = now;
}
static bool showCue(uint32_t now, bool suppress) {
    if (suppress || now - cueSince >= 2200) cueActive = false;
    return cueActive;
}
static void noteChange(const Snapshot &s, uint32_t now) {
    // Repeated snapshots, including a USB reconnect, do not restart a cue.
    if (s.state == current.state && !strcmp(s.source, current.source)) return;
    if (s.state < 2) {
        if (!recap) cueActive = false;
        return;
    }
    recap = false;
    cueSince = now;
    cueActive = !quietNow(now);
    if (!cueActive) deferred = true;
    if (eventCount < EventLimit) ++eventCount;
    if (unread < EventLimit) ++unread;
    for (unsigned i = eventCount - 1; i > 0; --i) recent[i] = recent[i-1];
    recent[0] = {now, s.state, s.seconds, {}};
    strcpy(recent[0].source, s.source);
}
struct Weather {
    int temperature, humidity, code;
    uint32_t updated;
};
static Weather weather{0,0,-1,0};
struct Forecast {
    unsigned day;
    int low, high, probability, code;
    uint32_t updated;
};
static Forecast outlook[3];
static const Forecast *forecast(unsigned day,uint32_t now) {
    const auto &item=outlook[day%3];
    return day && item.day==day && now-item.updated<1800000 ? &item : nullptr;
}
enum CaptureRequest { None, Prompt, Baseline, Guided };
static CaptureRequest requestMotion;
static unsigned motionSetting;
static bool summaryRequested;
static qiye::AgentCommand pendingCommand;
static bool restRequested;
static uint32_t hostEpoch;
static uint32_t demoSeedEpoch;
static bool online(uint32_t now) {
    return current.source[0] && now - received < 6500;
}

// Only a standalone T outside a frame requests the existing speaker test.
static bool feed(char c, uint32_t now, void (*onPet)(const char *) = nullptr, void (*onTask)(const char *) = nullptr, void (*onAsr)(const char *) = nullptr) {
    static char line[288];
    static size_t used;
    static uint32_t last;
    if (now - last > 1000) used = 0;
    last = now;
    if (c == '@') used = 0;
    if (!used && c != '@') return c == 'T';
    if (c != '\n') {
        if (used < sizeof(line)) line[used++] = c;
        return false;
    }
    const size_t size = used;
    used = 0;
    if (size == sizeof(line)) return false;
    line[size] = 0;
    if (!strncmp(line,"@QV",3) && size>=4) {
        if(onAsr && (line[3]=='8' || line[3]=='9')) onAsr(line);
        else voice_bridge::feed(line,now);
        return false;
    }
    if (!strncmp(line, "@QA|", 4)) {
        qiye::AgentCommand command;
        if (!pendingCommand.id && command.parse(line)) pendingCommand = command;
        return false;
    }
    if (!strcmp(line,"@QM")) {
        summaryRequested = true;
        return false;
    }
    if (!strcmp(line,"@QR|30")) {
        restRequested = true;
        return false;
    }
    if (!strcmp(line,"@QF|0") || !strcmp(line,"@QF|1")) {
        setQuiet(line[4]=='1', now);
        return false;
    }
    // Optional description only. The existing QF policy controls suppression.
    if (!strncmp(line,"@QC|",4)) {
        if (!strcmp(line+4,"meeting")) quietReason="会议中";
        else if (!strcmp(line+4,"fullscreen")) quietReason="全屏中";
        else if (!strcmp(line+4,"idle")) quietReason="电脑空闲";
        else if (!strcmp(line+4,"returning")) quietReason="等待持续输入";
        return false;
    }
    if (onTask && !strncmp(line,"@QK|",4)) { onTask(line+4); return false; }
    if (onPet && !strncmp(line, "@PET|", 5)) {
        onPet(line + 5);
        return false;
    }
    if (!strcmp(line, "@IMU") || !strcmp(line,"@BASE") || !strcmp(line,"@GUIDE")) {
        requestMotion = line[1]=='I' ? Prompt : line[1]=='B' ? Baseline : Guided;
        return false;
    }
    Snapshot s{};
    int end = 0;
    unsigned epoch;
    if (sscanf(line,"@QT|%10u%n",&epoch,&end)==1 && end==(int)size) {
        hostEpoch = epoch;
        return false;
    }
    if (sscanf(line,"@QD|%10u%n",&epoch,&end)==1 && end==(int)size) {
        demoSeedEpoch = epoch;
        return false;
    }
    int temp,humidity,code;
    if (sscanf(line,"@HZ|%3d|%3d|%2d%n",&temp,&humidity,&code,&end)==3 &&
        end==(int)size && temp>=-60 && temp<=60 && humidity>=0 && humidity<=100 && code>=0) {
        weather={temp,humidity,code,now};
        return false;
    }
    Forecast item{};
    if (sscanf(line,"@HD|%6u|%3d|%3d|%3d|%2d%n",&item.day,&item.low,&item.high,
               &item.probability,&item.code,&end)==5 && end==int(size)) {
        item.updated=now;
        outlook[item.day%3]=item;
        return false;
    }
    unsigned mg,dps;
    if (sscanf(line,"@CAL|%3u|%3u%n",&mg,&dps,&end)==2 && end==(int)size &&
        mg>=45 && mg<=500 && dps>=10 && dps<=180) {
        motionSetting=(mg<<16)|dps;
        return false;
    }
    if (sscanf(line, "@QY1|%3u|%3u|%3u|%9u|%9u|%1u|%9u|%24[A-Za-z0-9 ._-]%n",
               &s.cpu, &s.memory, &s.disk, &s.down, &s.up, &s.state, &s.seconds,
               s.source, &end) == 8 && end == (int)size && s.cpu <= 100 &&
        s.memory <= 100 && s.disk <= 100 && s.state <= 4) {
        noteChange(s, now);
        current = s;
        received = now;
    }
    return false;
}
}
