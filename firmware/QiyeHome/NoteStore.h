#pragma once
// Note storage on the TF card. One file per note, written through a temporary
// file so a power cut never damages the previous content. The list only reads
// each header; the question and body are loaded on demand.
#include <Arduino.h>
#include <SD_MMC.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include "TaskBook.h"

namespace qiye {
namespace note_store {

constexpr uint32_t MaxNotes = 48;
constexpr size_t TitleBytes = 96;
constexpr size_t QuestionBytes = 512;
constexpr size_t BodyBytes = 4096;
constexpr size_t HeaderBytes = 384;

enum class Kind : uint8_t { AiAnswer = 0, Voice = 1, Manual = 2 };

struct Meta {
    uint32_t id = 0;
    uint32_t turn = 0;      // voice turn that produced the note; 0 when not from a turn
    uint32_t day = 0;       // scheduledDay, same encoding as Task::date (YYYYMMDD); 0 = none
    uint64_t created = 0;
    uint64_t updated = 0;
    Kind kind = Kind::Manual;
    bool edited = false;
    uint16_t questionBytes = 0;
    uint16_t bodyBytes = 0;
    char title[TitleBytes + 1] = {};
};

static const char *const Directory = "/qiye/notes";
static bool ready = false;
static uint32_t revision = 0;
static uint32_t total = 0;
static uint32_t nextId = 1;
static Meta metas[MaxNotes];
static char failure[72] = {};

// Keep the string inside a UTF-8 character boundary.
inline size_t clip(const char *text, size_t limit) {
    if (!text) return 0;
    size_t length = strnlen(text, limit);
    if (length == limit)
        while (length && (uint8_t(text[length]) & 0xc0) == 0x80) --length;
    return length;
}

inline void copyClipped(char *target, size_t size, const char *text) {
    const size_t length = clip(text, size - 1);
    memcpy(target, text, length);
    target[length] = '\0';
}

// A title is the first line of the question, or of the body when there is none.
inline void deriveTitle(char *target, size_t size, const char *question, const char *body) {
    const char *source = question && *question ? question : body;
    if (!source) { target[0] = '\0'; return; }
    size_t length = 0;
    while (source[length] && source[length] != '\n' && length < size - 1) ++length;
    while (length && (source[length - 1] == '\r' || source[length - 1] == ' ')) --length;
    length = clip(source, length);
    for (size_t i = 0; i < length; ++i)
        target[i] = uint8_t(source[i]) < 0x20 ? ' ' : source[i];
    target[length] = '\0';
}

inline void pathFor(char *buffer, size_t size, uint32_t id, const char *suffix) {
    snprintf(buffer, size, "%s/n%lu.%s", Directory, static_cast<unsigned long>(id), suffix);
}

inline void fail(const char *reason) {
    strlcpy(failure, reason, sizeof(failure));
    Serial.printf("[NOTE] %s\n", reason);
}

inline const char *error() { return failure; }
inline bool available() { return ready; }
inline uint32_t count() { return total; }
inline uint32_t revisionNow() { return revision; }
inline const Meta &at(uint32_t index) { return metas[index]; }

inline int find(uint32_t id) {
    for (uint32_t i = 0; i < total; ++i) if (metas[i].id == id) return static_cast<int>(i);
    return -1;
}

inline int findTurn(uint32_t turn, Kind kind) {
    if (!turn) return -1;
    for (uint32_t i = 0; i < total; ++i)
        if (metas[i].turn == turn && metas[i].kind == kind) return static_cast<int>(i);
    return -1;
}

// Reads a header block and fills the metadata without touching the body.
static bool parseHeader(File &file, Meta &meta) {
    uint8_t raw[HeaderBytes];
    const size_t got = file.read(raw, sizeof(raw));
    if (got < 24 || memcmp(raw, "QIYE-NOTE 1\n", 12)) return false;
    char line[40];
    bool hasTitle = false;
    size_t cursor = 12, titleBytes = 0;
    while (cursor < got) {
        size_t length = 0;
        while (cursor < got && raw[cursor] != '\n') {
            if (length + 1 < sizeof(line)) line[length++] = char(raw[cursor]);
            ++cursor;
        }
        if (cursor >= got) break;
        ++cursor;
        line[length] = '\0';
        char *space = strchr(line, ' ');
        if (!space) continue;
        *space = '\0';
        const char *value = space + 1;
        if (!strcmp(line, "title")) {
            titleBytes = strtoul(value, nullptr, 10);
            hasTitle = true;
            break;
        }
        const unsigned long long number = strtoull(value, nullptr, 10);
        if (!strcmp(line, "id")) meta.id = uint32_t(number);
        else if (!strcmp(line, "kind")) meta.kind = static_cast<Kind>(number > 2 ? 2 : number);
        else if (!strcmp(line, "turn")) meta.turn = uint32_t(number);
        else if (!strcmp(line, "day")) meta.day = uint32_t(number);
        else if (!strcmp(line, "created")) meta.created = number;
        else if (!strcmp(line, "updated")) meta.updated = number;
        else if (!strcmp(line, "edited")) meta.edited = number != 0;
        else if (!strcmp(line, "qbytes")) meta.questionBytes = uint16_t(number);
        else if (!strcmp(line, "bbytes")) meta.bodyBytes = uint16_t(number);
    }
    if (!hasTitle || titleBytes > TitleBytes || meta.id == 0) return false;
    const size_t left = got - cursor;
    if (left <= titleBytes || raw[cursor+titleBytes]!='\n' ||
        meta.questionBytes>QuestionBytes || meta.bodyBytes>BodyBytes ||
        file.size()!=cursor+titleBytes+1+meta.questionBytes+meta.bodyBytes) return false;
    if (!file.seek(cursor+titleBytes+1)) return false;
    memcpy(meta.title, raw + cursor, titleBytes);
    meta.title[titleBytes] = '\0';
    if (!validTaskDate(meta.day)) meta.day = 0;
    return true;
}

static void remember(const Meta &meta) {
    if (total >= MaxNotes) return;
    metas[total++] = meta;
}

static void loadSequence() {
    char path[40];
    snprintf(path, sizeof(path), "%s/seq", Directory);
    nextId = 1;
    File file = SD_MMC.open(path, FILE_READ);
    if (!file) return;
    char text[16] = {};
    const size_t got = file.read(reinterpret_cast<uint8_t *>(text), sizeof(text) - 1);
    file.close();
    text[got] = '\0';
    const unsigned long value = strtoul(text, nullptr, 10);
    if (value >= 1 && value < 0xfffffff0ul) nextId = uint32_t(value);
}

static bool storeSequence(uint32_t value) {
    char path[40], temporary[44];
    snprintf(path, sizeof(path), "%s/seq", Directory);
    snprintf(temporary, sizeof(temporary), "%s/seq.tmp", Directory);
    File file = SD_MMC.open(temporary, FILE_WRITE);
    if (!file) return false;
    char text[16];
    const int length = snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(value));
    const bool written = file.write(reinterpret_cast<const uint8_t *>(text), size_t(length)) == size_t(length);
    file.close();
    if (!written) { SD_MMC.remove(temporary); return false; }
    SD_MMC.remove(path);
    return SD_MMC.rename(temporary, path);
}

// A leftover temporary file is either promoted (its note is gone) or dropped.
static void recover() {
    char path[48], temporary[52];
    File dir = SD_MMC.open(Directory);
    if (!dir) return;
    while (true) {
        File entry = dir.openNextFile();
        if (!entry) break;
        const char *name = entry.name();
        char copy[32] = {};
        strlcpy(copy, name, sizeof(copy));
        entry.close();
        const size_t length = strlen(copy);
        if (length < 6 || (strcmp(copy + length - 4, ".tmp") && strcmp(copy+length-4,".bak"))) continue;
        snprintf(temporary, sizeof(temporary), "%s/%s", Directory, copy);
        copy[length - 4] = '\0';
        snprintf(path, sizeof(path), "%s/%s", Directory, copy);
        if (SD_MMC.exists(path)) SD_MMC.remove(temporary);
        else if (!strcmp(copy,"seq")) SD_MMC.rename(temporary, path);
        else {
            File saved = SD_MMC.open(temporary, FILE_READ);
            Meta meta;
            const bool valid = saved && parseHeader(saved,meta);
            saved.close();
            if (valid) SD_MMC.rename(temporary,path);
        }
    }
    dir.close();
}

static void rescan() {
    total = 0;
    failure[0] = '\0';
    if (!ready) return;
    File dir = SD_MMC.open(Directory);
    if (!dir) { fail("无法打开便签目录"); return; }
    while (true) {
        File entry = dir.openNextFile();
        if (!entry) break;
        char name[32] = {};
        strlcpy(name, entry.name(), sizeof(name));
        const size_t length = strlen(name);
        if (length > 6 && !strcmp(name + length - 5, ".note") && name[0] == 'n') {
            Meta meta;
            if (parseHeader(entry, meta)) remember(meta);
        }
        entry.close();
    }
    dir.close();
    // Newest first; the id keeps the order stable for notes saved in one second.
    for (uint32_t i = 1; i < total; ++i) {
        Meta key = metas[i];
        int j = static_cast<int>(i) - 1;
        while (j >= 0 && (metas[j].created < key.created ||
                          (metas[j].created == key.created && metas[j].id < key.id))) {
            metas[j + 1] = metas[j];
            --j;
        }
        metas[j + 1] = key;
    }
    for (uint32_t i = 0; i < total; ++i)
        if (metas[i].id >= nextId) nextId = metas[i].id + 1;
}

inline bool begin(bool cardMounted) {
    ready = false;
    total = 0;
    nextId = 1;
    failure[0] = '\0';
    if (!cardMounted) { fail("未检测到 TF 卡"); return false; }
    if (!SD_MMC.exists("/qiye") && !SD_MMC.mkdir("/qiye")) { fail("无法创建 /qiye 目录"); return false; }
    if (!SD_MMC.exists(Directory) && !SD_MMC.mkdir(Directory)) { fail("无法创建便签目录"); return false; }
    ready = true;
    recover();
    loadSequence();
    rescan();
    ++revision;
    return true;
}

static bool writeNote(const Meta &meta, const char *question, const char *body) {
    if (!ready) { fail("未检测到 TF 卡"); return false; }
    if ((question && strlen(question)>QuestionBytes) || strlen(body)>BodyBytes) {
        fail("便签内容过长"); return false;
    }
    const size_t questionLength = clip(question, QuestionBytes);
    const size_t bodyLength = clip(body, BodyBytes);
    char header[HeaderBytes];
    const int headerLength = snprintf(header, sizeof(header),
        "QIYE-NOTE 1\nid %lu\nkind %u\nturn %lu\nday %lu\ncreated %llu\nupdated %llu\nedited %u\n"
        "qbytes %u\nbbytes %u\ntitle %u\n",
        static_cast<unsigned long>(meta.id), static_cast<unsigned>(meta.kind),
        static_cast<unsigned long>(meta.turn), static_cast<unsigned long>(meta.day),
        static_cast<unsigned long long>(meta.created), static_cast<unsigned long long>(meta.updated),
        meta.edited ? 1u : 0u, static_cast<unsigned>(questionLength),
        static_cast<unsigned>(bodyLength), static_cast<unsigned>(strlen(meta.title)));
    if (headerLength <= 0 || size_t(headerLength) + strlen(meta.title) + 1 > sizeof(header)) {
        fail("便签头部长度超出限制");
        return false;
    }
    const size_t expected = size_t(headerLength) + strlen(meta.title) + 1 + questionLength + bodyLength;
    char path[48], temporary[52];
    pathFor(path, sizeof(path), meta.id, "note");
    pathFor(temporary, sizeof(temporary), meta.id, "note.tmp");
    File file = SD_MMC.open(temporary, FILE_WRITE);
    if (!file) { fail("无法写入 TF 卡"); return false; }
    bool written = file.write(reinterpret_cast<const uint8_t *>(header), size_t(headerLength)) == size_t(headerLength);
    written = written && file.write(reinterpret_cast<const uint8_t *>(meta.title), strlen(meta.title)) == strlen(meta.title);
    const uint8_t newline = '\n';
    written = written && file.write(&newline, 1) == 1;
    if (questionLength) written = written &&
        file.write(reinterpret_cast<const uint8_t *>(question), questionLength) == questionLength;
    if (bodyLength) written = written &&
        file.write(reinterpret_cast<const uint8_t *>(body), bodyLength) == bodyLength;
    file.close();
    if (!written) { SD_MMC.remove(temporary); fail("写入 TF 卡失败"); return false; }
    File check = SD_MMC.open(temporary, FILE_READ);
    const bool complete = check && check.size() == expected;
    if (check) check.close();
    if (!complete) { SD_MMC.remove(temporary); fail("写入校验失败"); return false; }
    char backup[52];
    pathFor(backup,sizeof(backup),meta.id,"note.bak");
    const bool replacing=SD_MMC.exists(path);
    if (replacing && !SD_MMC.rename(path,backup)) {
        SD_MMC.remove(temporary); fail("无法备份原便签"); return false;
    }
    if (!SD_MMC.rename(temporary,path)) {
        if (replacing) SD_MMC.rename(backup,path);
        SD_MMC.remove(temporary); fail("替换便签文件失败"); return false;
    }
    if (replacing) SD_MMC.remove(backup);
    failure[0] = '\0';
    return true;
}

inline bool create(Kind kind, const char *question, const char *body, uint32_t turn, uint32_t *id, const char *title=nullptr, uint32_t day=0) {
    if (!validTaskDate(day)) { fail("日期无效"); return false; }
    if (!ready) { fail("未检测到 TF 卡"); return false; }
    if (total >= MaxNotes) { fail("便签已满，请先删除"); return false; }
    if (nextId == 0xfffffffful) { fail("便签编号已用尽"); return false; }
    Meta meta;
    meta.id = nextId;
    meta.turn = turn;
    meta.day = day;
    meta.kind = kind;
    meta.created = meta.updated = static_cast<uint64_t>(time(nullptr));
    meta.questionBytes = uint16_t(clip(question, QuestionBytes));
    meta.bodyBytes = uint16_t(clip(body, BodyBytes));
    if (title && *title) copyClipped(meta.title,sizeof(meta.title),title);
    else deriveTitle(meta.title, sizeof(meta.title), question, body);
    if (!meta.title[0]) { fail("便签内容为空"); return false; }
    if (!writeNote(meta, question, body)) return false;
    nextId = meta.id + 1;
    storeSequence(nextId);
    for (uint32_t i=total;i>0;--i) metas[i]=metas[i-1];
    metas[0]=meta;
    ++total;
    ++revision;
    if (id) *id = meta.id;
    return true;
}

inline bool read(uint32_t id, String &question, String &body) {
    question = "";
    body = "";
    const int index = find(id);
    if (!ready || index < 0) return false;
    char path[48];
    pathFor(path, sizeof(path), id, "note");
    File file = SD_MMC.open(path, FILE_READ);
    if (!file) { fail("无法读取便签"); return false; }
    Meta meta;
    if (!parseHeader(file, meta)) { file.close(); fail("便签文件已损坏"); return false; }
    char chunk[256];
    auto load = [&](String &out, size_t length) {
        out.reserve(length);
        while (length) {
            const size_t n=length>sizeof(chunk)?sizeof(chunk):length;
            if (file.read(reinterpret_cast<uint8_t *>(chunk),n)!=n) return false;
            out.concat(chunk,n);
            length-=n;
        }
        return true;
    };
    if (!load(question,meta.questionBytes) || !load(body,meta.bodyBytes) ||
        question.length()!=meta.questionBytes || body.length()!=meta.bodyBytes) {
        fail("读取便签失败"); return false;
    }
    return true;
}

// Replaces the editable text and keeps the marked day and the creation time.
inline bool edit(uint32_t id, const char *title, const char *question, const char *body, const uint32_t *day=nullptr) {
    const int index = find(id);
    if (!ready || index < 0) { fail("便签不存在"); return false; }
    Meta meta = metas[index];
    if (day) {
        if (!validTaskDate(*day)) { fail("日期无效"); return false; }
        meta.day=*day;
    }
    meta.edited = true;
    meta.updated = static_cast<uint64_t>(time(nullptr));
    meta.questionBytes = uint16_t(clip(question, QuestionBytes));
    meta.bodyBytes = uint16_t(clip(body, BodyBytes));
    if (title && *title) {
        copyClipped(meta.title, sizeof(meta.title), title);
        for (char *p = meta.title; *p; ++p) if (uint8_t(*p) < 0x20) *p = ' ';
    } else {
        deriveTitle(meta.title, sizeof(meta.title), question, body);
    }
    if (!meta.title[0]) { fail("标题不能为空"); return false; }
    if (!writeNote(meta, question, body)) return false;
    metas[index] = meta;
    ++revision;
    return true;
}

inline bool setDay(uint32_t id, uint32_t day) {
    const int index = find(id);
    if (!ready || index < 0) { fail("便签不存在"); return false; }
    if (!validTaskDate(day)) { fail("日期无效"); return false; }
    Meta meta = metas[index];
    meta.day = day;
    meta.updated = static_cast<uint64_t>(time(nullptr));
    String question, body;
    if (!read(id, question, body)) return false;
    if (!writeNote(meta, question.c_str(), body.c_str())) return false;
    metas[index] = meta;
    ++revision;
    return true;
}

inline bool remove(uint32_t id) {
    const int index = find(id);
    if (!ready || index < 0) { fail("便签不存在"); return false; }
    char path[48];
    pathFor(path, sizeof(path), id, "note");
    if (!SD_MMC.remove(path)) { fail("删除失败"); return false; }
    for (uint32_t i = index; i + 1 < total; ++i) metas[i] = metas[i + 1];
    metas[--total] = Meta{};
    ++revision;
    return true;
}

inline bool hasDay(uint32_t day) {
    for (uint32_t i = 0; i < total; ++i) if (metas[i].day == day) return true;
    return false;
}

}
}
