#include "../../src/xrServerEntities/black_signal_script_cache_lua.h"
#include "../../src/xrServerEntities/black_signal_script_cache_api.h"
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <fstream>
#include <iterator>
#include <new>

// One-shot allocation fault injection exercises cache RAII with real C++ EH.
static thread_local bool fail_next_allocation=false;
void* operator new(std::size_t n)
{
    if(fail_next_allocation) { fail_next_allocation=false; throw std::bad_alloc(); }
    if(void* p=std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete[](void* p) noexcept { ::operator delete(p); }

using namespace black_signal;
static void check(bool ok,const char* what)
{ if(!ok) { std::fprintf(stderr,"FAIL %s\n",what); std::exit(1); } }
static lua_State* vm()
{ auto* L=luaL_newstate(); check(L!=nullptr,"create VM"); luaL_openlibs(L); return L; }
static int fail_writer(lua_State*,const void*,std::size_t,void*) { return 1; }
static int run(CompiledScripts& c,ScriptCacheStats& s,lua_State* L,const std::string& text,
    const char* name="@module",lua_Writer writer=script_cache_writer)
{
    const int top=lua_gettop(L);
    check(load_cached_script(c,L,text.data(),text.size(),name,s,writer)==0,"load source/cache");
    check(lua_gettop(L)==top+1 && lua_isfunction(L,-1),"load stack/function");
    lua_Debug debug;
    lua_pushvalue(L,-1); check(lua_getinfo(L,">S",&debug)!=0,"debug source");
    check(std::strcmp(debug.source,name)==0,"chunk identity");
    check(lua_pcall(L,0,1,0)==0,"execute");
    const int result=int(lua_tointeger(L,-1)); lua_pop(L,1);
    check(lua_gettop(L)==top,"balanced stack"); return result;
}
static void tests()
{
    check(script_cache_switch_requested("-bs_script_cache"),"isolated API switch");
    check(!script_cache_requested(nullptr),"null switch");
    check(script_cache_requested("game.exe -bs_script_cache -dbg"),"switch");
    check(!script_cache_requested("-bs_script_cache_extra"),"switch suffix");
    check(!script_cache_requested("\"c:/a -bs_script_cache dir/game.exe\""),"quoted path");
    check(!script_cache_requested("abc-bs_script_cache"),"switch prefix");
    CompiledScripts cache; ScriptCacheStats stats;
    lua_State* L=vm(); lua_pushliteral(L,"sentinel");
    const std::string counter="counter=(counter or 0)+1; return counter";
    check(run(cache,stats,L,counter)==1 && stats.hits==0,"first source compilation");
    check(run(cache,stats,L,counter)==2 && stats.hits==1,"warm function is freshly loaded");
    auto before_failure_hits=stats.hits.load();
    fail_next_allocation=true; // bytecode copy while get() holds its mutex
    check(run(cache,stats,L,counter)==3 && stats.hits==before_failure_hits,
        "cache get allocation failure falls back and unlocks");
    check(run(cache,stats,L,counter)==4 && stats.hits==before_failure_hits+1,
        "cache usable after allocation failure");
    lua_close(L); L=vm(); lua_pushliteral(L,"new sentinel");
    check(run(cache,stats,L,counter)==1 && stats.hits==3,"new VM has no old globals");
    check(std::strcmp(lua_tostring(L,1),"new sentinel")==0,"sentinel survives VM load");
    check(run(cache,stats,L,"return 11")==11,"change source");
    const auto hits=stats.hits.load();
    check(run(cache,stats,L,"return 22")==22 && stats.hits==hits,"equal-size source change invalidates");
    check(run(cache,stats,L,"return 22","@other")==22 && stats.hits==hits,"name change invalidates");
    std::string ns="local function script_name() return 'a' end local this={} a=this "
        "setmetatable(this,{__index=_G}) setfenv(1,this) local n=0 "
        "n=n+1; this.count=n; return n";
    check(run(cache,stats,L,ns,"@namespace")==1,"namespace source");
    check(run(cache,stats,L,ns,"@namespace")==1,"namespace fresh on hit");
    std::string ns2=ns; ns2.replace(ns2.find("a=this"),6,"b=this");
    auto old_hits=stats.hits.load();
    check(run(cache,stats,L,ns2,"@namespace")==1 && stats.hits==old_hits,"namespace prelude change");
    check(cache.put("@broken","return 7",8,{0,1,2,3}),"seed corrupt bytecode");
    check(run(cache,stats,L,"return 7","@broken")==7 && stats.fallbacks==1,"invalid-bytecode fallback");
    check(run(cache,stats,L,"return 9","@dump-failure",fail_writer)==9,"dump failure preserves function");
    CompiledScripts::Bytes bytes;
    check(stats.dump_failures==1 && !cache.get("@dump-failure","return 9",8,bytes),"dump failure not stored");
    const char* invalid="this is not valid lua !";
    const int top=lua_gettop(L);
    int direct=luaL_loadbuffer(L,invalid,std::strlen(invalid),"@bad");
    std::string error=lua_tostring(L,-1); lua_settop(L,top);
    int cached=load_cached_script(cache,L,invalid,std::strlen(invalid),"@bad",stats);
    check(direct==cached && lua_gettop(L)==top+1 && error==lua_tostring(L,-1),"syntax error/stack preserved");
    lua_settop(L,top);
    // Dump writer bound is fail-closed without passing exceptions across Lua.
    bytes.resize(CompiledScripts::max_bytecode);
    check(script_cache_writer(L,"x",1,&bytes)!=0,"bounded dump writer");
    lua_close(L);

    CompiledScripts small(32);
    check(small.put("a","source",6,{1,2,3}),"small a");
    check(small.put("b","source",6,{1,2,3}),"small b");
    check(small.get("a","source",6,bytes),"touch LRU");
    check(small.put("c","source",6,{1,2,3,4,5,6,7,8,9,10,11,12}),"evict LRU");
    check(small.get("a","source",6,bytes) && !small.get("b","source",6,bytes),"correct LRU victim");
    check(small.bytes()<=32 && !small.put("huge","source",6,CompiledScripts::Bytes(40)),"payload bound");
    CompiledScripts allocation_test;
    CompiledScripts::Bytes payload{1,2,3};
    bool caught=false; fail_next_allocation=true; // map node allocation under lock
    try { allocation_test.put("node","s",1,std::move(payload)); }
    catch(const std::bad_alloc&) { caught=true; }
    check(caught && allocation_test.bytes()==0 && allocation_test.size()==0,"put allocation failure accounting/unlock");
    check(allocation_test.put("node","s",1,{1}),"put after allocation failure");
    CompiledScripts entries;
    for(int i=0;i<4100;++i) check(entries.put(std::to_string(i).c_str(),"s",1,{1}),"insert bounded entries");
    check(entries.size()==4096 && !entries.get("0","s",1,bytes),"4096 cap");
    // Independent VMs may share inert bytecode, but never mutable VM state.
    CompiledScripts shared; ScriptCacheStats parallel_stats;
    auto worker=[&]() { auto* state=vm(); for(int i=0;i<50;++i)
        check(run(shared,parallel_stats,state,counter)==i+1,"independent concurrent VM"); lua_close(state); };
    std::thread a(worker),b(worker); a.join(); b.join();
    check(shared.size()==1 && parallel_stats.requests==100,"shared-cache concurrency");
    auto api_run=[&](lua_State* state)
    {
        lua_pushliteral(state,"api sentinel");
        check(load_script_cached(state,counter.data(),counter.size(),"@api")==0,"isolated API load");
        check(lua_gettop(state)==2 && lua_pcall(state,0,1,0)==0,"isolated API stack");
        int value=int(lua_tointeger(state,-1)); lua_settop(state,0); return value;
    };
    L=vm(); check(api_run(L)==1,"API prime"); lua_close(L);
    L=vm(); check(api_run(L)==1,"API fresh VM");
    fail_next_allocation=true;
    check(api_run(L)==2,"API allocation failure fallback/unwind");
    auto snapshot=script_cache_snapshot();
    check(snapshot.requests==3 && snapshot.hits==1 && snapshot.entries==1,"API POD snapshot");
    lua_close(L);
    std::puts("PASS real LuaJIT: VM isolation/source+name/prelude/stack/errors/dump-failure/corruption/LRU/payload+entry caps/concurrency/allocation-failure-unwind");
}
static void benchmark(const std::string& source,const char* label)
{
    auto* L=vm(); CompiledScripts cache; ScriptCacheStats stats;
    check(load_cached_script(cache,L,source.data(),source.size(),"@benchmark",stats)==0,"benchmark prime");
    lua_pop(L,1); // Compile only; never execute arbitrary game script fixtures.
    using Clock=std::chrono::steady_clock;
    const int repetitions=200;
    auto start=Clock::now();
    for(int i=0;i<repetitions;++i) { check(luaL_loadbuffer(L,source.data(),source.size(),"@benchmark")==0,"bench compile"); lua_pop(L,1); }
    auto direct=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    start=Clock::now();
    for(int i=0;i<repetitions;++i) { check(load_cached_script(cache,L,source.data(),source.size(),"@benchmark",stats)==0,"bench load"); lua_pop(L,1); }
    auto cached=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    check(stats.hits==repetitions,"benchmark hits");
    std::printf("compile-only %s source_bytes=%zu iterations=%d direct_ms=%.3f cache_ms=%.3f ratio=%.2fx\n",
        label,source.size(),repetitions,direct,cached,direct/cached);
    lua_close(L);
}
int main(int argc,char** argv)
{
    tests();
    std::string source="local n=0\n";
    for(int i=0;i<2000;++i) source+="n=n+1\n";
    source+="return n";
    benchmark(source,"synthetic");
    for(int i=1;i<argc;++i)
    {
        std::ifstream file(argv[i],std::ios::binary);
        check(bool(file),"open script fixture");
        std::string contents((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
        benchmark(contents,argv[i]);
    }
}
