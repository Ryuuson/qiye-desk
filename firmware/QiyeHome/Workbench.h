#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace workbench {
struct Snapshot {
    unsigned cpu, memory, disk, down, up, state, seconds;
    char source[25];
};
static Snapshot current{};
static uint32_t received;
// A repeated USB snapshot (including after a reconnect) is not a new request.
static bool waitingCue;
static uint32_t waitingSince;
static bool showWaitingCue(uint32_t now, bool suppress) {
    if (suppress || now-waitingSince >= 2200) waitingCue=false;
    return waitingCue;
}
struct Weather {
    int temperature, humidity, code;
    uint32_t updated;
};
static Weather weather{0,0,-1,0};
enum CaptureRequest { None, Prompt, Baseline, Guided };
static CaptureRequest requestMotion;
static unsigned motionSetting;
static bool online(uint32_t now) {
    return current.source[0] && now - received < 6500;
}

// Only a standalone T outside a frame requests the existing speaker test.
static bool feed(char c, uint32_t now, void (*onPet)(const char *) = nullptr) {
    static char line[96];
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
    int temp,humidity,code;
    if (sscanf(line,"@HZ|%3d|%3d|%2d%n",&temp,&humidity,&code,&end)==3 &&
        end==(int)size && temp>=-60 && temp<=60 && humidity>=0 && humidity<=100 && code>=0) {
        weather={temp,humidity,code,now};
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
        if (s.state != 2) waitingCue=false;
        else if (current.state != 2 || strcmp(current.source,s.source)!=0) {
            waitingCue=true;
            waitingSince=now;
        }
        current = s;
        received = now;
    }
    return false;
}
}
