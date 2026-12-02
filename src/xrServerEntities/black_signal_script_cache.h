#pragma once
// Adapted from the user's SeamlessZone seamless_compiled_scripts.h.
// See docs/black-signal-script-cache.txt for provenance and scope.
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace black_signal
{
inline bool script_cache_requested(const char* args)
{
    if (!args) return false;
    const char* flag = "-bs_script_cache";
    const auto length = std::strlen(flag);
    const auto space = [](char c) { return c==' ' || c=='\t' || c=='\r' || c=='\n'; };
    bool quoted = false;
    for (const char* p=args; *p; ++p)
    {
        if (*p=='"') quoted=!quoted;
        if (!quoted && (p==args || space(p[-1])) && std::strncmp(p,flag,length)==0 &&
            (!p[length] || space(p[length]))) return true;
    }
    return false;
}

// Inert bytes only: no Lua function, state, registry key or world pointer.
// Budget is logical source+name+bytecode payload, not allocator/map overhead.
class CompiledScripts
{
public:
    using Bytes = std::vector<unsigned char>;
    static constexpr std::size_t max_source = 4u*1024*1024;
    static constexpr std::size_t max_bytecode = 8u*1024*1024;
    explicit CompiledScripts(std::size_t budget=64u*1024*1024) : budget_(budget) {}
    bool get(const char* name,const char* source,std::size_t size,Bytes& bytes)
    {
        std::lock_guard<std::mutex> guard(lock_);
        const auto it=entries_.find(name);
        if(it==entries_.end() || it->second.source.size()!=size ||
            (size && std::memcmp(it->second.source.data(),source,size))) return false;
        bytes=it->second.bytecode;
        it->second.used=++sequence_;
        return true;
    }
    void erase(const char* name)
    { std::lock_guard<std::mutex> guard(lock_); remove(name); }
    bool put(const char* name,const char* source,std::size_t size,Bytes bytes)
    {
        const auto length=std::strlen(name);
        if(size>max_source || bytes.empty() || bytes.size()>max_bytecode || length>1024) return false;
        const auto cost=length+size+bytes.size();
        if(cost>budget_) return false;
        // Allocate before mutating entries; an allocation failure cannot corrupt
        // byte accounting. Loss/eviction of cache data only costs recompilation.
        Entry entry;
        if(size) entry.source.assign(source,size);
        entry.bytecode=std::move(bytes);
        std::lock_guard<std::mutex> guard(lock_);
        remove(name);
        while(used_+cost>budget_ || entries_.size()>=4096)
        {
            auto oldest=entries_.begin();
            for(auto it=entries_.begin();it!=entries_.end();++it)
                if(it->second.used<oldest->second.used) oldest=it;
            used_-=cost_of(oldest);
            entries_.erase(oldest);
        }
        entry.used=++sequence_;
        entries_.emplace(name,std::move(entry));
        used_+=cost;
        return true;
    }
    std::size_t bytes() const { std::lock_guard<std::mutex> guard(lock_); return used_; }
    std::size_t size() const { std::lock_guard<std::mutex> guard(lock_); return entries_.size(); }
private:
    struct Entry { std::string source; Bytes bytecode; std::uint64_t used=0; };
    using Entries=std::map<std::string,Entry>;
    static std::size_t cost_of(Entries::const_iterator it)
    { return it->first.size()+it->second.source.size()+it->second.bytecode.size(); }
    void remove(const char* name)
    {
        const auto it=entries_.find(name);
        if(it==entries_.end()) return;
        used_-=cost_of(it); entries_.erase(it);
    }
    mutable std::mutex lock_;
    Entries entries_;
    std::size_t budget_,used_=0;
    std::uint64_t sequence_=0;
};
}
