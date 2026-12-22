#pragma once
#include "TaskBook.h"
#include "ExperimentState.h"

namespace qiye {
// ASCII USB frame. Hex keeps UTF-8 titles and frame delimiters separate.
struct AgentCommand {
    unsigned id = 0;
    char op = 0;
    unsigned minutes = 0, due = 0;
    char title[sizeof(Task::title)] = {};

    bool parse(const char *line) {
        int offset = 0;
        if (sscanf(line, "@QA|%8x|%c|%3u|%10u|%n", &id, &op, &minutes, &due, &offset) != 4 ||
            !offset || !id || minutes > 120) return false;
        const char *hex = line + offset;
        const size_t len = strlen(hex);
        if (len % 2 || len >= sizeof(title) * 2 || strspn(hex,"0123456789abcdef") != len) return false;
        for (size_t i = 0; i < len / 2; ++i) {
            unsigned byte;
            if (sscanf(hex + i*2, "%2x", &byte) != 1 || byte < 32 || byte == 127) return false;
            title[i] = char(byte);
        }
        title[len / 2] = 0;
        if (op == 'F') return minutes && !due && !len;
        if (op == 'P' || op == 'R') return !minutes && !due && !len;
        return op == 'A' && minutes && len;
    }

    const char *apply(TaskBook &book, FocusTimer &clock, uint32_t now, uint32_t tick,
                      bool (*save)(const TaskBook &)) const {
        if (op == 'F') {
            if (!clock.configure(minutes * 60000u, false)) return "active";
            clock.start(tick);
        } else if (op == 'P') {
            if (clock.state != TimerState::Running) return "not_running";
            clock.pause();
        } else if (op == 'R') {
            if (clock.state != TimerState::Paused) return "not_paused";
            clock.start(tick);
        } else if (op == 'A') {
            if (due && (!now || due <= now || due >= 4102444800u)) return "time";
            auto candidate = book;
            if (!candidate.put(0, title, minutes)) return "full";
            if (due) candidate.setReminder(candidate.items[candidate.count-1].id, due);
            if (!save(candidate)) return "storage";
        } else return "invalid";
        return "ok";
    }
};
}
