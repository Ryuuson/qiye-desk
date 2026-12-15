#include "../QiyeHome/Workbench.h"
#include <assert.h>
static qiye::TaskBook tasks;
static qiye::FocusTimer timer;
static bool save(const qiye::TaskBook &value) { tasks = value; return true; }

// Run the same serial decoder and task/timer operations as the screen, without flash.
int main() {
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        for (char *p = line; *p; ++p) workbench::feed(*p, 500);
        auto &cmd = workbench::pendingCommand;
        if (!cmd.id) return 1;
        const char *status = cmd.apply(tasks, timer, 1704067200u, 500, save);
        if (!strcmp(status, "ok") && cmd.op == 'A') {
            const auto &task = tasks.items[tasks.count - 1];
            assert(!strcmp(task.title, cmd.title) && task.reminderAt == cmd.due && tasks.valid());
        }
        if (!strcmp(status, "ok") && cmd.op == 'F')
            assert(timer.active() && timer.remaining == cmd.minutes * 60000);
        printf("@QA1|%08x|%s\n", cmd.id, status);
        fflush(stdout);
        cmd.id = 0;
    }
}
