#pragma once
#include "AgentCommand.h"

namespace voice_bridge {
constexpr uint32_t ReplyMs=45000, ConfirmMs=60000;
static uint32_t beat, since;
static unsigned id, used, count, samples, readyAudio;
static char packet[3072];
static uint8_t *audio;
static qiye::AgentCommand steps[4];
static bool waiting, received, interrupted, audioDropped;
static bool online(uint32_t now) { return beat && now-beat < 8500; }
static void reset(unsigned next=0) {
    id=next;
    used=count=samples=readyAudio=0;
    waiting=received=interrupted=audioDropped=false;
}
static int nibble(char c) {
    if (c>='0' && c<='9') return c-'0';
    return c>='a' && c<='f' ? c-'a'+10 : -1;
}
static void feed(const char *line, uint32_t now) {
    if (!strcmp(line,"@QV0")) {
        if (id && !online(now)) interrupted=true;
        beat=now;
        return;
    }
    unsigned key,offset;
    int pos=0;
    if (!id || interrupted || !online(now) || (waiting && now-since>=ReplyMs) ||
        sscanf(line+4,"|%8x|%u%n",&key,&offset,&pos)!=2 || key!=id) return;
    const char kind=line[3];
    if (kind=='2' || kind=='4') {
        const char *hex=line+4+pos;
        if (*hex!='|') return;
        ++hex;
        const bool sound=kind=='4';
        if ((sound && !audio) || (!sound && !waiting)) return;
        auto &size=sound ? samples : used;
        uint8_t *out=sound ? audio : reinterpret_cast<uint8_t*>(packet);
        const size_t len=strlen(hex);
        if (size!=offset || len%2 || size+len/2 > (sound ? 80000 : sizeof(packet))) {
            if (sound && !audioDropped) {
                audioDropped=true;
                Serial.printf("[VOICE] drop audio off=%u expected=%u len=%u\n",offset,size,unsigned(len));
            }
            return;
        }
        for (unsigned i=0; i<len; i+=2) {
            int high=nibble(hex[i]),low=nibble(hex[i+1]);
            if (high<0 || low<0) return;
            out[size++]=uint8_t(high*16+low);
        }
    } else if (kind=='3' && waiting && used==offset && used && !packet[used-1]) {
        unsigned n=0;
        for (const char *p=packet+strlen(packet)+1; p<packet+used; p+=strlen(p)+1) {
            if (n==4 || !steps[n].parse(p) || steps[n].id!=key) return;
            ++n;
        }
        count=n;
        waiting=false;
        received=true;
    } else if (kind=='5' && samples==offset) readyAudio=samples;
}
}
