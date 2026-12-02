// Standalone synthetic D3D11 test. No game, profile, or runtime file writes.
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
#include "../../../src/Layers/xrRenderPC_R4/black_signal_ao_kernel.h"
#include "reference_ps.h"
#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"d3dcompiler.lib")
#define CHECK(x) do { HRESULT hr=(x); if(FAILED(hr)){printf("FAIL line=%d hr=%08x\n",__LINE__,unsigned(hr));exit(2);} } while(0)
template<class T> void release(T*& p){if(p){p->Release();p=nullptr;}}
ID3D11Device* dev=nullptr; ID3D11DeviceContext* ctx=nullptr;
ID3DBlob* compile(const char* source,const char* target){ID3DBlob* code=nullptr,*err=nullptr;HRESULT h=D3DCompile(source,strlen(source),"test",nullptr,nullptr,"main",target,D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&code,&err);if(FAILED(h)){printf("%s\n",err?(char*)err->GetBufferPointer():"compilefail");exit(2);}release(err);return code;}
struct Tex{ID3D11Texture2D* tex=nullptr;ID3D11ShaderResourceView* srv=nullptr;ID3D11UnorderedAccessView* uav=nullptr;ID3D11RenderTargetView* rtv=nullptr;~Tex(){release(rtv);release(uav);release(srv);release(tex);}};
void create(Tex& t,unsigned w,unsigned h,DXGI_FORMAT format,const void* bytes,unsigned pitch,bool depth=false){D3D11_TEXTURE2D_DESC d={};d.Width=w;d.Height=h;d.MipLevels=d.ArraySize=1;d.Format=format;d.SampleDesc.Count=1;d.Usage=D3D11_USAGE_DEFAULT;d.BindFlags=D3D11_BIND_SHADER_RESOURCE|(depth?0:(D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_RENDER_TARGET));D3D11_SUBRESOURCE_DATA s={};s.pSysMem=bytes;s.SysMemPitch=pitch;CHECK(dev->CreateTexture2D(&d,bytes?&s:nullptr,&t.tex));CHECK(dev->CreateShaderResourceView(t.tex,nullptr,&t.srv));if(!depth){CHECK(dev->CreateUnorderedAccessView(t.tex,nullptr,&t.uav));CHECK(dev->CreateRenderTargetView(t.tex,nullptr,&t.rtv));}}
std::vector<unsigned char> read(Tex& t){D3D11_TEXTURE2D_DESC d;t.tex->GetDesc(&d);d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;ID3D11Texture2D* stage=nullptr;CHECK(dev->CreateTexture2D(&d,nullptr,&stage));ctx->CopyResource(stage,t.tex);D3D11_MAPPED_SUBRESOURCE m;CHECK(ctx->Map(stage,0,D3D11_MAP_READ,0,&m));std::vector<unsigned char> result(d.Width*d.Height*4);for(unsigned y=0;y<d.Height;y++)memcpy(result.data()+y*d.Width*4,(char*)m.pData+y*m.RowPitch,d.Width*4);ctx->Unmap(stage,0);release(stage);return result;}
int main(int argc, char** argv){const bool benchmark = argc == 2 && strcmp(argv[1], "--benchmark") == 0; D3D_FEATURE_LEVEL level;CHECK(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&dev,&level,&ctx));
ID3D11ComputeShader* cs=nullptr;ID3DBlob* b=compile(black_signal_ao_kernel,"cs_5_0");CHECK(dev->CreateComputeShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&cs));release(b);
ID3D11PixelShader* ps=nullptr;b=compile(reference_ps,"ps_5_0");CHECK(dev->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&ps));
ID3D11ShaderReflection* reflection=nullptr;CHECK(D3DReflect(b->GetBufferPointer(),b->GetBufferSize(),__uuidof(ID3D11ShaderReflection),(void**)&reflection));
D3D11_SHADER_INPUT_BIND_DESC aoBind,depthBind,cbBind,spBind,slBind,srBind;CHECK(reflection->GetResourceBindingDescByName("ao_image",&aoBind));CHECK(reflection->GetResourceBindingDescByName("s_position",&depthBind));CHECK(reflection->GetResourceBindingDescByName("$Globals",&cbBind));CHECK(reflection->GetResourceBindingDescByName("smp_nofilter",&spBind));CHECK(reflection->GetResourceBindingDescByName("smp_rtlinear",&slBind));CHECK(reflection->GetResourceBindingDescByName("smp_linear",&srBind));
D3D11_SHADER_VARIABLE_DESC blurDesc;CHECK(reflection->GetConstantBufferByName("$Globals")->GetVariableByName("blur_setup")->GetDesc(&blurDesc));D3D11_SHADER_BUFFER_DESC bufDesc;CHECK(reflection->GetConstantBufferByName("$Globals")->GetDesc(&bufDesc));release(reflection);release(b);
const char* vsSource="struct O{float4 pos:SV_Position;float2 uv:TEXCOORD0;}; O main(uint id:SV_VertexID){O o;float2 uv=float2((id<<1)&2,id&2);o.pos=float4(uv*float2(2,-2)+float2(-1,1),0,1);o.uv=uv;return o;}";
ID3D11VertexShader* vs=nullptr;b=compile(vsSource,"vs_5_0");CHECK(dev->CreateVertexShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,&vs));release(b);
ID3D11SamplerState* samplers[3]={};for(int i=0;i<3;i++){D3D11_SAMPLER_DESC d={};d.Filter=i==1?D3D11_FILTER_MIN_MAG_MIP_POINT:D3D11_FILTER_MIN_MAG_MIP_LINEAR;d.AddressU=d.AddressV=d.AddressW=i==2?D3D11_TEXTURE_ADDRESS_WRAP:D3D11_TEXTURE_ADDRESS_CLAMP;d.MaxLOD=D3D11_FLOAT32_MAX;d.MaxAnisotropy=1;d.ComparisonFunc=D3D11_COMPARISON_NEVER;CHECK(dev->CreateSamplerState(&d,&samplers[i]));}
ID3D11RasterizerState* raster=nullptr;D3D11_RASTERIZER_DESC rd={};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;CHECK(dev->CreateRasterizerState(&rd,&raster));ctx->RSSetState(raster);
const unsigned sizes[][2]={{1,1},{2,3},{7,9},{8,8},{9,9},{17,13},{1920,1080},{1919,1079}};
unsigned failures=0;unsigned seed=1234567;auto random=[&](){seed=1664525*seed+1013904223;return seed;};
for(const auto& size:sizes)for(unsigned pattern=0;pattern<6;pattern++){
unsigned w=size[0],h=size[1];if(benchmark && (w!=1920 || h!=1080 || pattern!=0)) continue;std::vector<unsigned char> pixels(w*h*4);std::vector<float> depths(w*h*4,0);
for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){unsigned i=y*w+x;pixels[4*i]=static_cast<unsigned char>(random()>>24);pixels[4*i+1]=static_cast<unsigned char>(random()>>24);pixels[4*i+2]=static_cast<unsigned char>(random()>>24);pixels[4*i+3]=static_cast<unsigned char>(random()>>24);float z=10.f;if(pattern==1)z=float(x)*.1f;if(pattern==2)z=x%32<16?1.f:100.f;if(pattern==3){z=0;pixels[4*i+3]=(x%16==0&&y%16==0)?255:0;}if(pattern==4)z=500.f+float(random()%10)*.001f;if(pattern==5)z=float(random()%10000)*.01f;depths[4*i+2]=z;}
Tex depth,ref[2],fast[2];create(depth,w,h,DXGI_FORMAT_R32G32B32A32_FLOAT,depths.data(),w*16,true);for(int i=0;i<2;i++){create(ref[i],w,h,DXGI_FORMAT_R8G8B8A8_UNORM,pixels.data(),w*4);create(fast[i],w,h,DXGI_FORMAT_R8G8B8A8_UNORM,pixels.data(),w*4);}
std::vector<unsigned char> constants((bufDesc.Size+15)&~15u,0);float* blur=(float*)(constants.data()+blurDesc.StartOffset);blur[0]=1;blur[1]=.25f;blur[2]=float(w);blur[3]=float(h);
D3D11_BUFFER_DESC bd={};bd.ByteWidth=unsigned(constants.size());bd.Usage=D3D11_USAGE_IMMUTABLE;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;D3D11_SUBRESOURCE_DATA data={};data.pSysMem=constants.data();ID3D11Buffer* refCB=nullptr;CHECK(dev->CreateBuffer(&bd,&data,&refCB));
unsigned dims[4]={w,h,0,0};bd.ByteWidth=16;data.pSysMem=dims;ID3D11Buffer* csCB=nullptr;CHECK(dev->CreateBuffer(&bd,&data,&csCB));
D3D11_VIEWPORT viewport={0,0,float(w),float(h),0,1};ctx->RSSetViewports(1,&viewport);ctx->VSSetShader(vs,nullptr,0);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
ID3D11ShaderResourceView* empty[16]={};ID3D11UnorderedAccessView* noUav=nullptr;
for(unsigned pass=0;pass<4;pass++){
unsigned in=pass&1,out=1-in;
ctx->OMSetRenderTargets(1,&ref[out].rtv,nullptr);ctx->PSSetShader(ps,nullptr,0);ctx->PSSetShaderResources(aoBind.BindPoint,1,&ref[in].srv);ctx->PSSetShaderResources(depthBind.BindPoint,1,&depth.srv);ctx->PSSetSamplers(spBind.BindPoint,1,&samplers[1]);ctx->PSSetSamplers(slBind.BindPoint,1,&samplers[0]);ctx->PSSetSamplers(srBind.BindPoint,1,&samplers[2]);ctx->PSSetConstantBuffers(cbBind.BindPoint,1,&refCB);ctx->Draw(3,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);ctx->PSSetShaderResources(0,16,empty);
ctx->CSSetShader(cs,nullptr,0);ID3D11ShaderResourceView* sources[2]={fast[in].srv,depth.srv};ctx->CSSetShaderResources(0,2,sources);ctx->CSSetSamplers(0,3,samplers);ctx->CSSetConstantBuffers(0,1,&csCB);ctx->CSSetUnorderedAccessViews(0,1,&fast[out].uav,nullptr);ctx->Dispatch((w+15)/16,(h+15)/16,1);ctx->CSSetUnorderedAccessViews(0,1,&noUav,nullptr);ctx->CSSetShaderResources(0,2,empty);
auto a=read(ref[out]),c=read(fast[out]);unsigned rgbMax=0,alphaMax=0;unsigned long long rgbDifferent=0,alphaDifferent=0;double square=0;for(size_t i=0;i<a.size();i++){unsigned d=unsigned(abs(int(a[i])-int(c[i])));if(i%4==3){alphaMax=std::max(alphaMax,d);alphaDifferent+=d!=0;square+=d*d;}else{rgbMax=std::max(rgbMax,d);rgbDifferent+=d!=0;}}
if(w==1920 && pattern==0 && pass==0){ unsigned low=255,high=0; for(size_t q=3;q<a.size();q+=4){low=std::min(low,unsigned(a[q]));high=std::max(high,unsigned(a[q]));} printf("AO_GPU_TEST_SANITY alpha_min=%u alpha_max=%u center_rgb=%u,%u,%u\n",low,high,a[a.size()/2],a[a.size()/2+1],a[a.size()/2+2]); if(high==0 || low==255) ++failures; }
bool ok=rgbMax==0&&alphaMax<=1;failures+=!ok;printf("AO_GPU_TEST w=%u h=%u pattern=%u pass=%u rgb_max=%u rgb_diff=%llu alpha_max=%u alpha_diff=%llu alpha_rms=%.9f result=%s\n",w,h,pattern,pass+1,rgbMax,rgbDifferent,alphaMax,alphaDifferent,std::sqrt(square/(double(w)*h)),ok?"PASS":"FAIL");
}


if(benchmark){
auto drawReference=[&](){for(unsigned pass=0;pass<4;pass++){unsigned in=pass&1,out=1-in;
ctx->OMSetRenderTargets(1,&ref[out].rtv,nullptr);ctx->PSSetShader(ps,nullptr,0);ctx->PSSetShaderResources(aoBind.BindPoint,1,&ref[in].srv);ctx->PSSetShaderResources(depthBind.BindPoint,1,&depth.srv);ctx->PSSetSamplers(spBind.BindPoint,1,&samplers[1]);ctx->PSSetSamplers(slBind.BindPoint,1,&samplers[0]);ctx->PSSetSamplers(srBind.BindPoint,1,&samplers[2]);ctx->PSSetConstantBuffers(cbBind.BindPoint,1,&refCB);ctx->Draw(3,0);ctx->OMSetRenderTargets(0,nullptr,nullptr);ctx->PSSetShaderResources(0,16,empty);
}};
auto drawCompute=[&](){ctx->CopyResource(fast[0].tex,ref[0].tex);for(unsigned pass=0;pass<4;pass++){unsigned in=pass&1,out=1-in;
ctx->CSSetShader(cs,nullptr,0);ID3D11ShaderResourceView* sources[2]={fast[in].srv,depth.srv};ctx->CSSetShaderResources(0,2,sources);ctx->CSSetSamplers(0,3,samplers);ctx->CSSetConstantBuffers(0,1,&csCB);ctx->CSSetUnorderedAccessViews(0,1,&fast[out].uav,nullptr);ctx->Dispatch((w+15)/16,(h+15)/16,1);ctx->CSSetUnorderedAccessViews(0,1,&noUav,nullptr);ctx->CSSetShaderResources(0,2,empty);
}ctx->CopyResource(ref[0].tex,fast[0].tex);};
auto measure=[&](bool fastPath){ID3D11Query* disjoint=nullptr,*begin=nullptr,*finish=nullptr;D3D11_QUERY_DESC q={D3D11_QUERY_TIMESTAMP_DISJOINT,0};CHECK(dev->CreateQuery(&q,&disjoint));q.Query=D3D11_QUERY_TIMESTAMP;CHECK(dev->CreateQuery(&q,&begin));CHECK(dev->CreateQuery(&q,&finish));const unsigned iterations=100;ctx->Begin(disjoint);ctx->End(begin);for(unsigned n=0;n<iterations;n++){if(fastPath)drawCompute();else drawReference();}ctx->End(finish);ctx->End(disjoint);D3D11_QUERY_DATA_TIMESTAMP_DISJOINT data={};while(ctx->GetData(disjoint,&data,sizeof(data),0)!=S_OK)Sleep(1);UINT64 a=0,b=0;CHECK(ctx->GetData(begin,&a,sizeof(a),0));CHECK(ctx->GetData(finish,&b,sizeof(b),0));printf("AO_GPU_BENCH path=%s w=%u h=%u iterations=%u disjoint=%u mean_ms=%.9f\n",fastPath?"compute_with_two_copies":"reference_four_ps",w,h,iterations,unsigned(data.Disjoint),data.Disjoint?-1.0:double(b-a)*1000.0/double(data.Frequency)/iterations);release(disjoint);release(begin);release(finish);};
for(unsigned n=0;n<10;n++){drawReference();drawCompute();}for(unsigned trial=0;trial<3;trial++){measure(false);measure(true);}
}
ctx->ClearState();ctx->RSSetState(raster);release(refCB);release(csCB);
}
printf("AO_GPU_TEST_COMPLETE failures=%u\n",failures);ctx->ClearState();release(raster);for(auto& s:samplers)release(s);release(cs);release(ps);release(vs);release(ctx);release(dev);return failures?1:0;}
