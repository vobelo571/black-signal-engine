#include "../../src/xrServerEntities/black_signal_xml_cache.h"
#include "../../src/xrServerEntities/black_signal_xml_cache_lua.h"
#include "../../src/xrServerEntities/black_signal_script_cache.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <string>
#include <iostream>
int main(int argc,char** argv)
{
    assert(argc==2);
    std::ifstream file(argv[1],std::ios::binary);
    assert(file);
    const std::string source((std::istreambuf_iterator<char>(file)),{});
    using namespace black_signal;
    for (const char* args : {"", "-bs_xml_cache_extra", "x-bs_xml_cache", "\"-bs_xml_cache\"", "-bs_xml_cache=1"})
        assert(!xml_cache_requested(args));
    for (const char* args : {"-bs_xml_cache", "-foo -bs_xml_cache -bar", "\"path with spaces\" -bs_xml_cache"})
        assert(xml_cache_requested(args));
    assert(!xml_cache_requested(nullptr));
    assert(xml_cache_source("-bs_xml_cache","dxml_core",source.data(),source.size(),false)==XmlCacheSource::accepted);
    assert(xml_cache_source("","dxml_core",source.data(),source.size(),false)==XmlCacheSource::inactive);
    assert(xml_cache_source("-bs_xml_cache","other",source.data(),source.size(),false)==XmlCacheSource::inactive);
    assert(xml_cache_source("-bs_xml_cache","dxml_core",source.data(),source.size(),true)==XmlCacheSource::unlocalized);
    std::string changed=source;changed[0]^=1;
    assert(xml_cache_source("-bs_xml_cache","dxml_core",changed.data(),changed.size(),false)==XmlCacheSource::unknown);
    assert(xml_cache_source("-bs_xml_cache","dxml_core",source.data(),source.size()-1,false)==XmlCacheSource::unknown);
    assert(xml_cache_source("-bs_xml_cache","dxml_core",nullptr,0,false)==XmlCacheSource::unknown);
    const auto transformed=source+xml_cache_suffix;
    assert(transformed.size()>source.size());
    assert(transformed.compare(0,source.size(),source)==0);
    CompiledScripts cache;
    CompiledScripts::Bytes bytes;
    assert(cache.put("@dxml_core.script",source.data(),source.size(),CompiledScripts::Bytes{1,2,3}));
    assert(cache.get("@dxml_core.script",source.data(),source.size(),bytes));
    assert(!cache.get("@dxml_core.script",transformed.data(),transformed.size(),bytes));
    assert(cache.put("@dxml_core.script",transformed.data(),transformed.size(),CompiledScripts::Bytes{4,5,6}));
    assert(!cache.get("@dxml_core.script",source.data(),source.size(),bytes));
    assert(cache.get("@dxml_core.script",transformed.data(),transformed.size(),bytes));
    std::cout << "PASS: exact SHA256 source gate, switches, namespace, unlocalizer, mutations, unchanged prefix\n";
}
