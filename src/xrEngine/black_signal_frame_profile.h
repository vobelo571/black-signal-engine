#pragma once
#include "black_signal_profile.h"

namespace black_signal
{
// Separate diagnostic opt-in: never enabled merely by load profiling.
inline bool frame_profile_requested(const char* args)
{
    if (!args) return false;
    const char* flag = "-bs_frame_profile";
    const auto length = std::strlen(flag);
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    bool quoted = false;
    for (const char* p = args; *p; ++p)
    {
        if (*p == '"') quoted = !quoted;
        if (!quoted && (p == args || space(p[-1])) && std::strncmp(p, flag, length) == 0 &&
            (p[length] == 0 || space(p[length]))) return true;
    }
    return false;
}
inline bool frame_profile_enabled()
{
    static const bool enabled = frame_profile_requested(Core.Params);
    return enabled;
}
inline bool frame_profile_detail(std::uint32_t frame, std::uint32_t precache)
{
    return frame_profile_enabled() && (precache != 0 || frame % 60 == 0);
}
// Inclusive CPU wall span; nested spans and parallel tasks MUST NOT be summed.
// IDs snapshot the caller's frame, not the frame on another worker at completion.
class FrameScope
{
public:
    FrameScope(const char* name, bool enabled, std::uint32_t frame, std::uint32_t precache)
        : name_(enabled ? name : nullptr), frame_(frame), precache_(precache),
          begin_(name_ ? profile_time_us() : 0) {}
    ~FrameScope()
    {
        if (!name_) return;
        const auto end = profile_time_us();
        Msg("BS_FRAME_SCOPE v=1 frame=%u precache=%u thread=%lu name=%s begin_us=%llu duration_us=%llu",
            frame_, precache_, GetCurrentThreadId(), name_,
            static_cast<unsigned long long>(begin_), static_cast<unsigned long long>(end - begin_));
    }
    FrameScope(const FrameScope&) = delete;
    FrameScope& operator=(const FrameScope&) = delete;
private:
    const char* name_;
    std::uint32_t frame_, precache_;
    std::uint64_t begin_;
};
}
