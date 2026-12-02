#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <fstream>
#include <iterator>
#include <cassert>
#include <cstdarg>
#define _RELEASE(x) do { if (x) { (x)->Release(); (x) = nullptr; } } while (0)
struct { const char* Params = ""; } Core;
struct { unsigned dwFrame = 0, dwPrecacheFrame = 0; } Device;
void Msg(const char* fmt, ...) { va_list v;va_start(v,fmt);vprintf(fmt,v);putchar('\n');va_end(v); }
#include "contract_test_sources.h"
struct IReader {
 std::vector<unsigned char> bytes;
 void* pointer(){return bytes.data();}
 unsigned length(){return static_cast<unsigned>(bytes.size());}
};
struct TestFS {
 bool corrupt=false,missing=false;unsigned opens=0,closes=0;
 IReader* r_open(const char* root,const char* path){
  assert(strcmp(root,"$game_shaders$")==0);
  // Match LocatorAPI map semantics: forward slashes are not equivalent.
  if(strchr(path,'/') || missing) return nullptr;
  for(const auto& item:test_sources) if(!strcmp(item.path,path)) {
   std::ifstream in(item.physical,std::ios::binary);assert(in);
   IReader* r=new IReader;r->bytes.assign(std::istreambuf_iterator<char>(in),{});
   if(corrupt && !r->bytes.empty())r->bytes[0]^=1;
   ++opens;return r;
  }
  return nullptr;
 }
 void r_close(IReader*& r){delete r;r=nullptr;++closes;}
} FS;
#include "../../../src/Layers/xrRenderPC_R4/black_signal_ao_compute.h"
int main(){
 char path[128];assert(BlackSignalAO::shader_path("r3/shared/common.h",path,sizeof(path)));
 assert(strcmp(path,"r3\\shared\\common.h")==0);
 assert(!BlackSignalAO::shader_path("r3/common.h",path,2));
 assert(FS.r_open("$game_shaders$","r3/anomaly_shaders.h")==nullptr);
 assert(BlackSignalAO::contract());assert(FS.opens==50 && FS.closes==50);
 FS.corrupt=true;assert(!BlackSignalAO::contract());assert(FS.opens==FS.closes);
 FS.corrupt=false;FS.missing=true;assert(!BlackSignalAO::contract());assert(FS.opens==FS.closes);
 puts("AO_CONTRACT_TEST PASS: 50 exact hashes; slash normalization; missing and corrupt rejected; readers closed");return 0;
}
