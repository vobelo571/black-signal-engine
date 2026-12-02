#include "../../src/xrCDB/hom_vertex_welder.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <vector>
#if defined(_M_X64) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

struct Vertex
{
    float x, y, z;
    bool similar(const Vertex& v, float eps) const
    { return std::fabs(x-v.x) < eps && std::fabs(y-v.y) < eps && std::fabs(z-v.z) < eps; }
};
// Original Collector::VPack, using the same scalar float acceptance predicate.
static std::size_t original(std::vector<Vertex>& vertices, const Vertex& v, float eps)
{
    for (std::size_t i = 0; i < vertices.size(); ++i)
        if (vertices[i].similar(v, eps)) return i;
    vertices.push_back(v);
    return vertices.size()-1;
}
static void require(bool ok, const char* message)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
static void check(const std::vector<Vertex>& input, float eps = 0.01f)
{
    std::vector<Vertex> expected, actual;
    black_signal::HomVertexWelder<std::vector<Vertex>> welder(actual, eps);
    for (const Vertex& v : input)
        require(original(expected,v,eps) == welder.pack(v), "first matching index differs");
    require(expected.size() == actual.size(), "vertex count differs");
    require(expected.empty() || !std::memcmp(expected.data(),actual.data(),expected.size()*sizeof(Vertex)),
        "vertex bytes/order differ");
}
static std::vector<Vertex> seed()
{
    std::vector<Vertex> input;
    for (int i=0; i<600; ++i) input.push_back(Vertex{float(i+100),float(i+100),float(i+100)});
    return input;
}
static void tests()
{
    require(!black_signal::hom_use_spatial_welding(0),"empty input gating");
    require(!black_signal::hom_use_spatial_welding(1536),"small input gating");
    require(black_signal::hom_use_spatial_welding(1537),"large input gating");
    check({}); check({{0,0,0}}); check({{0,0,0},{-0.f,0,0}});
    auto v=seed();
    // Two accepted representatives both match the final point. First wins,
    // including across a cell boundary and with reverse bucket insertion.
    v.insert(v.end(), {{0.035f,0,0},{0.0451f,0,0},{0.04f,0,0},
        {-0.035f,0,0},{-0.0451f,0,0},{-0.04f,0,0}}); check(v);
    v=seed();
    const float eps=0.01f;
    for (int i=-100; i<=100; ++i)
    {
        float c=float(double(eps)*4*i);
        for (float x : {c,std::nextafter(c,-INFINITY),std::nextafter(c,INFINITY),
            c-eps,c+eps,std::nextafter(c+eps,c),std::nextafter(c-eps,c)})
            v.push_back({x,float(i%3)*eps,0});
    }
    check(v);
    v=seed();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    v.insert(v.end(),{{nan,0,0},{INFINITY,0,0},{-INFINITY,0,0},
        {1e30f,0,0},{1e30f,0,0},{-1e30f,0,0},{0,0,0}}); check(v);
    for (float e : {0.f,-0.01f,eps,1.f,INFINITY,nan,
        std::numeric_limits<float>::denorm_min(),(std::numeric_limits<float>::min)(),1e30f}) check(v,e);
    // Exercise every supported exponent with boundaries and both signs.
    for (int exponent=-126; exponent<=100; exponent+=3)
    {
        float e=std::ldexp(1.0f,exponent);
        std::vector<Vertex> points;
        for(int i=-300;i<=300;++i)
        {
            float c=float(double(e)*4*i);
            points.push_back({c,0,0}); points.push_back({std::nextafter(c,INFINITY),0,0});
            points.push_back({c+e,0,0}); points.push_back({c-e,0,0});
        }
        float boundary=float(double(e)*4*1073741824.0);
        points.push_back({boundary,0,0});
        points.push_back({std::nextafter(boundary,INFINITY),0,0});
        points.push_back({boundary,0,0}); check(points,e);
    }
    std::mt19937 random(0x5349474e);
    for(int run=0;run<25;++run)
    {
        std::vector<Vertex> points;
        for(int i=0;i<1200;++i)
        {
            Vertex p{float(int(random()%101)-50)*0.004f,float(int(random()%101)-50)*0.004f,
                float(int(random()%101)-50)*0.004f};
            points.push_back(p);
            if(i%3==0) points.push_back(p);
        }
        check(points);
    }
    std::vector<Vertex> bits;
    for (int i=0;i<2000;++i)
    {
        Vertex p;
        std::uint32_t raw[3]={random(),random(),random()};
        std::memcpy(&p,raw,sizeof(p)); bits.push_back(p);
    }
    check(bits); check(bits,1e-20f); check(bits,1e20f);
    std::printf("PASS: equivalence, first match, boundaries, random, NaN/Inf, outliers, epsilon fallback\n");
}
using Clock=std::chrono::steady_clock;
static volatile std::size_t checksum=0;
static void bench(const char* label,const std::vector<Vertex>& input,int repeats=3)
{
    check(input);
    std::vector<double> slow,fast;
    std::size_t count=0;
    for(int r=0;r<repeats;++r)
    {
        auto start=Clock::now();
        std::vector<Vertex> a;
        for(const auto& v:input) checksum=checksum+original(a,v,0.01f);
        slow.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
        start=Clock::now();
        std::vector<Vertex> b;
        if (black_signal::hom_use_spatial_welding(input.size()))
        { black_signal::HomVertexWelder<std::vector<Vertex>> w(b,0.01f);
          for(const auto& v:input) checksum=checksum+w.pack(v); }
        else
            for(const auto& v:input) checksum=checksum+original(b,v,0.01f);
        fast.push_back(std::chrono::duration<double,std::milli>(Clock::now()-start).count());
        count=b.size();
    }
    std::sort(slow.begin(),slow.end()); std::sort(fast.begin(),fast.end());
    const double s=slow[slow.size()/2],f=fast[fast.size()/2];
    std::printf("%s input=%zu unique=%zu original_ms=%.3f indexed_ms=%.3f ratio=%.2fx\n",
        label,input.size(),count,s,f,s/f);
}
static std::vector<Vertex> hom(const char* path)
{
    std::ifstream file(path,std::ios::binary);
    require(bool(file),"cannot open HOM");
    std::uint32_t id,size;
    while(file.read(reinterpret_cast<char*>(&id),4) && file.read(reinterpret_cast<char*>(&size),4))
    {
        if(id==1)
        {
            require(size%40==0,"unexpected HOM record size");
            std::vector<Vertex> input;
            for(std::uint32_t i=0;i<size/40;++i)
            {
                Vertex v[3]; std::uint32_t flags;
                file.read(reinterpret_cast<char*>(v),sizeof(v));
                file.read(reinterpret_cast<char*>(&flags),4);
                require(bool(file),"truncated HOM");
                input.insert(input.end(),v,v+3);
            }
            return input;
        }
        file.seekg(size,std::ios::cur);
    }
    require(false,"HOM triangle chunk not found (compressed chunks unsupported)"); return {};
}
int main(int argc,char** argv)
{
    tests();
#if defined(_M_X64) || defined(__x86_64__)
    const unsigned saved_mxcsr=_mm_getcsr();
    _mm_setcsr(saved_mxcsr | 0x8040); // FTZ + DAZ, as commonly enabled by engines.
    tests();
    _mm_setcsr(saved_mxcsr);
#endif
    for(int n : {8,32,128,511,512,1000,15000})
    {
        std::vector<Vertex> v;
        for(int i=0;i<n;++i)
        {
            Vertex p{float(i%200)*0.3f,float(i/200)*0.3f,float(i%17)*0.3f};
            v.push_back(p);v.push_back(p);v.push_back(p);
        }
        bench("synthetic",v,5);
    }
    for(int i=1;i<argc;++i) bench(argv[i],hom(argv[i]));
}
