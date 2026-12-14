#include "../QiyeHome/TaskBook.h"
#include "../QiyeHome/ExperimentState.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main() {
    qiye::TaskBook tasks;
    assert(tasks.valid());
    assert(!tasks.put(0, "", 25));
    assert(!tasks.put(0, "Task", 0));
    assert(!tasks.put(0, "Task", 121));
    assert(tasks.put(0, "Read chapter one", 30));
    const uint32_t id = tasks.items[0].id;
    tasks.items[0].done = 1;
    assert(tasks.put(id, "Updated task", 120));
    assert(tasks.items[0].done == 1 && tasks.items[0].id == id);
    assert(!tasks.put(999, "Missing", 25));
    for (int i = 0; i < 7; ++i) assert(tasks.put(0, "Another task", 25));
    assert(!tasks.put(0, "Ninth task", 25));
    assert(tasks.erase(id));
    assert(tasks.find(id) == -1 && tasks.count == 7);
    assert(tasks.put(0, "Replacement", 25));
    assert(tasks.items[7].id > id && tasks.valid());
    char longTitle[100]; memset(longTitle, 'a', 99); longTitle[99] = 0;
    assert(!tasks.put(tasks.items[0].id, longTitle, 25));
    qiye::TaskBook restored; memcpy(&restored, &tasks, sizeof(tasks));
    assert(restored.valid());
    restored.items[1].id = restored.items[0].id;
    assert(!restored.valid());
    qiye::FocusTimer timer;
    timer.configure(7200000, false); timer.start(0); assert(timer.tick(7200000));
    qiye::SavedState saved; saved.record(timer); assert(saved.valid());
    puts("PASS task state: CRUD, stable IDs, edit preserves completion, capacity, bounds, corrupt snapshot, 120-minute history.");
}
