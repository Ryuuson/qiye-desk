#pragma once
#include <stdint.h>
#include <string.h>

namespace qiye {
struct TaskV1 {
    uint32_t id = 0;
    uint32_t minutes = 25;
    uint32_t done = 0;
    char title[96] = {};
};
struct Task : TaskV1 {
    uint64_t reminderAt = 0;
    bool reminderFired = false;

    bool reminderPending() const { return !done && reminderAt && !reminderFired; }
    bool reminderDue(uint64_t now) const { return reminderPending() && reminderAt <= now; }
};

template <typename T>
static bool validTasks(uint32_t count, uint32_t nextId, const T (&items)[8]) {
    if (count > 8 || nextId == 0) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const TaskV1 &t = items[i];
        if (!t.id || t.id >= nextId || !t.title[0] || !memchr(t.title, 0, sizeof(t.title)) ||
            t.minutes < 1 || t.minutes > 120 || t.done > 1) return false;
        for (uint32_t j = 0; j < i; ++j) if (items[j].id == t.id) return false;
    }
    return true;
}

// Layout of the original "tasks" Preferences blob.
struct TaskBookV1 {
    uint32_t version = 1;
    uint32_t count = 0;
    uint32_t nextId = 1;
    TaskV1 items[8] = {};

    bool valid() const { return version == 1 && validTasks(count, nextId, items); }
};
static_assert(sizeof(TaskBookV1) == 876, "legacy task book format changed");

struct TaskBook {
    uint32_t version = 2;
    uint32_t count = 0;
    uint32_t nextId = 1;
    Task items[8] = {};

    bool valid() const { return version == 2 && validTasks(count, nextId, items); }

    bool migrate(const TaskBookV1 &old) {
        if (!old.valid()) return false;
        *this = TaskBook{};
        count = old.count;
        nextId = old.nextId;
        for (uint32_t i = 0; i < count; ++i) {
            static_cast<TaskV1 &>(items[i]) = old.items[i];
        }
        return true;
    }
    int find(uint32_t id) const {
        for (uint32_t i = 0; i < count; ++i) if (items[i].id == id) return i;
        return -1;
    }
    bool put(uint32_t id, const char *title, uint32_t minutes) {
        const size_t length = strlen(title);
        if (!length || length >= sizeof(Task::title) || minutes < 1 || minutes > 120) return false;
        int index = find(id);
        if (id && index < 0) return false;
        if (!id) {
            if (count == 8 || nextId == UINT32_MAX) return false;
            index = count++;
            items[index] = Task{};
            items[index].id = nextId++;
        }
        memcpy(items[index].title, title, length + 1);
        items[index].minutes = minutes;
        return true;
    }
    bool setReminder(uint32_t id, uint64_t at) {
        const int index = find(id);
        if (index < 0) return false;
        Task &task = items[index];
        if (task.reminderAt != at) {
            task.reminderAt = at;
            task.reminderFired = false;
        }
        return true;
    }
    bool erase(uint32_t id) {
        const int index = find(id);
        if (index < 0) return false;
        for (uint32_t i = index; i + 1 < count; ++i) items[i] = items[i + 1];
        items[--count] = Task{};
        return true;
    }
};
}
