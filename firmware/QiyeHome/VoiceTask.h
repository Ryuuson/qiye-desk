#pragma once
#include "TaskBook.h"
#include "VoiceReminder.h"

namespace qiye {

enum class VoiceTaskAction { None, Invalid, Add, AddReminder, Rename, Reschedule, ClearReminder,
                            SetDuration, Complete, Reopen, Delete, InvalidReminder };

struct VoiceTask {
    VoiceTaskAction action = VoiceTaskAction::None;
    char title[sizeof(Task::title)] = {};
    char newTitle[sizeof(Task::title)] = {};
    uint32_t value = 0;
};

namespace voice_task_words {
using namespace reminder_words;

inline bool readTitle(const char *from, char (&title)[sizeof(Task::title)]) {
    if (!copyTitle(from, title)) return false;
    const char *closing = nullptr;
    const char *content = title;
    if (take(content, "“")) closing = "”";
    else if (take(content, "「")) closing = "」";
    else if (take(content, "\"")) closing = "\"";
    if (!closing) return true;
    const size_t length = strlen(content);
    const size_t suffix = strlen(closing);
    if (length <= suffix || strcmp(content + length - suffix, closing) != 0) return false;
    char inner[sizeof(Task::title)];
    memcpy(inner, content, length - suffix);
    inner[length - suffix] = '\0';
    return copyTitle(inner, title);
}

inline const char *split(const char *text, const char *marker, char (&title)[sizeof(Task::title)]) {
    for (const char *at = text; *at; ++at) {
        const char *after = at;
        if (!take(after, marker)) continue;
        char before[sizeof(Task::title)];
        const size_t length = at - text;
        if (length >= sizeof(before)) return nullptr;
        memcpy(before, text, length);
        before[length] = '\0';
        return readTitle(before, title) ? skipPause(after) : nullptr;
    }
    return nullptr;
}

inline bool sameTitle(const char *left, const char *right) {
    auto fold = [](unsigned char ch) { return ch >= 'A' && ch <= 'Z' ? ch + 'a' - 'A' : ch; };
    while (true) {
        left = skipSpace(left);
        right = skipSpace(right);
        if (fold(*left) != fold(*right)) return false;
        if (!*left) return true;
        ++left;
        ++right;
    }
}
} // namespace voice_task_words

inline VoiceTask parseVoiceTask(const char *text) {
    using namespace voice_task_words;
    using Action = VoiceTaskAction;
    const char *at = skipPause(text);
    if (take(at, "请")) at = skipPause(at);
    take(at, "帮我");
    at = skipPause(at);
    VoiceTask task;
    task.action = Action::Invalid;

    if (take(at, "新增任务") || take(at, "添加任务")) {
        if (readTitle(at, task.title)) task.action = Action::Add;
    } else if (take(at, "把") || take(at, "将")) {
        const char *value = split(at, "改名为", task.title);
        if (value) {
            if (readTitle(value, task.newTitle)) task.action = Action::Rename;
        } else if ((value = split(at, "的提醒改到", task.title))) {
            if (readDelay(value, task.value) && !*skipPause(value)) task.action = Action::Reschedule;
        } else if ((value = split(at, "的专注时长改成", task.title))) {
            if (readCount(value, task.value) && task.value <= 120 &&
                (take(value, "分钟") || take(value, "分")) && !*skipPause(value))
                task.action = Action::SetDuration;
        } else if ((value = split(at, "标记为完成", task.title)) && !*value) {
            task.action = Action::Complete;
        } else if (take(at, "任务")) {
            return task;
        } else {
            task.action = Action::None;
        }
    } else if (take(at, "标记完成") || take(at, "完成任务")) {
        if (readTitle(at, task.title)) task.action = Action::Complete;
    } else if (take(at, "删除任务")) {
        if (readTitle(at, task.title)) task.action = Action::Delete;
    } else if (take(at, "取消提醒")) {
        if (readTitle(at, task.title)) task.action = Action::ClearReminder;
    } else if (take(at, "取消完成") || take(at, "恢复任务")) {
        if (readTitle(at, task.title)) task.action = Action::Reopen;
    } else {
        const char *start = at;
        SpokenReminder reminder;
        if (parseSpokenReminder(at, reminder) == ReminderParse::Parsed) {
            memcpy(task.title, reminder.title, sizeof(task.title));
            task.value = reminder.delaySeconds;
            task.action = Action::AddReminder;
        } else if (take(start, "提醒我") || startsRelativeReminder(at)) {
            task.action = Action::InvalidReminder;
        } else {
            task.action = Action::None;
        }
    }
    return task;
}

// -1 is missing, -2 is an ambiguous task name. Select by ID once resolved.
inline int resolveVoiceTask(const TaskBook &book, const char *title) {
    int index = -1;
    for (uint32_t i = 0; i < book.count; ++i) {
        if (!voice_task_words::sameTitle(title, book.items[i].title)) continue;
        if (index >= 0) return -2;
        index = static_cast<int>(i);
    }
    return index;
}
} // namespace qiye
