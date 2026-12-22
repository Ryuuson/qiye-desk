// Inside pet_transfer. One short transaction per chunk keeps the display responsive.
namespace desk {
constexpr unsigned Chunk=40960;
static const char *live="/qiye/desk.qyp", *incoming="/qiye/desk.part";
static const char *previous="/qiye/desk-previous.qyp";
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
static void digest() {
    uint32_t crc=0;
    if (desk_pack::preview) {
        crc=esp_rom_crc32_le(0,desk_pack::preview,desk_pack::previewBytes);
    } else if (desk_pack::info.count) {
        File file=SD_MMC.open(live,FILE_READ);
        if (!file || !desk_pack::valid(desk_pack::info,file.size())) return fail("READ");
        uint8_t buffer[1024];
        for (size_t left=file.size();left;) {
            size_t n=file.read(buffer,min(left,sizeof(buffer)));
            if (!n) return fail("READ");
            crc=esp_rom_crc32_le(crc,buffer,n);
            left-=n;
        }
    }
    Serial.printf("@PET|DIGEST|%08x|%u\n",unsigned(crc),
                  pet_player::mounted && SD_MMC.exists(previous)?1u:0u);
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
        if (!SD_MMC.exists("/qiye") && !SD_MMC.mkdir("/qiye")) return abortUpload("ROOT");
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
// Keep older backups under their original random naming scheme.
static bool moveAside(const char *source,char (&path)[48]) {
    snprintf(path,sizeof(path),"/qiye/desk-%08x.qyp",esp_random());
    return !SD_MMC.exists(path) && SD_MMC.rename(source,path);
}
static void rollback() {
    reset();
    if (!pet_player::mounted) return fail("SD_NOT_MOUNTED");
    File file=SD_MMC.open(previous,FILE_READ);
    if (!file) return fail("NO_PREVIOUS");
    desk_pack::Header header{};
    if (file.read((uint8_t*)&header,sizeof(header))!=sizeof(header) ||
        !desk_pack::valid(header,file.size())) return fail("INVALID_PREVIOUS");
    file.close();
    char saved[48];
    bool old=SD_MMC.exists(live);
    if (old && !moveAside(live,saved)) return fail("BACKUP");
    if (!SD_MMC.rename(previous,live)) {
        if (old && !SD_MMC.rename(saved,live)) return fail("RESTORE_FAILED");
        return fail("RENAME");
    }
    desk_pack::load();
    desk_pack::changed=true;
    if (old && !SD_MMC.rename(saved,previous)) {
        Serial.printf("@PET|ERR|SWITCHED_BACKUP_AT|%s\n",saved);
        return;
    }
    info();
}
static void use() {
    if (!length || received!=length) return abortUpload("INCOMPLETE");
    const char *backupPath="-";
    if (memory) {
        desk_pack::load(nullptr,memory,length);
        memory=nullptr;
    } else {
        bool old=SD_MMC.exists(live);
        char archive[48]={};
        if (old) {
            if (SD_MMC.exists(previous) && !moveAside(previous,archive)) return abortUpload("BACKUP");
            if (!SD_MMC.rename(live,previous)) {
                if (*archive) SD_MMC.rename(archive,previous);
                return abortUpload("BACKUP");
            }
            backupPath=previous;
        }
        if (!SD_MMC.rename(incoming,live)) {
            if (old && !SD_MMC.rename(previous,live)) return abortUpload("RESTORE_FAILED");
            if (*archive) SD_MMC.rename(archive,previous);
            return abortUpload("RENAME");
        }
        desk_pack::load();
    }
    reset();
    desk_pack::changed=true;
    Serial.printf("@PET|APPLIED|%s\n",backupPath);
}
static void revert() {
    reset();
    desk_pack::load();
    desk_pack::changed=true;
    info();
}
}
