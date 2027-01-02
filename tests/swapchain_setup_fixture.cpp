// Offline simulator for the real EnsureSwapchains body, extracted by test_swapchain_setup.py.
// Compile with MSVC x86. No renderer, headset, runtime or game is loaded.
#include "txvr_start_reason.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <memory>
#include <new>
using UINT=unsigned;
using ULONGLONG=unsigned long long;
static ULONGLONG nowMs=1;
static ULONGLONG GetTickCount64(){return nowMs;}
static int locks, live, created, stopped, releases;
struct Ctx11Lock { explicit Ctx11Lock(int){++locks;} ~Ctx11Lock(){--locks;} };
struct ID3D11Texture2D {void Release(){assert(locks==1);--live;}};
struct XrSwapchainImageD3D11KHR { XrStructureType type; void* next; ID3D11Texture2D* texture; };
struct D3D11_TEXTURE2D_DESC {
    UINT Width, Height, MipLevels, ArraySize, Format;
    struct {UINT Count;} SampleDesc;
    UINT Usage, BindFlags;
};
enum { DXGI_FORMAT_B8G8R8A8_UNORM_SRGB=91, DXGI_FORMAT_B8G8R8A8_UNORM=87,
       D3D11_USAGE_DEFAULT=0, D3D11_BIND_SHADER_RESOURCE=1, D3D11_BIND_RENDER_TARGET=2 };
enum Failure { OK, NoFormats, FormatError, FormatGrowth, CreateError, NullChain, CountError,
               Empty, ImageError, Growth, NullTexture, Cache, View, Destroy };
static Failure failure;
static ID3D11Texture2D dummy;
static XrSwapchain g_swapchain[2];
static bool busy[2];
static XrSession g_xrSession{};
static ID3D11Texture2D **g_scImages[2], *g_eyeCache[2], *g_eyeRTV[2];
static UINT g_scCount[2],g_scWrite[2],g_eyeCacheW,g_eyeCacheH,g_scW,g_scH,g_renderW,g_renderH;
static bool g_eyePairReady,g_nisScalerFailed;
static int g_d3d11Multithread,g_nisMode,g_submitMode,g_nisEye,kNisScalerCS,kNisSharpenCS,NisEyeLog;
static void Log(const char*,...){}
static bool DlssEyeActive(){return false;}
static void DlssEyeCacheSize(UINT,UINT,UINT*,UINT*){}
static void DlssEyeReleaseSources(){assert(locks);++releases;}
static void NisEyeReleaseSources(){assert(locks);}
static bool NisInit(...){return false;}
static void StopDecoupledPresenter(){++stopped;}
static struct {bool active;void EnsureRing(UINT,UINT){}} g_xrDecoupled;
#define FAILED(x) ((x)<0)
struct Device {
    int alloc(ID3D11Texture2D** p,Failure stage) {
        if(failure==stage && busy[1])return -1;
        *p=&dummy;++live;return 0;
    }
    int CreateTexture2D(void*,void*,ID3D11Texture2D** p){return alloc(p,Cache);}
    int CreateRenderTargetView(void*,void*,ID3D11Texture2D** p){return alloc(p,View);}
} device;
static Device* g_dev11=&device;
#define xrDestroySwapchain mockDestroy
#define xrCreateSwapchain mockCreate
#define xrEnumerateSwapchainImages mockImages
#define xrEnumerateSwapchainFormats mockFormats
static XrResult mockDestroy(XrSwapchain sc){
    assert(!locks);
    int eye=int(sc)-1;
    assert(eye>=0 && eye<2 && busy[eye]);
    if(failure==Destroy && eye==1)return XR_ERROR_RUNTIME_FAILURE;
    busy[eye]=false;return XR_SUCCESS;
}
static XrResult mockCreate(XrSession,XrSwapchainCreateInfo* info,XrSwapchain* out){
    assert(!locks && info->format==91);
    int eye=busy[0]?1:0;
    assert(!busy[eye]);
    ++created;
    if(eye && failure==CreateError)return XR_ERROR_RUNTIME_FAILURE;
    if(eye && failure==NullChain)return XR_SUCCESS;
    busy[eye]=true;*out=XrSwapchain(eye+1);return XR_SUCCESS;
}
static XrResult mockFormats(XrSession,UINT capacity,UINT* count,int64_t* values){
    assert(!locks);
    *count=failure==NoFormats?0:2;
    if(!capacity)return XR_SUCCESS;
    if(failure==FormatError)return XR_ERROR_RUNTIME_FAILURE;
    if(failure==FormatGrowth){*count=3;return XR_SUCCESS;}
    values[0]=87;values[1]=91;return XR_SUCCESS;
}
static XrResult mockImages(XrSwapchain sc,UINT capacity,UINT* count,XrSwapchainImageBaseHeader* data){
    assert(!locks);
    Failure f=sc==2?failure:OK;
    *count=f==Empty?0:3;
    if(!capacity)return f==CountError?XR_ERROR_RUNTIME_FAILURE:XR_SUCCESS;
    if(f==ImageError)return XR_ERROR_SIZE_INSUFFICIENT;
    if(f==Growth){*count=4;return XR_SUCCESS;}
    auto images=reinterpret_cast<XrSwapchainImageD3D11KHR*>(data);
    for(UINT i=0;i<capacity;++i){
        assert(images[i].type==XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR && !images[i].next);
        images[i].texture=f==NullTexture && i==1?nullptr:&dummy;
    }
    return XR_SUCCESS;
}
#include "setup.inl"
int main(){
    UINT width=1600;
    for(int f=NoFormats;f<=View;++f){
        failure=Failure(f);
        ++width;
        assert(!EnsureSwapchains(width,900));
        assert(!locks && !busy[0] && !busy[1] && !live);
        for(int eye=0;eye<2;++eye){
            assert(!g_scImages[eye] && !g_scCount[eye] && !g_eyeRTV[eye] && !g_eyeCache[eye]);
        }
        int prior=stopped;
        failure=OK;nowMs+=499;
        assert(!EnsureSwapchains(width,900) && prior==stopped);
        nowMs+=5000;
        assert(EnsureSwapchains(width,900) && live==4 && busy[0] && busy[1]);
        assert(g_scCount[0]==3 && g_scCount[1]==3 && g_scImages[1][1]==&dummy);
        prior=created;
        assert(EnsureSwapchains(width,900) && created==prior);
    }
    failure=Destroy;
    assert(!EnsureSwapchains(++width,900) && busy[1] && !busy[0] && !live);
    failure=OK;nowMs+=501;
    assert(EnsureSwapchains(width,900));
    failure=NoFormats;
    assert(!EnsureSwapchains(++width,900) && !busy[0] && !busy[1] && !live);
    assert(releases==stopped && !locks);
    puts("PASS 13 stereo faults, partial cleanup, retry, cached reuse and lock boundaries");
    return 0;
}
