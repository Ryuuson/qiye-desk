#pragma once
#include "PetPlayer.h"
#include "DeskPack.h"
#include "QiyeFont.h"
#include <esp_random.h>
#include <esp_rom_crc.h>

// Only the main loop accesses the card. Paths are fixed here, never supplied by USB.
namespace pet_transfer {
static const char *docs[] = {"format.json", "LICENSE.txt", "SOURCE.txt"};
static char stage[40], backup[40];
static uint8_t counts[6];
static unsigned nextFile, total;
constexpr unsigned Block = 2048;

inline void fail(const char *why) {
    total = 0;
    Serial.printf("@PET|ERR|%s\n", why);
}

inline void info() {
    Serial.printf("@PET|INFO|%llu|%u", pet_player::mounted ? SD_MMC.cardSize() : 0ULL,
                  pet_player::buffer != nullptr ? 1U : 0U);
    for (auto count : pet_player::counts) Serial.printf("|%u", count);
    Serial.println();
}

inline void start(const char *args) {
    if (!pet_player::mounted) return fail("SD_NOT_MOUNTED");
    unsigned n[6];
    if (sscanf(args, "%u,%u,%u,%u,%u,%u", n,n+1,n+2,n+3,n+4,n+5) != 6)
        return fail("COUNTS");
    total = 3;
    nextFile = 0;
    for (int i=0; i<6; ++i) {
        if (n[i] < 1 || n[i] > 60) return fail("COUNTS");
        counts[i] = n[i];
        total += n[i];
    }
    const unsigned id = esp_random();
    snprintf(stage, sizeof(stage), "/qiye/new-%08x", id);
    snprintf(backup, sizeof(backup), "/qiye/old-%08x", id);
    if (!SD_MMC.exists("/qiye") && !SD_MMC.mkdir("/qiye")) return fail("ROOT");
    if (SD_MMC.exists(stage) || SD_MMC.exists(backup) || !SD_MMC.mkdir(stage))
        return fail("STAGE");
    for (auto name : pet_player::names) {
        char path[64];
        snprintf(path, sizeof(path), "%s/%s", stage, name);
        if (!SD_MMC.mkdir(path)) return fail("STATE_DIR");
    }
    Serial.printf("@PET|READY|%u|%s\n", Block, stage);
}

// One acknowledged block at a time so the HWCDC receive queue cannot overflow.
inline bool receive(uint8_t *bytes, unsigned len) {
    for (unsigned pos=0; pos<len;) {
        const unsigned end = pos + min(Block, len-pos);
        Serial.printf("@PET|NEXT|%u\n", pos);
        const uint32_t startTime = millis();
        while (pos < end) {
            pos += Serial.read(bytes+pos, end-pos);
            if (pos == end) break;
            if (millis() - startTime > 1800) return false;
            delay(1);
        }
    }
    return true;
}

inline void put(const char *args) {
    unsigned index, len, crc;
    if (sscanf(args,"%u|%u|%x",&index,&len,&crc)!=3 || index!=nextFile || index>=total)
        return fail("ORDER");
    char path[80];
    if (index < total-3) {
        if (len != pet_player::FrameBytes) return fail("FRAME_SIZE");
        unsigned state=0, number=index;
        while (number >= counts[state]) number -= counts[state++];
        snprintf(path,sizeof(path),"%s/%s/%02u.rgba",stage,pet_player::names[state],number);
    } else {
        if (!len || len>4096) return fail("DOC_SIZE");
        snprintf(path,sizeof(path),"%s/%s",stage,docs[index-(total-3)]);
    }
    auto data = (uint8_t *)ps_malloc(len);
    if (!data) return fail("PSRAM");
    if (!receive(data,len)) {
        free(data);
        return fail("USB_TIMEOUT");
    }
    File file=SD_MMC.open(path, FILE_WRITE);
    bool written = file && file.write(data,len)==len;
    file.close();
    if (written) {
        file=SD_MMC.open(path, FILE_READ);
        written = file && file.size()==len && file.read(data,len)==len &&
                  esp_rom_crc32_le(0,data,len)==crc;
        file.close();
    }
    free(data);
    if (!written) return fail("WRITE_OR_CRC");
    ++nextFile;
    Serial.printf("@PET|OK|%u\n",index);
}

inline void apply() {
    if (!total || nextFile!=total) return fail("INCOMPLETE");
    const char *live = "/qiye/pet";
    bool old = SD_MMC.exists(live);
    if (old && !SD_MMC.rename(live,backup)) return fail("BACKUP");
    if (!SD_MMC.rename(stage,live)) {
        if (old && !SD_MMC.rename(backup,live)) return fail("RESTORE_FAILED");
        return fail("RENAME");
    }
    total=0;
    pet_player::reload();
    Serial.printf("@PET|APPLIED|%s\n",old ? backup : "-");
}

#include "DeskTransfer.h"
#include "FontTransfer.h"
inline void command(const char *line) {
    if (!strcmp(line,"INFO")) info();
    else if (!strncmp(line,"BEGIN|",6)) start(line+6);
    else if (!strncmp(line,"FILE|",5)) put(line+5);
    else if (!strcmp(line,"APPLY")) apply();
    else if (!strncmp(line,"DESK|",5)) desk::start(line+5);
    else if (!strncmp(line,"PART|",5)) desk::part(line+5);
    else if (!strcmp(line,"USE")) desk::use();
    else if (!strcmp(line,"REVERT")) desk::revert();
    else if (!strcmp(line,"PACK")) desk::info();
    else if (!strcmp(line,"DIGEST")) desk::digest();
    else if (!strcmp(line,"ROLLBACK")) desk::rollback();
    else if (!strncmp(line,"FONT|",5)) font_transfer::start(line+5);
    else if (!strncmp(line,"FPART|",6)) font_transfer::part(line+6);
    else if (!strcmp(line,"FONTUSE")) font_transfer::use();
    else fail("COMMAND");
}
}
