#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <string>
struct { const char* Params = "-bs_frame_profile"; } Core;
static std::string last_message;
static unsigned messages = 0;
unsigned long GetCurrentThreadId() { return 42; }
void Msg(const char* format, ...)
{
    char text[1024]; va_list args; va_start(args, format);
    std::vsnprintf(text, sizeof(text), format, args); va_end(args);
    last_message = text; ++messages;
}
#include "../../src/xrEngine/black_signal_frame_profile.h"
int main()
{
    using namespace black_signal;
    assert(!frame_profile_requested(nullptr));
    assert(!frame_profile_requested(""));
    assert(frame_profile_requested("-bs_frame_profile"));
    assert(frame_profile_requested("app.exe -bs_frame_profile -bs_load_profile"));
    assert(frame_profile_requested("\t-bs_frame_profile\r\n"));
    assert(!frame_profile_requested("-bs_frame_profile_extra"));
    assert(!frame_profile_requested("path-bs_frame_profile"));
    assert(!frame_profile_requested("\"-bs_frame_profile\""));
    assert(!frame_profile_requested("\"C:\\folder -bs_frame_profile file\""));
    assert(!frame_profile_requested("-bs_load_profile"));
    assert(frame_profile_detail(1, 58));
    assert(frame_profile_detail(60, 0));
    assert(!frame_profile_detail(61, 0));
    { FrameScope scope("disabled", false, 1, 58); }
    assert(messages == 0);
    { FrameScope scope("test_scope", true, 123, 58); }
    assert(messages == 1);
    assert(last_message.find("BS_FRAME_SCOPE v=1 frame=123 precache=58 thread=42 name=test_scope") == 0);
    assert(last_message.find("duration_us=") != std::string::npos);
    std::puts("PASS: exact opt-in parsing, detail sampling, disabled scope and structured RAII output");
}
