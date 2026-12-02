#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#define _RELEASE(x) do { if (x) { (x)->Release(); (x) = nullptr; } } while (0)
struct { const char* Params = ""; } Core;
struct { unsigned dwFrame = 0, dwPrecacheFrame = 0; } Device;
void Msg(const char*, ...) {}
struct IReader { void* pointer() { return nullptr; } unsigned length() { return 0; } };
struct { IReader* r_open(const char*, const char*) { return nullptr; } void r_close(IReader*&) {} } FS;
#include "../../../src/Layers/xrRenderPC_R4/black_signal_ao_compute.h"
int main() { BlackSignalAO test(nullptr, nullptr); return BlackSignalAO::requested(); }
