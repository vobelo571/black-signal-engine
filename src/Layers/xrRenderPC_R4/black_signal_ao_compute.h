#pragma once
// Experimental, opt-in DX11 AO backend. No engine shader/cache replacement.
#include <wincrypt.h>
#include <cmath>
#include "black_signal_ao_contract.h"
#include "black_signal_ao_kernel.h"
#pragma comment(lib, "advapi32.lib")

struct BlackSignalAO
{
    ID3D11Device* device;
    ID3D11DeviceContext* context;
    ID3D11Texture2D* textures[2] = {};
    ID3D11ShaderResourceView* inputs[2] = {};
    ID3D11UnorderedAccessView* outputs[2] = {};
    ID3D11ComputeShader* shader = nullptr;
    ID3D11Buffer* dimensions = nullptr;
    ID3D11SamplerState* samplers[3] = {};
    bool attempted = false, usable = false, compared = false;
    UINT width = 0, height = 0;

    static bool flag(const char* wanted)
    {
        const char* p = Core.Params;
        if (!p) return false;
        const size_t n = strlen(wanted);
        while (*p)
        {
            while (*p && static_cast<unsigned char>(*p) <= ' ') ++p;
            const char* start = p;
            while (*p && static_cast<unsigned char>(*p) > ' ') ++p;
            if (static_cast<size_t>(p - start) == n && !memcmp(start, wanted, n)) return true;
        }
        return false;
    }
    static bool requested() { static const bool result = flag("-bs_ao_compute"); return result; }
    static bool comparison_requested() { static const bool result = flag("-bs_ao_compare"); return result; }
    BlackSignalAO(ID3D11Device* d, ID3D11DeviceContext* c) : device(d), context(c) {}
    ~BlackSignalAO()
    {
        for (int i = 0; i != 2; ++i) { _RELEASE(outputs[i]); _RELEASE(inputs[i]); _RELEASE(textures[i]); }
        for (auto& s : samplers) _RELEASE(s);
        _RELEASE(dimensions); _RELEASE(shader);
    }
    static bool shader_path(const char* source, char* destination, size_t capacity)
    {
        const size_t length = strlen(source);
        if (length >= capacity) return false;
        for (size_t i = 0; i <= length; ++i)
            destination[i] = source[i] == '/' ? '\\' : source[i];
        return true;
    }
    static bool contract()
    {
        HCRYPTPROV provider = 0;
        if (!CryptAcquireContext(&provider, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT))
        { Msg("BS_AO event=fallback reason=shader_contract_crypto error=%lu", GetLastError()); return false; }
        bool valid = true;
        for (const auto& entry : black_signal_ao_contract)
        {
            // LocatorAPI indexes canonical backslash names. Unlike Win32 file
            // opens, its map lookup and FS_Path::_update do not normalize '/'.
            char native_path[MAX_PATH];
            if (!shader_path(entry.path, native_path, sizeof(native_path)))
            { Msg("BS_AO event=fallback reason=shader_contract_path path=%s", entry.path); valid = false; break; }
            IReader* reader = FS.r_open("$game_shaders$", native_path);
            HCRYPTHASH hash = 0;
            BYTE digest[32] = {}; DWORD length = sizeof(digest);
            bool ok = reader && CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash);
            if (ok) ok = CryptHashData(hash, static_cast<const BYTE*>(reader->pointer()), reader->length(), 0) != FALSE;
            if (ok) ok = CryptGetHashParam(hash, HP_HASHVAL, digest, &length, 0) != FALSE;
            char hex[65] = {};
            const char* digits = "0123456789abcdef";
            for (int i = 0; i != 32; ++i) { hex[i * 2] = digits[digest[i] >> 4]; hex[i * 2 + 1] = digits[digest[i] & 15]; }
            if (!ok || strcmp(hex, entry.sha256))
            {
                Msg("BS_AO event=fallback reason=%s path=%s native_path=%s expected=%s actual=%s",
                    !reader ? "shader_contract_missing" : !ok ? "shader_contract_crypto" : "shader_contract_hash",
                    entry.path, native_path, entry.sha256, ok ? hex : "unavailable");
                valid = false;
            }
            if (hash) CryptDestroyHash(hash);
            if (reader) FS.r_close(reader);
            if (!valid) break;
        }
        CryptReleaseContext(provider, 0);
        return valid;
    }
    bool initialize(ID3D11Texture2D* source)
    {
        if (attempted) return usable;
        attempted = true;
        D3D11_TEXTURE2D_DESC desc; source->GetDesc(&desc);
        width = desc.Width; height = desc.Height;
        UINT support = 0;
        if (device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0 || desc.SampleDesc.Count != 1 ||
            desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM || desc.MipLevels != 1 || desc.ArraySize != 1 ||
            FAILED(device->CheckFormatSupport(desc.Format, &support)) ||
            !(support & D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW))
        { Msg("BS_AO event=fallback reason=device_or_format"); return false; }
        if (!contract()) return false;
        ID3DBlob* code = nullptr; ID3DBlob* errors = nullptr;
        HRESULT hr = D3DCompile(black_signal_ao_kernel, sizeof(black_signal_ao_kernel) - 1,
            "black_signal_ao_compute", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
        if (FAILED(hr))
        {
            Msg("BS_AO event=fallback reason=compile hr=%08x error=%s", static_cast<unsigned>(hr), errors ? static_cast<const char*>(errors->GetBufferPointer()) : "unknown");
            _RELEASE(errors); _RELEASE(code); return false;
        }
        _RELEASE(errors);
        hr = device->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &shader);
        _RELEASE(code);
        if (FAILED(hr)) return fail(hr);
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        desc.CPUAccessFlags = 0; desc.MiscFlags = 0;
        for (int i = 0; i != 2; ++i)
        {
            hr = device->CreateTexture2D(&desc, nullptr, &textures[i]); if (FAILED(hr)) return fail(hr);
            hr = device->CreateShaderResourceView(textures[i], nullptr, &inputs[i]); if (FAILED(hr)) return fail(hr);
            hr = device->CreateUnorderedAccessView(textures[i], nullptr, &outputs[i]); if (FAILED(hr)) return fail(hr);
        }
        D3D11_BUFFER_DESC cb = {}; cb.ByteWidth = 16; cb.Usage = D3D11_USAGE_IMMUTABLE; cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        UINT size[4] = {width, height, 0, 0}; D3D11_SUBRESOURCE_DATA data = {}; data.pSysMem = size;
        hr = device->CreateBuffer(&cb, &data, &dimensions); if (FAILED(hr)) return fail(hr);
        for (int i = 0; i != 3; ++i)
        {
            D3D11_SAMPLER_DESC sampler = {};
            sampler.Filter = i == 1 ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = i == 2 ? D3D11_TEXTURE_ADDRESS_WRAP : D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.ComparisonFunc = D3D11_COMPARISON_NEVER; sampler.MaxLOD = D3D11_FLOAT32_MAX; sampler.MaxAnisotropy = 1;
            hr = device->CreateSamplerState(&sampler, &samplers[i]); if (FAILED(hr)) return fail(hr);
        }
        usable = true;
        Msg("BS_AO event=enabled version=1 width=%u height=%u tile=16 halo=3 passes=4 compare=%u", width, height, static_cast<unsigned>(comparison_requested()));
        return true;
    }
    bool fail(HRESULT hr) { Msg("BS_AO event=fallback reason=create_resource hr=%08x", static_cast<unsigned>(hr)); return false; }

    // Private textures are never bound to the engine's PS/VS stages. Preserve direct
    // context bindings so the RCache shadow state remains valid after this scope.
    struct Bindings
    {
        ID3D11DeviceContext* c;
        ID3D11RenderTargetView* rt[8] = {}; ID3D11DepthStencilView* depth = nullptr;
        ID3D11ComputeShader* cs = nullptr;
        ID3D11ShaderResourceView* srv[2] = {}; ID3D11UnorderedAccessView* uav = nullptr;
        ID3D11SamplerState* sampler[3] = {}; ID3D11Buffer* cb = nullptr;
        Bindings(ID3D11DeviceContext* value) : c(value)
        {
            c->OMGetRenderTargets(8, rt, &depth); c->OMSetRenderTargets(0, nullptr, nullptr);
            c->CSGetShader(&cs, nullptr, nullptr); c->CSGetShaderResources(0, 2, srv);
            c->CSGetUnorderedAccessViews(0, 1, &uav); c->CSGetSamplers(0, 3, sampler); c->CSGetConstantBuffers(0, 1, &cb);
        }
        ~Bindings()
        {
            ID3D11ShaderResourceView* empty[2] = {}; ID3D11UnorderedAccessView* out = nullptr;
            c->CSSetShaderResources(0, 2, empty); c->CSSetUnorderedAccessViews(0, 1, &out, nullptr);
            c->CSSetShader(cs, nullptr, 0); c->CSSetShaderResources(0, 2, srv);
            c->CSSetUnorderedAccessViews(0, 1, &uav, nullptr); c->CSSetSamplers(0, 3, sampler); c->CSSetConstantBuffers(0, 1, &cb);
            c->OMSetRenderTargets(8, rt, depth);
            for (auto& item : rt) _RELEASE(item);
            for (auto& item : srv) _RELEASE(item);
            for (auto& item : sampler) _RELEASE(item);
            _RELEASE(depth); _RELEASE(cs); _RELEASE(uav); _RELEASE(cb);
        }
    };
    bool prepare(ID3D11Texture2D* source)
    {
        if (!initialize(source)) return false;
        D3D11_TEXTURE2D_DESC desc; source->GetDesc(&desc);
        if (width != desc.Width || height != desc.Height) return false;
        Bindings bindings(context);
        context->CopyResource(textures[0], source);
        return true;
    }
    void dispatch(ID3D11ShaderResourceView* depth)
    {
        context->CSSetShader(shader, nullptr, 0); context->CSSetSamplers(0, 3, samplers);
        context->CSSetConstantBuffers(0, 1, &dimensions);
        ID3D11UnorderedAccessView* empty_uav = nullptr;
        ID3D11ShaderResourceView* empty_srv[2] = {};
        for (int pass = 0; pass != 4; ++pass)
        {
            const int input = pass & 1, output = 1 - input;
            ID3D11ShaderResourceView* sources[2] = {inputs[input], depth};
            context->CSSetShaderResources(0, 2, sources);
            context->CSSetUnorderedAccessViews(0, 1, &outputs[output], nullptr);
            context->Dispatch((width + 15) / 16, (height + 15) / 16, 1);
            context->CSSetUnorderedAccessViews(0, 1, &empty_uav, nullptr);
            context->CSSetShaderResources(0, 2, empty_srv);
        }
    }
    void run(ID3D11Texture2D* destination, ID3D11ShaderResourceView* depth)
    {
        Bindings bindings(context);
        dispatch(depth);
        context->CopyResource(destination, textures[0]);
    }
    bool wants_compare() const
    { return comparison_requested() && !compared && Device.dwPrecacheFrame == 0 && Device.dwFrame > 300; }
    void compare(ID3D11Texture2D* reference, ID3D11ShaderResourceView* depth)
    {
        compared = true;
        Bindings bindings(context);
        dispatch(depth);
        ID3D11Texture2D* staging[2] = {};
        D3D11_TEXTURE2D_DESC desc; reference->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
        HRESULT hr = device->CreateTexture2D(&desc, nullptr, &staging[0]);
        if (SUCCEEDED(hr)) hr = device->CreateTexture2D(&desc, nullptr, &staging[1]);
        if (FAILED(hr)) { usable = false; _RELEASE(staging[0]); _RELEASE(staging[1]); Msg("BS_AO_COMPARE event=fail reason=staging"); return; }
        context->CopyResource(staging[0], reference); context->CopyResource(staging[1], textures[0]);
        D3D11_MAPPED_SUBRESOURCE maps[2] = {};
        HRESULT a = context->Map(staging[0], 0, D3D11_MAP_READ, 0, &maps[0]);
        HRESULT b = context->Map(staging[1], 0, D3D11_MAP_READ, 0, &maps[1]);
        if (SUCCEEDED(a) && SUCCEEDED(b))
        {
            unsigned long long different[4] = {}, sum[4] = {}, square[4] = {};
            unsigned maximum[4] = {};
            for (UINT y = 0; y != height; ++y)
            {
                const BYTE* left = static_cast<const BYTE*>(maps[0].pData) + y * maps[0].RowPitch;
                const BYTE* right = static_cast<const BYTE*>(maps[1].pData) + y * maps[1].RowPitch;
                for (UINT x = 0; x != width; ++x) for (int channel = 0; channel != 4; ++channel)
                {
                    const unsigned d = static_cast<unsigned>(abs(int(left[x * 4 + channel]) - int(right[x * 4 + channel])));
                    different[channel] += d != 0; sum[channel] += d; square[channel] += d * d;
                    if (d > maximum[channel]) maximum[channel] = d;
                }
            }
            const double pixels = static_cast<double>(width) * height;
            for (int c = 0; c != 4; ++c)
                Msg("BS_AO_COMPARE event=channel frame=%u channel=%d pixels=%llu different=%llu max=%u mean=%.9f rms=%.9f",
                    Device.dwFrame, c, static_cast<unsigned long long>(width) * height, different[c], maximum[c], sum[c] / pixels, std::sqrt(square[c] / pixels));
            const bool pass = different[0] == 0 && different[1] == 0 && different[2] == 0 && maximum[3] <= 1;
            if (!pass) usable = false; // Failed diagnostic must use the original path subsequently.
            Msg("BS_AO_COMPARE event=complete frame=%u passes=4 rgb_exact=%u alpha_max=%u tolerance=1 result=%s",
                Device.dwFrame, static_cast<unsigned>(different[0] + different[1] + different[2] == 0), maximum[3], pass ? "PASS" : "FAIL");
        }
        else { usable = false; Msg("BS_AO_COMPARE event=fail reason=map"); }
        if (SUCCEEDED(a)) context->Unmap(staging[0], 0);
        if (SUCCEEDED(b)) context->Unmap(staging[1], 0);
        _RELEASE(staging[0]); _RELEASE(staging[1]);
    }
};
