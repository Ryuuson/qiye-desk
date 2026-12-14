// Inside pet_transfer. One short transaction per chunk keeps the display responsive.
namespace desk {
constexpr unsigned Chunk=40960;
static const char *live="/qiye/desk.qyp", *incoming="/qiye/desk.part";
static unsigned length,received;
static uint8_t *memory;
static void reset() {
    free(memory);
    memory=nullptr;
    length=received=0;
}
static void abortUpload(const char *why) {
    reset();
    fail(why);
}
static void info() {
    const auto &h=desk_pack::info;
    Serial.printf("@PET|PACK|%u|%u|%u|%u|%u\n",h.count,h.cover,h.meals,h.slips,desk_pack::preview?1u:0u);
}
static void start(const char *args) {
    reset();
    unsigned preview;
    if (sscanf(args,"%u|%u",&length,&preview)!=2 || length<sizeof(desk_pack::Header))
        return abortUpload("SIZE");
    if (preview) {
        memory=(uint8_t*)ps_malloc(length);
        if (!memory) return abortUpload("PREVIEW_PSRAM");
    } else {
        if (!pet_player::mounted) return abortUpload("SD_NOT_MOUNTED");
        File temp=SD_MMC.open(incoming,FILE_WRITE);
        if (!temp) return abortUpload("STAGE");
        temp.close();
    }
    Serial.printf("@PET|READY|%u|%u\n",Block,Chunk);
}
static void part(const char *args) {
    unsigned pos,len,crc;
    if (sscanf(args,"%u|%u|%x",&pos,&len,&crc)!=3 || pos!=received || !len ||
        len>Chunk || len>length-received) return abortUpload("PART");
    auto data=memory ? memory+pos : (uint8_t*)ps_malloc(len);
    if (!data) return abortUpload("PSRAM");
    bool ok=receive(data,len);
    if (!memory && ok) {
        File file=SD_MMC.open(incoming,FILE_APPEND);
        ok=file && file.write(data,len)==len;
        file.close();
        file=SD_MMC.open(incoming,FILE_READ);
        ok=ok && file && file.seek(pos) && file.read(data,len)==len;
        file.close();
    }
    ok=ok && esp_rom_crc32_le(0,data,len)==crc;
    if (!pos && ok) {
        desk_pack::Header header{};
        memcpy(&header,data,min(len,(unsigned)sizeof(header)));
        ok=len>=sizeof(header) && desk_pack::valid(header,length);
    }
    if (!memory) free(data);
    if (!ok) return abortUpload("TRANSFER_OR_CRC");
    received+=len;
    Serial.printf("@PET|OK|%u\n",received);
}
static void use() {
    if (!length || received!=length) return abortUpload("INCOMPLETE");
    char previous[48]="-";
    if (memory) {
        desk_pack::load(nullptr,memory,length);
        memory=nullptr;
    } else {
        bool old=SD_MMC.exists(live);
        if (old) {
            snprintf(previous,sizeof(previous),"/qiye/desk-%08x.qyp",esp_random());
            if (!SD_MMC.rename(live,previous)) return abortUpload("BACKUP");
        }
        if (!SD_MMC.rename(incoming,live)) {
            if (old) SD_MMC.rename(previous,live);
            return abortUpload("RENAME");
        }
        desk_pack::load();
    }
    reset();
    desk_pack::changed=true;
    Serial.printf("@PET|APPLIED|%s\n",previous);
}
static void revert() {
    reset();
    desk_pack::load();
    desk_pack::changed=true;
    info();
}
}
