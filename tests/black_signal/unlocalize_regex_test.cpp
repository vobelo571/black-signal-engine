#include "../../src/xrServerEntities/black_signal_unlocalize_regex.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <sstream>
#include <vector>

static void check(bool ok,const char* why)
{ if(!ok) { std::fprintf(stderr,"FAIL %s\n",why); std::exit(1); } }
// Original expressions copied verbatim; returned by value to reproduce their
// original construction within the line loop. Candidate uses the real header.
struct Original
{
    std::regex function() const { return std::regex(R"((^local)([\t ]+)(function)([\t ]+)([_a-zA-Z].*)([\t ]*)(\(.*$))"); }
    std::regex variable() const { return std::regex(R"((^local)([\t ]+)(.*))"); }
    std::regex comment() const { return std::regex(R"((.*)--.*)"); }
    std::regex missing() const { return std::regex(R"((.*)(--.*))"); }
};
struct Hoisted
{
    black_signal::UnlocalizeRegex patterns;
    const std::regex& function() const { return patterns.function; }
    const std::regex& variable() const { return patterns.variable; }
    const std::regex& comment() const { return patterns.comment; }
    const std::regex& missing() const { return patterns.missing_value_comment; }
};
static std::string capture(const std::string& line,const std::regex& pattern,const char* replacement)
{
    const bool match=std::regex_match(line,pattern);
    std::smatch found;
    const bool searched=std::regex_search(line,found,pattern);
    std::string result=match ? "match:" : "no-match:";
    result+=searched ? "search:" : "no-search:";
    for(const auto& group:found) result+=std::to_string(group.length())+":"+group.str()+";";
    result+=std::regex_replace(line,pattern,replacement);
    return result;
}
static void differential(const std::vector<std::string>& lines)
{
    Original before; Hoisted after;
    for(const auto& line:lines)
    {
        check(capture(line,before.function(),"$3$4$5$6$7")==capture(line,after.function(),"$3$4$5$6$7"),"function capture/replacement");
        check(capture(line,before.variable(),"$3")==capture(line,after.variable(),"$3"),"variable capture/replacement");
        check(capture(line,before.comment(),"$1")==capture(line,after.comment(),"$1"),"greedy comment capture");
        check(capture(line,before.missing(),"$1= nil $2")==capture(line,after.missing(),"$1= nil $2"),"missing-value comment capture");
    }
}
// Same matching work on each side; construction timing is the sole variable.
// This models regex work, NOT the complete unlocalizer or game initialization.
template<class Patterns> static std::size_t scan(const std::vector<std::string>& lines)
{
    Patterns patterns;
    std::size_t checksum=0;
    for(const auto& s:lines)
    {
        if(s.empty()) continue;
        auto&& function=patterns.function();
        if(std::regex_match(s,function))
        {
            std::smatch m; std::regex_search(s,m,function);
            checksum+=std::regex_replace(s,function,"$3$4$5$6$7").size(); continue;
        }
        auto&& variable=patterns.variable();
        if(std::regex_match(s,variable))
        {
            std::smatch m; std::regex_search(s,m,variable);
            std::string content=m[3];
            auto&& comment=patterns.comment();
            if(std::regex_match(content,comment)) { std::smatch c; std::regex_search(content,c,comment); content=c[1]; }
            checksum+=std::regex_replace(s,variable,"$3").size();
            if(content.find('=')==std::string::npos)
            {
                auto&& missing=patterns.missing();
                if(std::regex_match(s,missing)) { std::smatch c; std::regex_search(s,c,missing); checksum+=c[1].length()+c[2].length(); }
            }
        }
    }
    return checksum;
}
static volatile std::size_t sink=0;
static void bench(const char* label,const std::vector<std::string>& lines)
{
    differential(lines);
    using Clock=std::chrono::steady_clock;
    const int iterations=3;
    auto start=Clock::now();
    std::size_t before=0,after=0;
    for(int i=0;i<iterations;++i) before+=scan<Original>(lines);
    double old_ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    start=Clock::now();
    for(int i=0;i<iterations;++i) after+=scan<Hoisted>(lines);
    double new_ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    check(before==after,"benchmark matching/replacement checksum"); sink=before+after;
    std::printf("%s lines=%zu iterations=%d original_ms=%.3f hoisted_ms=%.3f ratio=%.2fx\n",
        label,lines.size(),iterations,old_ms,new_ms,old_ms/new_ms);
}
int main(int argc,char** argv)
{
    std::vector<std::string> cases={"","local", "local x", "local x,y", "local x = 1", "local x --comment",
        "local x=1 --comment --tail", "local function f(a,b)", "local function f (a,b)",
        "local\tfunction\tf(x)", " local x=1", "\tlocal x=1", "local x='-- literal'", "local a,b = fn(1,2)",
        "--local x=1", "local x\r", "local x\ny", "locality=1", "local function f() -- tail", "local _=0"};
    differential(cases);
    std::vector<std::string> large;
    for(int i=0;i<1000;++i) large.push_back(cases[i%cases.size()]);
    bench("synthetic",large);
    for(int i=1;i<argc;++i)
    {
        std::ifstream file(argv[i],std::ios::binary); check(bool(file),"fixture open");
        std::vector<std::string> lines; std::string line;
        while(std::getline(file,line))
        {
            while(!line.empty() && (line.back()=='\r' || line.back()=='\n')) line.pop_back();
            lines.push_back(line);
        }
        bench(argv[i],lines);
    }
    std::puts("PASS: original vs production patterns: match/search/capture/replacement and reuse across every line");
}
