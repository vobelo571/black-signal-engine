// Intentionally no pch_script.h, stdafx.h, xrCore or engine headers. This small
// standard-C++/Lua translation unit owns /EHsc unwinding for the optional cache;
// the rest of the engine keeps its original exception prohibition.
#include "black_signal_script_cache_api.h"
#include "black_signal_script_cache_lua.h"

namespace black_signal
{
namespace
{
CompiledScripts& compiled_scripts()
{
    static CompiledScripts cache;
    return cache;
}
ScriptCacheStats& script_stats()
{
    static ScriptCacheStats stats;
    return stats;
}
}
bool script_cache_switch_requested(const char* args) noexcept
{
    return script_cache_requested(args);
}
int load_script_cached(lua_State* state, const char* source, std::size_t size, const char* name) noexcept
{
    const int top = lua_gettop(state);
    try { return load_cached_script(compiled_scripts(), state, source, size, name, script_stats()); }
    catch (...)
    {
        // Also contain failures during lazy cache construction. Nothing from
        // this optional optimization may unwind into the no-exceptions caller.
        lua_settop(state, top);
        return luaL_loadbuffer(state, source, size, name);
    }
}
ScriptCacheSnapshot script_cache_snapshot() noexcept
{
    try
    {
        auto& stats = script_stats();
        auto& cache = compiled_scripts();
        return ScriptCacheSnapshot{stats.requests.load(), stats.hits.load(), stats.fallbacks.load(),
            stats.dump_failures.load(), stats.source_us.load(), stats.bytecode_us.load(),
            cache.size(), cache.bytes()};
    }
    catch (...) { return {}; }
}
}
