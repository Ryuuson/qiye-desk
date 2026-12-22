#pragma once
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

// Built by desk_pack.py. The first 32 bytes index text slots and 480x320 RGB565 frames.
namespace desk_pack {
struct Header {
    char magic[4];
    uint32_t count, cover, meals, slips;
    uint32_t background, foreground, accent;
};
static_assert(sizeof(Header)==32, "QYP1 header size");
constexpr unsigned TextBytes=129, PhotoBytes=480*320*2;
static Header info{};
static const char *path;
static uint8_t *preview;
static unsigned previewBytes;
static bool changed;
static unsigned current=0;
static bool readAt(unsigned offset,void *data,size_t bytes) {
    if (preview) {
        if (offset>previewBytes || bytes>previewBytes-offset) return false;
        memcpy(data,preview+offset,bytes);
        return true;
    }
    FILE *file=fopen(path,"rb");
    if (!file) return false;
    bool ok=fseek(file,offset,SEEK_SET)==0 && fread(data,1,bytes,file)==bytes;
    fclose(file);
    return ok;
}
static bool valid(const Header &h, size_t size) {
    return !memcmp(h.magic,"QYP1",4) && h.cover<h.count &&
           sizeof(Header)+(uint64_t(h.meals)+h.slips)*TextBytes+uint64_t(h.count)*PhotoBytes==size;
}
static void load(const char *file="/sdcard/qiye/desk.qyp",uint8_t *data=nullptr,unsigned size=0) {
    free(preview);
    preview=data;
    previewBytes=size;
    path=file;
    if (!readAt(0,&info,sizeof(info)) || memcmp(info.magic,"QYP1",4) || info.cover>=info.count)
        info={};
    current=info.cover;
}
static bool photo(void *buffer, unsigned index) {
    return readAt(sizeof(Header)+(info.meals+info.slips)*TextBytes+index*PhotoBytes, buffer, PhotoBytes);
}
static bool caption(unsigned index,char (&text)[TextBytes]) {
    return readAt(sizeof(Header)+index*TextBytes,text,sizeof(text)) && text[0] && !text[TextBytes-1];
}
}
