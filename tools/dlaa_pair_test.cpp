// tools/dlaa_pair_test.cpp - the DLSS 4.5 / FSR transport on the host GPU, no game: a 32-bit D3D11
// client (this exe, like the Darkness2VR proxy) drives the real x64 helper through dlss/dlss_client.
// Run by tools/dlss-host-test.ps1. Every check prints PASS/FAIL with its numbers; each one
// states what would make it fail.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <vector>

#include "dlss/dlss_client.h"
#include "dlss/dlss_gpu.h"
#include "dlss/dlss_jitter.h"

using d2vr::dlss::Client;
using d2vr::dlss::EyeInputs;

static void logfn(int level, const char* line) { printf("      [%s] %s\n", level == 0 ? "info" : level == 1 ? "warn" : "error", line); }

static ID3D11Device* dev = nullptr;
static ID3D11DeviceContext* ctx = nullptr;

struct Tex { ID3D11Texture2D* t = nullptr; uint32_t w = 0, h = 0; DXGI_FORMAT f = DXGI_FORMAT_UNKNOWN; };
static Tex make(uint32_t w, uint32_t h, DXGI_FORMAT f) {
    Tex t; t.w = w; t.h = h; t.f = f;
    D3D11_TEXTURE2D_DESC d = {}; d.Width = w; d.Height = h; d.MipLevels = 1; d.ArraySize = 1; d.Format = f;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    dev->CreateTexture2D(&d, nullptr, &t.t);
    return t;
}
static void upload(Tex& t, const void* data, uint32_t pitch) { ctx->UpdateSubresource(t.t, 0, nullptr, data, pitch, 0); }

// The output as luminance 0..1 (R8G8B8A8), read back through a staging copy.
static std::vector<float> readback(ID3D11Texture2D* src, uint32_t w, uint32_t h) {
    D3D11_TEXTURE2D_DESC d = {}; src->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ; d.MiscFlags = 0;
    ID3D11Texture2D* s = nullptr; dev->CreateTexture2D(&d, nullptr, &s);
    ctx->CopyResource(s, src);
    std::vector<float> out((size_t)w * h, 0.0f);
    D3D11_MAPPED_SUBRESOURCE m = {};
    if (SUCCEEDED(ctx->Map(s, 0, D3D11_MAP_READ, 0, &m))) {
        for (uint32_t y = 0; y < h; ++y) {
            const uint8_t* row = (const uint8_t*)m.pData + (size_t)y * m.RowPitch;
            for (uint32_t x = 0; x < w; ++x) {
                const uint8_t* p = row + x * 4;
                out[(size_t)y * w + x] = (0.2126f * p[0] + 0.7152f * p[1] + 0.0722f * p[2]) / 255.0f;
            }
        }
        ctx->Unmap(s, 0);
    }
    s->Release();
    return out;
}


#include <chrono>
#include <algorithm>
int wmain(int argc, wchar_t** argv) {
    if (argc != 5) return 2;
    const UINT w=_wtoi(argv[3]),h=_wtoi(argv[4]);
    if(w<128 || h<128 || w>4096 || h>4096) return 2;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
                               &dev,nullptr,&ctx))) return 3;
    Client c;
    d2vr::dlss::StartParams sp; sp.hostExe=argv[1]; sp.dataDir=argv[2]; sp.log=logfn;
    char why[256]{};
    if(!c.start(dev,sp,why,sizeof(why))) {printf("start failed %s\n",why);return 4;}
    Tex rgb[2]{make(w,h,DXGI_FORMAT_B8G8R8A8_UNORM),make(w,h,DXGI_FORMAT_B8G8R8A8_UNORM)};
    auto depth=make(w,h,DXGI_FORMAT_R32_FLOAT), motion=make(w,h,DXGI_FORMAT_R16G16_FLOAT);
    std::vector<uint32_t> zeros(w*h), z(w*h,0x3f000000);
    upload(depth,z.data(),w*4);upload(motion,zeros.data(),w*4);
    for(int e=0;e<2;++e) {
        const std::vector<uint32_t> v(w*h,e?0xffdddddd:0xff222222);
        upload(rgb[e],v.data(),w*4);
    }
    D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};
    ID3D11Query* query{};
    if(FAILED(dev->CreateQuery(&qd,&query))) return 5;
    auto drain=[&] {
        ctx->End(query);ctx->Flush();
        const auto limit=GetTickCount64()+5000;
        HRESULT hr;
        while((hr=ctx->GetData(query,nullptr,0,0))==S_FALSE && GetTickCount64()<limit) Sleep(0);
        return hr==S_OK;
    };
    for(int preset:{11,6}) {
        for(int e=0;e<2;++e) if(!c.build(e,w,h,w,h,DXGI_FORMAT_B8G8R8A8_UNORM,preset,why,sizeof(why))) {
            printf("build failed %s\n",why);return 6;
        }
        for(bool batch:{false,true,true,false}) {
            using Clock=std::chrono::steady_clock;
            auto start=Clock::now();
            constexpr int count=64;
            double submit=0;
            for(int n=-8;n<count;++n) {
                if(n==0){if(!drain())return 7;start=Clock::now();}
                EyeInputs in[2]{};
                auto a=Clock::now();
                for(int e=0;e<2;++e) {
                    in[e].color=rgb[e].t;in[e].depth=depth.t;in[e].motion=motion.t;
                    in[e].reset=n==-8;in[e].frameTimeMs=11.11f;
                    if(batch ? !c.stage_guides(ctx,e,in[e]) : !c.evaluate(ctx,e,in[e],why,sizeof(why))) {
                        printf("submit %s\n",why); return 8;
                    }
                }
                if(batch && !c.evaluate_pair(ctx,in,why,sizeof(why))) {printf("pair %s\n",why);return 9;}
                if(n>=0) submit+=std::chrono::duration<double,std::milli>(Clock::now()-a).count();
            }
            if(!drain())return 10;
            const auto ms=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
            const auto left=readback(c.output_texture(0),w,h),right=readback(c.output_texture(1),w,h);
            unsigned bad=0;
            for(size_t n=0;n<left.size();n+=127) if(left[n]>.3f || right[n]<.7f) ++bad;
            printf("%ux%u preset=%d pair=%d cpu=%.3f ms=%.3f bad=%u\n",w,h,preset,batch,submit/count,ms/count,bad);
            if(bad) return 11;
        }
    }
    c.stop();
    query->Release();depth.t->Release();motion.t->Release();
    for(auto& t:rgb)t.t->Release();
    ctx->Release();dev->Release();
    return 0;
}
