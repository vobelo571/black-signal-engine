#pragma once
#include <cstddef>
#include <cstdint>

struct lua_State;
namespace black_signal
{
// Plain ABI boundary: callers may use the engine's no-exceptions build mode.
// Cache allocation, mutex RAII and all catches live in their isolated /EHsc TU.
struct ScriptCacheSnapshot
{
    std::uint64_t requests, hits, fallbacks, dump_failures;
    std::uint64_t source_us, bytecode_us, entries, payload_bytes;
};
bool script_cache_switch_requested(const char* args) noexcept;
int load_script_cached(lua_State* state, const char* source, std::size_t size, const char* name) noexcept;
ScriptCacheSnapshot script_cache_snapshot() noexcept;
}
