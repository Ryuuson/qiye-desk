#pragma once
#include <cwchar>
#include <cassert>
constexpr int MALLOC_CAP_SPIRAM=1, MALLOC_CAP_8BIT=2;
void *heap_caps_malloc(size_t n,int){ return std::malloc(n); }
constexpr int FILE_READ=0;
static bool withCard;
static bool shortRead;
static bool frog;
static FILE* openResource(const char* name){
    std::wstring path=frog ? L"../assets/pet/naifrog/TF卡资源" : L"../TF卡资源";
    while(*name) path+=*name++;
    return _wfopen(path.c_str(),L"rb");
}
struct File {
    FILE *f;
    ~File(){if(f)fclose(f);}
    operator bool()const{return f;}
    size_t size(){fseek(f,0,SEEK_END);const auto bytes=ftell(f);rewind(f);return bytes;}
    size_t read(uint8_t *buf,size_t n){return fread(buf,1,n-shortRead,f);}
};
struct {
    bool setPins(int clk,int cmd,int d0){return clk==11 && cmd==10 && d0==9;}
    bool begin(const char*,bool oneBit,bool format,int){assert(oneBit && !format);return withCard;}
    bool exists(const char *p){File f{openResource(p)};return f;}
    File open(const char *p,int mode){assert(mode==FILE_READ);return File{openResource(p)};}
} SD_MMC;
