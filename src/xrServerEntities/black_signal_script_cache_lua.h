#pragma once
#include "black_signal_script_cache.h"
#include "lua.hpp"
#include <atomic>
#include <chrono>

namespace black_signal
{
struct ScriptCacheStats
{
    std::atomic<std::uint64_t> requests{0},hits{0},fallbacks{0},dump_failures{0},
        source_us{0},bytecode_us{0};
};
inline int script_cache_writer(lua_State*,const void* data,std::size_t size,void* context)
{
    auto& bytes=*static_cast<CompiledScripts::Bytes*>(context);
    if(size>CompiledScripts::max_bytecode-bytes.size()) return 1;
    try
    {
        const auto* start=static_cast<const unsigned char*>(data);
        bytes.insert(bytes.end(),start,start+size);
        return 0;
    }
    catch(...) { return 1; } // Never unwind C++ exceptions through Lua's writer.
}

// Equivalent load-only operation: leaves one fresh function or the normal source
// error, and never executes a cached chunk. Namespace prelude is part of source.
inline int load_cached_script(CompiledScripts& cache,lua_State* state,const char* source,
    std::size_t size,const char* name,ScriptCacheStats& stats,lua_Writer writer=script_cache_writer)
{
    using Clock=std::chrono::steady_clock;
    ++stats.requests;
    CompiledScripts::Bytes bytes;
    bool found=false;
    if(name && source)
    {
        try { found=cache.get(name,source,size,bytes); }
        catch(...) {} // Cache allocation must not prevent ordinary compilation.
    }
    if(found)
    {
        const int top=lua_gettop(state);
        const auto started=Clock::now();
        const int result=luaL_loadbuffer(state,reinterpret_cast<const char*>(bytes.data()),bytes.size(),name);
        stats.bytecode_us+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-started).count();
        if(!result) { ++stats.hits; return 0; }
        lua_settop(state,top); // Discard ONLY the failed cache load's error.
        ++stats.fallbacks;
        try { cache.erase(name); } catch(...) {}
    }
    const auto started=Clock::now();
    const int result=luaL_loadbuffer(state,source,size,name);
    stats.source_us+=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-started).count();
    if(!result && name && source && size<=CompiledScripts::max_source)
    {
        bytes.clear();
        const int top=lua_gettop(state);
        const int dumped=lua_dump(state,writer,&bytes);
        lua_settop(state,top);
        if(dumped) ++stats.dump_failures;
        else
        {
            try { cache.put(name,source,size,std::move(bytes)); }
            catch(...) {} // Preserve the successfully compiled function.
        }
    }
    return result;
}
}
