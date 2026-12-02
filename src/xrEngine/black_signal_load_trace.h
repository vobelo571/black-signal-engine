#pragma once

#include <cstdint>
#include <cstring>

namespace black_signal
{
// Core.Params contains the command line in lower case. Match a complete,
// unquoted switch, never a similarly named switch or a substring of a path.
inline bool load_profile_requested(const char* args)
{
    if (!args)
        return false;
    const char* flag = "-bs_load_profile";
    const auto length = std::strlen(flag);
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    bool quoted = false;
    for (const char* p = args; *p; ++p)
    {
        if (*p == '"')
            quoted = !quoted;
        if (!quoted && (p == args || space(p[-1])) &&
            std::strncmp(p, flag, length) == 0 && (p[length] == 0 || space(p[length])))
            return true;
    }
    return false;
}

enum class LoadEventKind { begin, phase, end };

struct LoadEvent
{
    LoadEventKind kind;
    std::uint64_t cycle;
    std::uint64_t phase;
    std::uint64_t duration_us;
    std::uint64_t elapsed_us;
};

// Caller serializes access and supplies monotonic timestamps in microseconds.
// Intervals partition the entire outermost LoadBegin/LoadEnd cycle, including
// startup before the first LoadStage and the tail after the last LoadStage.
class LoadTrace
{
public:
    template <class Sink> void begin(std::uint64_t now, Sink&& sink)
    {
        if (depth_++ != 0)
            return;
        ++cycle_;
        phase_ = 0;
        started_ = boundary_ = now;
        sink(LoadEvent{LoadEventKind::begin, cycle_, 0, 0, 0});
    }

    template <class Sink> void stage(std::uint64_t now, Sink&& sink)
    {
        if (depth_ == 0)
            return;
        emit_phase(now, sink);
    }

    template <class Sink> void end(std::uint64_t now, Sink&& sink)
    {
        if (depth_ == 0 || --depth_ != 0)
            return;
        emit_phase(now, sink);
        sink(LoadEvent{LoadEventKind::end, cycle_, phase_, now - started_, now - started_});
    }

private:
    template <class Sink> void emit_phase(std::uint64_t now, Sink& sink)
    {
        sink(LoadEvent{LoadEventKind::phase, cycle_, phase_++, now - boundary_, now - started_});
        boundary_ = now;
    }

    std::uint64_t depth_ = 0;
    std::uint64_t cycle_ = 0;
    std::uint64_t phase_ = 0;
    std::uint64_t started_ = 0;
    std::uint64_t boundary_ = 0;
};
}
