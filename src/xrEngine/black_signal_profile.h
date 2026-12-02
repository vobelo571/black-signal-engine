#pragma once

// Include after the engine's stdafx.h (Core and Msg must be declared).
#include "black_signal_load_trace.h"
#include <chrono>

namespace black_signal
{
inline bool profile_enabled()
{
    static const bool enabled = load_profile_requested(Core.Params);
    return enabled;
}

inline std::uint64_t profile_time_us()
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

// Named inclusive spans may overlap (parallel tasks and nested calls).
// Never sum them to obtain a total; use BS_LOAD or QA request/ready records.
class ProfileSpan
{
public:
    explicit ProfileSpan(const char* name) : name_(profile_enabled() ? name : nullptr),
        start_(name_ ? profile_time_us() : 0) {}
    ~ProfileSpan()
    {
        if (!name_) return;
        const auto end = profile_time_us();
        Msg("BS_SPAN v=1 name=%s begin_us=%llu duration_us=%llu", name_,
            static_cast<unsigned long long>(start_), static_cast<unsigned long long>(end - start_));
    }
    ProfileSpan(const ProfileSpan&) = delete;
    ProfileSpan& operator=(const ProfileSpan&) = delete;
private:
    const char* name_;
    std::uint64_t start_;
};
}
