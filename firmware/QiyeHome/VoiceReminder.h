#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace qiye {

enum class ReminderParse { Unrelated, Invalid, Parsed };

struct SpokenReminder {
    char title[96] = {};
    uint32_t delaySeconds = 0;
};

namespace reminder_words {

inline const char *skipSpace(const char *text) {
    while (true) {
        if (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r') ++text;
        else if (strncmp(text, "　", 3) == 0) text += 3;
        else return text;
    }
}

// Vosk can split a spoken phrase anywhere between its characters.
inline bool take(const char *&text, const char *word) {
    const char *at = text;
    for (; *word; ++word, ++at) {
        at = skipSpace(at);
        if (*at != *word) return false;
    }
    text = at;
    return true;
}

inline const char *skipPause(const char *text) {
    const char *const marks[] = {"，", "。", "！", "？", "、", "：", ",", ".", "!", "?", ":"};
    while (true) {
        text = skipSpace(text);
        const char *at = text;
        for (const char *mark : marks) {
            if (take(at, mark)) break;
        }
        if (at == text) return text;
        text = at;
    }
}

inline bool readCount(const char *&text, uint32_t &count) {
    constexpr uint32_t maxCount = 7 * 24 * 60 * 60;
    text = skipSpace(text);
    if (*text >= '0' && *text <= '9') {
        do {
            count = count * 10 + (*text - '0');
            if (count > maxCount) return false;
            text = skipSpace(text + 1);
        } while (*text >= '0' && *text <= '9');
        return true;
    }

    const char *const digits[] = {"零", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
    const char *const places[] = {"千", "百", "十"};
    const int values[] = {1000, 100, 10};
    int previousPlace = 10000;
    int digit = -1;
    bool skippedPlace = false;
    while (true) {
        int next = -1;
        for (int i = 0; i < 10; ++i) {
            if (take(text, digits[i])) {
                next = i;
                break;
            }
        }
        if (next < 0 && take(text, "两")) next = 2;
        if (next < 0 && take(text, "〇")) next = 0;
        if (next >= 0) {
            if (digit >= 0) return false;
            if (next == 0) {
                if (!count || skippedPlace) return false;
                skippedPlace = true;
            } else {
                digit = next;
            }
            continue;
        }

        int place = 0;
        for (int i = 0; i < 3; ++i) {
            if (take(text, places[i])) {
                place = values[i];
                break;
            }
        }
        if (!place) break;
        if (place >= previousPlace || (digit < 0 && (place != 10 || count))) return false;
        if (count && (skippedPlace ? place >= previousPlace / 10 : place != previousPlace / 10)) return false;
        count += (digit < 0 ? 1 : digit) * place;
        previousPlace = place;
        digit = -1;
        skippedPlace = false;
    }
    if ((digit >= 0 && count && previousPlace > 10 && !skippedPlace) ||
        (digit < 0 && skippedPlace)) return false;
    if (digit >= 0) count += digit;
    return count > 0;
}

inline bool readDelaySuffix(const char *&text, uint32_t &multiplier) {
    const bool classifier = take(text, "个");
    if (take(text, "小时")) multiplier = 3600;
    else if (classifier) return false;
    else if (take(text, "分钟") || take(text, "分")) multiplier = 60;
    else if (take(text, "秒钟") || take(text, "秒")) multiplier = 1;
    else if (take(text, "天")) multiplier = 86400;
    else return false;

    return take(text, "以后") || take(text, "后");
}

inline bool readDelay(const char *&text, uint32_t &seconds) {
    uint32_t count = 0, multiplier = 0;
    if (!readCount(text, count) || count == 0 || !readDelaySuffix(text, multiplier) ||
        count > (7 * 86400u) / multiplier) return false;
    seconds = count * multiplier;
    return true;
}

// Identify explicit reminder commands even if the recognizer returned
// a vague duration such as "几分钟", so callers can ask for an exact time.
inline bool startsRelativeReminder(const char *text) {
    take(text, "在");
    uint32_t count = 0, multiplier = 0;
    if (!take(text, "几") && !readCount(text, count)) return false;
    if (!readDelaySuffix(text, multiplier)) return false;
    text = skipPause(text);
    return take(text, "提醒我");
}

template <size_t Capacity>
inline bool copyTitle(const char *text, char (&title)[Capacity]) {
    title[0] = '\0';
    text = skipPause(text);
    const char *end = text;
    for (const char *at = text; *at;) {
        const char *afterPause = skipPause(at);
        if (afterPause != at) at = afterPause;
        else end = ++at;
    }

    size_t used = 0;
    while (text < end) {
        const char *next = skipSpace(text);
        if (next != text) {
            // Remove the recognizer's spaces between Chinese words, preserving spaces in terms like "CS 101".
            if (static_cast<unsigned char>(text[-1]) < 0x80 || static_cast<unsigned char>(*next) < 0x80) {
                if (used == Capacity - 1) return false;
                title[used++] = ' ';
            }
            text = next;
        } else {
            if (used == Capacity - 1) return false;
            title[used++] = *text++;
        }
    }
    title[used] = '\0';
    return used != 0;
}

} // namespace reminder_words

inline ReminderParse parseSpokenReminder(const char *text, SpokenReminder &out) {
    using namespace reminder_words;
    const char *at = skipPause(text);
    take(at, "请");
    take(at, "帮我");
    const bool reminderFirst = take(at, "提醒我");
    take(at, "在");

    SpokenReminder candidate;
    if (readDelay(at, candidate.delaySeconds)) {
        at = skipPause(at);
        if ((reminderFirst || take(at, "提醒我")) && copyTitle(at, candidate.title)) {
            out = candidate;
            return ReminderParse::Parsed;
        }
    }
    for (const char *word = text; *word; ++word) {
        if (take(word, "提醒")) return ReminderParse::Invalid;
    }
    return ReminderParse::Unrelated;
}

} // namespace qiye
