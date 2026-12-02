#pragma once
// Black Signal authored opt-in adapter. Unknown DXML source stays untouched.
#include <windows.h>
#include <wincrypt.h>
#include <cstddef>
#include <cstring>
#pragma comment(lib, "advapi32.lib")

namespace black_signal
{
inline bool xml_cache_requested(const char* args)
{
    if (!args) return false;
    const char* flag = "-bs_xml_cache";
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
enum class XmlCacheSource { inactive, unlocalized, unknown, crypto_failure, accepted };
inline XmlCacheSource xml_cache_source(const char* args, const char* name,
    const char* source, std::size_t size, bool unlocalized)
{
    if (!xml_cache_requested(args) || !name || std::strcmp(name,"dxml_core") != 0)
        return XmlCacheSource::inactive;
    if (unlocalized) return XmlCacheSource::unlocalized;
    if (!source || size > MAXDWORD) return XmlCacheSource::unknown;
    static const BYTE expected[32] = {
        0xb4,0xec,0x9a,0x0e,0xcd,0x82,0xe0,0x2e,0x35,0x40,0xd5,0x4a,0x7c,0x0b,0x31,0x6b,
        0xd3,0x4d,0x83,0x81,0x1e,0xc1,0xf9,0x00,0x3c,0x20,0x8a,0x6d,0x97,0x5a,0x22,0x1b};
    HCRYPTPROV provider = 0;
    HCRYPTHASH hash = 0;
    BYTE actual[32] = {};
    DWORD length = sizeof(actual);
    const bool success = CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)
        && CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)
        && CryptHashData(hash,reinterpret_cast<const BYTE*>(source),static_cast<DWORD>(size),0)
        && CryptGetHashParam(hash,HP_HASHVAL,actual,&length,0);
    if (hash) CryptDestroyHash(hash);
    if (provider) CryptReleaseContext(provider,0);
    if (!success || length != sizeof(actual)) return XmlCacheSource::crypto_failure;
    return std::memcmp(actual,expected,sizeof(actual)) == 0 ? XmlCacheSource::accepted : XmlCacheSource::unknown;
}
}
