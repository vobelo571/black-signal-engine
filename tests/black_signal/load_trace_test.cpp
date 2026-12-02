#include "../../src/xrEngine/black_signal_load_trace.h"
#include <cassert>
#include <cstdio>
#include <vector>

int main()
{
    using namespace black_signal;
    assert(!load_profile_requested(nullptr));
    assert(!load_profile_requested(""));
    assert(load_profile_requested("game.exe -bs_load_profile -dbg"));
    assert(load_profile_requested("-bs_load_profile"));
    assert(load_profile_requested("\t-bs_load_profile\r\n"));
    assert(!load_profile_requested("game.exe -bs_load_profile_extra"));
    assert(!load_profile_requested("game.exe prefix-bs_load_profile"));
    assert(!load_profile_requested("\"c:/a -bs_load_profile folder/game.exe\" -dbg"));
    assert(load_profile_requested("\"c:/a game.exe\" -bs_load_profile"));

    LoadTrace trace;
    std::vector<LoadEvent> events;
    auto sink = [&](const LoadEvent& e) { events.push_back(e); };
    trace.stage(5, sink);
    trace.end(6, sink);
    assert(events.empty());
    trace.begin(100, sink);
    trace.begin(110, sink);
    trace.stage(150, sink);
    trace.end(170, sink); // Nested end must not close the outer cycle.
    assert(events.size() == 2);
    trace.stage(190, sink);
    trace.end(250, sink);
    assert(events.size() == 5);
    assert(events[0].kind == LoadEventKind::begin && events[0].cycle == 1);
    assert(events[1].phase == 0 && events[1].duration_us == 50);
    assert(events[2].phase == 1 && events[2].duration_us == 40);
    assert(events[3].phase == 2 && events[3].duration_us == 60);
    assert(events[4].kind == LoadEventKind::end && events[4].phase == 3);
    assert(events[4].duration_us == 150 && events[4].elapsed_us == 150);
    assert(events[1].duration_us + events[2].duration_us + events[3].duration_us == events[4].duration_us);

    events.clear();
    trace.begin(1000, sink);
    trace.end(1000, sink); // No stages and zero duration are valid.
    assert(events.size() == 3 && events[0].cycle == 2);
    assert(events[1].phase == 0 && events[1].duration_us == 0);
    assert(events[2].phase == 1 && events[2].elapsed_us == 0);
    trace.end(1001, sink); // Stray calls cannot corrupt the next cycle.
    trace.begin(2000, sink);
    trace.end(2001, sink);
    assert(events.size() == 6 && events[3].cycle == 3);
    assert(events[5].duration_us == 1);
    std::puts("Black Signal load trace: PASS");
}
