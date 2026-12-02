#pragma once
#include "black_signal_frame_profile.h"

namespace black_signal
{
// Diagnostic-only inclusive intervals. Batch totals include small calls; only
// calls >=1ms produce named rows, capped per thread/frame to bound log overhead.
struct SlowBatch
{
    const char* name;
    bool enabled;
    u32 frame, precache;
    std::uint64_t count = 0, total = 0, maximum = 0;
    shared_str maximum_label;
    SlowBatch(const char* n, bool on) : name(n), enabled(on), frame(Device.dwFrame), precache(Device.dwPrecacheFrame) {}
    ~SlowBatch()
    {
        if (enabled && count)
            Msg("BS_SLOW_BATCH v=1 frame=%u precache=%u thread=%lu name=%s count=%llu total_us=%llu max_us=%llu max_label=%s",
                frame, precache, GetCurrentThreadId(), name,
                static_cast<unsigned long long>(count), static_cast<unsigned long long>(total),
                static_cast<unsigned long long>(maximum), maximum_label.size() ? maximum_label.c_str() : "unknown");
    }
};
class SlowScope
{
public:
    SlowScope(const char* stage, bool on, LPCSTR label = nullptr, SlowBatch* batch = nullptr,
        u32 type = 0, u32 id = 0) : stage_(stage), enabled_(on), batch_(batch),
        frame_(Device.dwFrame), precache_(Device.dwPrecacheFrame), type_(type), id_(id),
        label_(on ? label : nullptr), begin_(on ? profile_time_us() : 0) {}
    ~SlowScope()
    {
        if (!enabled_) return;
        const auto duration = profile_time_us() - begin_;
        if (batch_)
        {
            ++batch_->count; batch_->total += duration;
            if (duration > batch_->maximum) { batch_->maximum = duration; batch_->maximum_label = label_; }
        }
        if (duration < 1000) return;
        static thread_local u32 logged_frame = u32(-1);
        static thread_local u32 logged = 0;
        if (logged_frame != frame_) { logged_frame = frame_; logged = 0; }
        if (logged >= 64) return;
        ++logged;
        Msg("BS_SLOW_ITEM v=1 frame=%u precache=%u thread=%lu stage=%s type=%u id=%u label=%s duration_us=%llu",
            frame_, precache_, GetCurrentThreadId(), stage_, type_, id_,
            label_.size() ? label_.c_str() : "unknown", static_cast<unsigned long long>(duration));
    }
    void label(LPCSTR value) { if (enabled_) label_ = value; }
    SlowScope(const SlowScope&) = delete;
    SlowScope& operator=(const SlowScope&) = delete;
private:
    const char* stage_;
    bool enabled_;
    SlowBatch* batch_;
    u32 frame_, precache_, type_, id_;
    shared_str label_;
    std::uint64_t begin_;
};
}
