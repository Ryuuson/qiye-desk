// Inside pet_transfer. Reuse the existing USB chunk receiver for TF font install.
// Requires pet_transfer::fail/receive/Block and QiyeFont.h from PetTransfer.h.
#pragma once

namespace font_transfer {
constexpr unsigned Chunk = 40960;
static const char *folder = "/qiye/fonts";
static const char *live = "/qiye/fonts/qiye_cn.qfont";
static const char *staging = "/qiye/fonts/qiye_cn.part";
static const char *backup = "/qiye/fonts/qiye_cn.bak";
static uint32_t expectedSize, expectedCrc, received, totalCrc;
static bool changed = false;

inline void reset() {
    expectedSize = expectedCrc = received = totalCrc = 0;
}

inline void start(const char *args) {
    unsigned size, crc;
    if (sscanf(args, "%u|%x", &size, &crc) != 2 || size < 96 || size > 2 * 1024 * 1024)
        return fail("FONT_SIZE");
    if (!pet_player::mounted) return fail("SD_NOT_MOUNTED");
    if (!SD_MMC.exists("/qiye") && !SD_MMC.mkdir("/qiye")) return fail("ROOT");
    if (!SD_MMC.exists(folder) && !SD_MMC.mkdir(folder)) return fail("FONT_DIR");
    File file = SD_MMC.open(staging, FILE_WRITE);
    if (!file) return fail("STAGE");
    file.close();
    reset();
    expectedSize = size;
    expectedCrc = crc;
    Serial.printf("@PET|READY|%u|%u\n", Block, Chunk);
}

inline void part(const char *args) {
    unsigned pos, len, crc;
    if (sscanf(args, "%u|%u|%x", &pos, &len, &crc) != 3 || pos != received || !len ||
        len > Chunk || len > expectedSize - received)
        return fail("FONT_PART");
    auto data = static_cast<uint8_t *>(ps_malloc(len));
    if (!data) return fail("PSRAM");
    bool ok = receive(data, len);
    if (ok && esp_rom_crc32_le(0, data, len) != crc) ok = false;
    if (ok) {
        File file = SD_MMC.open(staging, FILE_APPEND);
        ok = file && file.write(data, len) == len;
        file.close();
    }
    if (!ok) {
        free(data);
        return fail("FONT_PART");
    }
    totalCrc = esp_rom_crc32_le(totalCrc, data, len);
    received += len;
    free(data);
    Serial.printf("@PET|OK|%u\n", received);
}

inline void use() {
    if (!expectedSize || received != expectedSize) return fail("FONT_INCOMPLETE");
    if (totalCrc != expectedCrc) return fail("FONT_CRC");
    File file = SD_MMC.open(staging, FILE_READ);
    const bool staged = file && file.size() == expectedSize;
    if (file) file.close();
    if (!staged) return fail("FONT_SIZE");
    if (SD_MMC.exists(backup)) SD_MMC.remove(backup);
    const bool old = SD_MMC.exists(live);
    if (old && !SD_MMC.rename(live, backup)) return fail("FONT_BACKUP");
    if (!SD_MMC.rename(staging, live)) {
        if (old) SD_MMC.rename(backup, live);
        return fail("FONT_RENAME");
    }
    if (!qiye_font::reload()) {
        SD_MMC.remove(live);
        if (old) SD_MMC.rename(backup, live);
        qiye_font::reload();
        return fail("FONT_LOAD");
    }
    if (old) SD_MMC.remove(backup);
    const uint32_t size = expectedSize;
    reset();
    changed = true;
    Serial.printf("@PET|FONT|1|%u\n", unsigned(size));
}

inline bool takeChanged() {
    const bool value = changed;
    changed = false;
    return value;
}
}
