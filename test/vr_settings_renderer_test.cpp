// Actual renderer, real CPU-only GDI, fake XR receipts and D3D11 upload sink.
// No runtime, GPU adapter, Steam session or headset is opened by this fixture.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <windows.h>
#include <d3d11.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <algorithm>
#include <vector>
#include "../src/tx_eye_status.h"
#include <string>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include "../src/vr_settings.h"
#include "../src/txfg_runtime_state.h"
static unsigned checks;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL %d %s\n",__LINE__,#x);std::exit(1);}}while(0)
static XrInstance g_xrInstance=(XrInstance)1;
static XrSystemId g_xrSystem=1;
static XrSession g_xrSession=(XrSession)2;
static d2vr_settings::Panel g_vrSettings;
static auto g_adaptiveFPSMode=d2vr_adaptive::Mode::Off;
static int g_vrSettingsToggleKey=VK_INSERT;
static void Log(const char*,...){}
static int DlssEyeStateValue(){return 0;}
struct Ctx11Lock {explicit Ctx11Lock(void*){}};
static void* XrMultithread11(){return nullptr;}
static XrResult acquireResult=XR_SUCCESS,waitResult=XR_SUCCESS,releaseResult=XR_SUCCESS;
static XrResult destroyResult=XR_SUCCESS;
static int failStep=0;
static uint32_t layers=2,nextIndex=0;
static unsigned acquiredCalls,waitCalls,releasedCalls,destroyCalls,createdCalls;
static bool owned=false,ready=false;
static XrSwapchainCreateInfo createdInfo{};
XRAPI_ATTR XrResult XRAPI_CALL xrGetSystemProperties(XrInstance,XrSystemId,XrSystemProperties* p){
    if(failStep==1)return XR_ERROR_RUNTIME_FAILURE;
    p->graphicsProperties.maxLayerCount=layers;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrEnumerateSwapchainFormats(XrSession,uint32_t capacity,uint32_t* count,int64_t* formats){
    if(failStep==2)return XR_ERROR_RUNTIME_FAILURE;
    *count=1;if(capacity)formats[0]=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrCreateSwapchain(XrSession,const XrSwapchainCreateInfo* info,XrSwapchain* out){
    if(failStep==3)return XR_ERROR_RUNTIME_FAILURE;
    ++createdCalls;createdInfo=*info;*out=(XrSwapchain)3;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrEnumerateSwapchainImages(XrSwapchain,uint32_t capacity,uint32_t* count,XrSwapchainImageBaseHeader* data){
    if(failStep==4)return XR_ERROR_RUNTIME_FAILURE;
    *count=2;
    if(capacity){auto images=reinterpret_cast<XrSwapchainImageD3D11KHR*>(data);
        for(unsigned i=0;i<2;++i)images[i].texture=(ID3D11Texture2D*)(uintptr_t)(i+16);}
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrDestroySwapchain(XrSwapchain){
    ++destroyCalls;if(destroyResult==XR_SUCCESS)owned=ready=false;return destroyResult;
}
XRAPI_ATTR XrResult XRAPI_CALL xrAcquireSwapchainImage(XrSwapchain,const XrSwapchainImageAcquireInfo*,uint32_t* index){
    ++acquiredCalls;CHECK(!owned);
    if(XR_SUCCEEDED(acquireResult)){owned=true;ready=false;*index=nextIndex;}
    return acquireResult;
}
XRAPI_ATTR XrResult XRAPI_CALL xrWaitSwapchainImage(XrSwapchain,const XrSwapchainImageWaitInfo* info){
    ++waitCalls;CHECK(owned);CHECK(!ready);CHECK(info->timeout==0);
    if(XR_SUCCEEDED(waitResult)&&waitResult!=XR_TIMEOUT_EXPIRED)ready=true;
    return waitResult;
}
XRAPI_ATTR XrResult XRAPI_CALL xrReleaseSwapchainImage(XrSwapchain,const XrSwapchainImageReleaseInfo*){
    ++releasedCalls;CHECK(owned&&ready);
    if(XR_SUCCEEDED(releaseResult))owned=ready=false;return releaseResult;
}
struct UploadSink {
    void Flush(){}
    unsigned calls=0;uint64_t checksum=0;uint32_t firstPixel=0;
    void UpdateSubresource(ID3D11Texture2D*,UINT,const D3D11_BOX*,const void* pixels,UINT pitch,UINT){
        CHECK(owned&&ready);CHECK(pixels);CHECK(pitch==640*4);++calls;
        firstPixel=static_cast<const uint32_t*>(pixels)[0];
        checksum=0;const auto* bytes=static_cast<const unsigned char*>(pixels);
        for(unsigned i=0;i<640*360*4;++i)checksum=checksum*131+bytes[i];
    }
} sink;
static UploadSink* XrContext11(){return &sink;}
static BOOL CheckedDelete(HGDIOBJ object){
    const auto result=DeleteObject(object);
    CHECK(result);
    return result;
}
static BOOL CheckedDeleteDC(HDC dc){const auto result=DeleteDC(dc);CHECK(result);return result;}
static std::vector<std::wstring> drawnText;
struct DrawnBox {std::wstring text;int x,y,right,bottom;};
static std::vector<DrawnBox> drawnBoxes;
static BOOL CheckedTextOut(HDC dc,int x,int y,LPCWSTR text,int length){
    SIZE size{};CHECK(GetTextExtentPoint32W(dc,text,length,&size));
    drawnBoxes.push_back({{text,size_t(length)},x,y,x+int(size.cx),y+int(size.cy)});
    drawnText.emplace_back(text,length);return TextOutW(dc,x,y,text,length);
}
#define TextOutW CheckedTextOut
#define DeleteObject CheckedDelete
#define DeleteDC CheckedDeleteDC
#include "../src/vr_settings_renderer.inl"
#undef TextOutW
#undef DeleteObject
#undef DeleteDC
static void Reset(){
    destroyResult=XR_SUCCESS;g_vrSettingsRenderer.Reset();g_vrSettings.Close();
    g_vrSettings.Options().throwShortcutsConfigured=true;
    for(auto& pad:g_vrSettings.Options().pads)pad=txvr::hints::Family::Sense;
    acquireResult=waitResult=releaseResult=XR_SUCCESS;failStep=0;layers=2;nextIndex=0;
    acquiredCalls=waitCalls=releasedCalls=destroyCalls=createdCalls=0;sink={};
    g_adaptiveFPSMode=d2vr_adaptive::Mode::Off;
    CHECK(g_vrSettings.Toggle({{0,0,0,1},{0,1.6f,0}},(XrSpace)4));
}
static void SaveBitmap(const char* path){
    FILE* preview=nullptr;CHECK(fopen_s(&preview,path,"wb")==0);
    BITMAPFILEHEADER file{};file.bfType=0x4d42;file.bfOffBits=sizeof(file)+sizeof(BITMAPINFOHEADER);
    file.bfSize=file.bfOffBits+640*360*4;
    BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=640;info.biHeight=-360;
    info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
    CHECK(fwrite(&file,sizeof(file),1,preview)==1);CHECK(fwrite(&info,sizeof(info),1,preview)==1);
    CHECK(fwrite(g_vrSettingsRenderer.pixels,640*360*4,1,preview)==1);CHECK(fclose(preview)==0);
}
int main(){
    // Warm up real font/text drawing before checking repeated allocation growth.
    // Check every deletion receipt as well: GetObjectType on deleted handles
    // can still return a type here, so that is not our deletion oracle.
    XrCompositionLayerQuad warmup{};Reset();
    CHECK(RenderVrSettings(warmup)==VrSettingsRender::Ready);
    Reset();CHECK(g_weaponLaserRenderer.Render(warmup,true));
    CHECK(sink.firstPixel==0xFFFF4030);CHECK(!owned);
    {const auto dotPixels=static_cast<const uint32_t*>(g_weaponLaserRenderer.pixels);
    CHECK(dotPixels[32]==0 && dotPixels[32+15]==0);
    CHECK(dotPixels[8*640+32+8]==0xFFFFABA0);CHECK(dotPixels[8*640+32+2]==0xFFFF3020);}
    ReleaseVrSettingsRenderer();
    CHECK(GdiFlush());
    const DWORD resources=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    XrCompositionLayerQuad quad{};Reset();
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
    CHECK(sink.calls==1&&sink.checksum!=0);CHECK(!owned);
    // Save the actual DIB for visual review; it never contains game pixels.
    {
        FILE* preview=nullptr;CHECK(fopen_s(&preview,"vr-settings-preview.bmp","wb")==0);
        BITMAPFILEHEADER file{};file.bfType=0x4d42;
        file.bfOffBits=sizeof(file)+sizeof(BITMAPINFOHEADER);
        file.bfSize=file.bfOffBits+640*360*4;
        BITMAPINFOHEADER info{};info.biSize=sizeof(info);info.biWidth=640;info.biHeight=-360;
        info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
        CHECK(fwrite(&file,sizeof(file),1,preview)==1);
        CHECK(fwrite(&info,sizeof(info),1,preview)==1);
        CHECK(fwrite(g_vrSettingsRenderer.pixels,640*360*4,1,preview)==1);CHECK(fclose(preview)==0);
    }
    CHECK(createdInfo.width==640&&createdInfo.height==360);
    CHECK(quad.space==g_vrSettings.Surface().space&&quad.pose.position.z==-1.5f);
    CHECK(quad.eyeVisibility==XR_EYE_VISIBILITY_BOTH);
    CHECK(quad.subImage.imageRect.extent.width==640&&quad.subImage.imageRect.extent.height==360);
    CHECK(quad.size.width==1.28f&&quad.size.height==.72f);
    const auto checksum=sink.checksum;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);CHECK(sink.calls==1);
    nextIndex=1;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);CHECK(sink.calls==2);
    g_vrSettings.Options().nis=false;++g_vrSettings.Options().revision;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
    CHECK(sink.calls==3&&checksum!=sink.checksum);
    // The beam references the same released image without a new upload or XR
    // image transaction. Runtime caps and frame identity remain authoritative.
    for(uint32_t cap:{2u,3u}){
        Reset();layers=cap;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        g_vrSettings.Submitted(true);
        d2vr_menu::Aim a{};a.frame=1;a.time=1;a.space=(XrSpace)4;a.menu=a.tracked=true;
        a.pose={{0,0,0,1},{.2f,1.5f,0}};g_vrSettings.Input(a,g_adaptiveFPSMode);
        CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const unsigned uploads=sink.calls,acquires=acquiredCalls,releases=releasedCalls;
        XrCompositionLayerQuad beam{};XrPosef head{{0,0,0,1},{0,1.6f,0}};
        CHECK(g_vrSettingsRenderer.Laser(quad,1,head,beam)==(cap>=3));
        if(cap>=3){
            CHECK(beam.space==quad.space&&beam.subImage.swapchain==quad.subImage.swapchain);
            CHECK(beam.eyeVisibility==XR_EYE_VISIBILITY_BOTH&&beam.layerFlags==quad.layerFlags);
            CHECK(beam.subImage.imageRect.extent.width==1&&beam.subImage.imageRect.extent.height==1);
            auto p=g_vrSettings.Pointer().hit;
            CHECK(beam.subImage.imageRect.offset.x==p.x&&beam.subImage.imageRect.offset.y==p.y);
            const auto pixel=static_cast<const uint32_t*>(g_vrSettingsRenderer.pixels)[p.y*640+p.x];
            CHECK((pixel&0xffffff)==0x50f0ff);
            CHECK(!g_vrSettingsRenderer.Laser(quad,2,head,beam));
            auto other=quad;other.space=(XrSpace)9;CHECK(!g_vrSettingsRenderer.Laser(other,1,head,beam));
            waitResult=XR_TIMEOUT_EXPIRED;CHECK(RenderVrSettings(quad)==VrSettingsRender::Pending);
            CHECK(!g_vrSettingsRenderer.Laser(quad,1,head,beam));
            waitResult=XR_SUCCESS;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        }else CHECK(sink.calls==uploads&&acquiredCalls==acquires&&releasedCalls==releases);
    }
    // An image timeout stays acquired, never publishes, and is waited again.
    Reset();waitResult=XR_TIMEOUT_EXPIRED;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Pending);
    CHECK(acquiredCalls==1&&waitCalls==1&&releasedCalls==0&&sink.calls==0);
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Pending);CHECK(acquiredCalls==1);
    waitResult=XR_SUCCESS;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
    CHECK(acquiredCalls==1&&waitCalls==3&&releasedCalls==1&&sink.calls==1);
    // Release failure retains the exact acquired/waited image for retry.
    Reset();releaseResult=XR_ERROR_RUNTIME_FAILURE;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);
    releaseResult=XR_SUCCESS;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
    CHECK(acquiredCalls==1&&waitCalls==1&&releasedCalls==2&&sink.calls==1);
    Reset();nextIndex=5;CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);
    CHECK(sink.calls==0&&releasedCalls==1&&!owned);
    Reset();acquireResult=XR_ERROR_RUNTIME_FAILURE;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);CHECK(waitCalls==0&&releasedCalls==0);
    Reset();acquireResult=XR_SESSION_LOSS_PENDING;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);CHECK(sink.calls==0&&releasedCalls==1);
    Reset();waitResult=XR_ERROR_RUNTIME_FAILURE;
    CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);CHECK(releasedCalls==0);
    waitResult=XR_SUCCESS;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);CHECK(acquiredCalls==1);
    Reset();layers=1;CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);CHECK(createdCalls==0);
    for(int stage=1;stage<=4;++stage){Reset();failStep=stage;
        CHECK(RenderVrSettings(quad)==VrSettingsRender::Failed);CHECK(!g_vrSettingsRenderer.chain);}
    Reset();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
    destroyResult=XR_ERROR_RUNTIME_FAILURE;g_vrSettingsRenderer.Reset();CHECK(g_vrSettingsRenderer.chain!=XR_NULL_HANDLE);
    destroyResult=XR_SUCCESS;g_vrSettingsRenderer.Reset();CHECK(!g_vrSettingsRenderer.chain);
    for(bool polish:{false,true})for(unsigned page:{4u,5u,6u,7u,8u,9u,10u,11u,12u}){
        g_vrSettings.Options().reachGrab=false;
        g_vrSettings.Options().wrist=txvr::wrist::Side::Left;
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=page;++o.revision;
        drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const wchar_t* en[]={L"Calibrate gaze",L"Look at the dot",L"Support hand influence",L"Reach with your primary hand",L"Physical reload",L"Throwing objects",L"Left wrist",L"Gameplay profiles",L"Copy correction"};
        const wchar_t* pl[]={L"Kalibruj wzrok",L"Patrz na punkt",L"Wp\u0142yw drugiej",L"Si\u0119gnij",L"Prze\u0142adowanie",L"Rzucanie przedmiotami",L"Lewy nadgarstek",L"Profile rozgrywki",L"Kopiuj korekt\u0119"};
        auto contains=[&](const wchar_t* label){
            for(const auto& text:drawnText)if(text.find(label)!=std::wstring::npos)return true;
            return false;
        };
        CHECK(contains((polish?pl:en)[page-4]));
        CHECK(!contains((polish?en:pl)[page-4]));
        if(page==4) {
            const auto* px=static_cast<const uint32_t*>(g_vrSettingsRenderer.pixels);
            CHECK(px[171*640+562]==o.dot.pixel(8,8));
        }
        if(page==12){
            SaveBitmap(polish?"share-pl.bmp":"share-en.bmp");
            o.asking=true;o.offer=txvr::controls::Layout{true,true};++o.revision;drawnText.clear();
            CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
            CHECK(contains(polish?L"zamienione":L"swapped") && !contains((polish?pl:en)[8]));
            SaveBitmap(polish?"import-pl.bmp":"import-en.bmp");
            o.asking=false;o.offer.reset();++o.revision;
        }
        else if(page==11) {
            for(unsigned id=0;id<4;++id){
                CHECK(o.profiles.select(txvr::profiles::Id(id),o));++o.revision;drawnText.clear();
                CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
                CHECK(contains(polish?L"Symulacja":L"Simulation"));
                if(id==2){
                    CHECK(contains(polish?L"Prze\u0142adowanie: uproszczone":L"Reload: Assisted"));
                    SaveBitmap(polish?"profiles-pl.bmp":"profiles-en.bmp");
                }
                if(id==3) {
                    CHECK(contains(polish?L"Rzut: ruch r\u0119ki":L"Throw: Swing"));
                    SaveBitmap(polish?"simulation-pl.bmp":"simulation-en.bmp");
                }
            }
            o.fingerCurl=false;++o.revision;drawnText.clear();
            CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
            CHECK(contains(polish?L"Reset profilu":L"Reset profile"));
            CHECK(o.profiles.select(txvr::profiles::Id::Custom,o));
        } else if(page==10) {
            const auto* px=static_cast<const uint32_t*>(g_vrSettingsRenderer.pixels);
            CHECK(px[(75+50)*640+394]==0xffff6064u);
            SaveBitmap(polish?"wrist-pl.bmp":"wrist-en.bmp");
        } else if(page==9) {
            CHECK(contains(polish?L"Chwyt: przycisk":L"Grab: Grip button"));
            SaveBitmap(polish?"throws-pl.bmp":"throws-en.bmp");
            o.reachGrab=true;++o.revision;drawnText.clear();
            CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
            CHECK(contains(L"12 cm") && contains(polish?L"Chwyt: wyci\u0105gnij":L"Grab: Reach"));
            SaveBitmap(polish?"reach-pl.bmp":"reach-en.bmp");
        }
        else if(page==8)SaveBitmap(polish?"reload-pl.bmp":"reload-en.bmp");
        else if(page==7)SaveBitmap(polish?"holsters-pl.bmp":"holsters-en.bmp");
        else if(page==6) {
            CHECK(contains(polish?L"Palce: gra":L"Fingers: Game"));
            o.fingerCurl=true;++o.revision;drawnText.clear();
            CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
            CHECK(contains(polish?L"Palce: kontrolery":L"Fingers: Controllers"));
            SaveBitmap(polish?"hands-pl.bmp":"hands-en.bmp");
            o.fingerCurl=false;
        }
        else SaveBitmap(polish?(page==4?"aim-pl.bmp":"wizard-pl.bmp"):(page==4?"aim-en.bmp":"wizard-en.bmp"));
    }
    // Exercise actual TextOut calls for every page and language, including errors.
    for(bool polish:{false,true})for(unsigned page=0;page<3;++page) {
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=page;++o.revision;
        drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        auto has=[&](const wchar_t* label){return std::find(drawnText.begin(),drawnText.end(),label)!=drawnText.end();};
        CHECK(has(polish?L"Obraz":L"Video"));CHECK(has(polish?L"Sterowanie":L"Controls"));
        CHECK(has(polish?L"Zamknij":L"Close"));CHECK(!has(polish?L"Close":L"Zamknij"));
        if(page==1)CHECK(has(polish?L"[x] Polski tekst gry i menu VR":L"[ ] Polish game text and VR menu"));
        if(!polish)for(const auto& text:drawnText)for(wchar_t c:text)CHECK(c<128);
        o.failed=true;++o.revision;drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        CHECK(has(polish?L"B\u0142\u0105d zapisu ustawie\u0144":L"Could not save/apply settings"));
        o.failed=false;
    }
    for(bool polish:{false,true})for(unsigned value:{0u,1u,2u}) {
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=2;o.cinemaMode=value;++o.revision;
        drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const wchar_t* en[]={L"Mode: Automatic",L"Mode: VR (saved)",L"Mode: Cinema (saved)"};
        const wchar_t* pl[]={L"Tryb: Automatyczny",L"Tryb: VR (zapisany)",L"Tryb: Kino (zapisany)"};
        CHECK(std::find(drawnText.begin(),drawnText.end(),polish?pl[value]:en[value])!=drawnText.end());
    }
    for(bool polish:{false,true})for(unsigned value:{0u,1u,2u}) {
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=2;o.weaponLaser=value;++o.revision;
        drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const wchar_t* en[]={L"Aim indicator: Off",L"Aim indicator: Laser",L"Aim indicator: Dot"};
        const wchar_t* pl[]={L"Celowanie: Wy\u0142.",L"Celowanie: Laser",L"Celowanie: Punkt"};
        CHECK(std::find(drawnText.begin(),drawnText.end(),polish?pl[value]:en[value])!=drawnText.end());
    }
    for(bool polish:{false,true})for(bool enabled:{false,true}) {
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=2;
        o.tentacleControllerGuide=enabled;o.tentacleButtonThrow=!enabled;++o.revision;
        drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const auto has=[&](const wchar_t* text){
            return std::find(drawnText.begin(),drawnText.end(),text)!=drawnText.end();
        };
        CHECK(has(polish?
            (enabled?L"[x] Celowanie mack\u0105 lew\u0105 r\u0119k\u0105":L"[ ] Celowanie mack\u0105 lew\u0105 r\u0119k\u0105"):
            (enabled?L"[x] Left-hand tentacle aiming guide":L"[ ] Left-hand tentacle aiming guide")));
        CHECK(has(polish?
            (enabled?L"[ ] Rzut mack\u0105: L1 + L3":L"[x] Rzut mack\u0105: L1 + L3"):
            (enabled?L"[ ] Tentacle throw: L1 + L3":L"[x] Tentacle throw: L1 + L3")));
    }
    for(bool polish:{false,true}){
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=2;o.leftHanded=o.swapSticks=false;
        for(auto& pad:o.pads)pad=txvr::hints::Family::Touch;
        ++o.revision;drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        CHECK(std::any_of(drawnText.begin(),drawnText.end(),[&](const std::wstring& s){
            return s.find(polish?L"L chwyt + L klik":L"L grip + L click")!=s.npos;}));
        SaveBitmap(polish?"touch-pl.bmp":"touch-en.bmp");
        o.page=0;o.supersample=200;++o.revision;CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        SaveBitmap(polish?"scale-pl.bmp":"scale-en.bmp");
        o.supersample=100;
    }
    // Left-handed mode and swapped sticks: both rows, hints that name the
    // controls the player will use, and no label outside its row or the panel.
    for(bool tap:{false,true})for(bool polish:{false,true})for(unsigned bits=0;bits<4;++bits) {
        const bool lh=(bits&1)!=0,ss=(bits&2)!=0;
        Reset();auto& o=g_vrSettings.Options();o.polishText=polish;o.page=2;o.leftHanded=lh;o.swapSticks=ss;
        o.tentacleTapThrow=tap;o.tentacleControllerGuide=o.tentacleButtonThrow=false;
        o.headRelativeMovement=true;++o.revision; // longest left label
        drawnText.clear();drawnBoxes.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const auto has=[&](const std::wstring& text){return std::find(drawnText.begin(),drawnText.end(),text)!=drawnText.end();};
        const std::wstring off=lh?L"R1":L"L1",gun=lh?L"L1":L"R1",click=ss?L"R3":L"L3";
        CHECK(has((lh?L"[x] ":L"[ ] ")+std::wstring(polish?L"Tryb lewor\u0119czny":L"Left-handed mode")));
        CHECK(has((ss?L"[x] ":L"[ ] ")+std::wstring(polish?L"Zamie\u0144 ga\u0142ki":L"Swap sticks")));
        CHECK(has((polish?L"[ ] Rzut mack\u0105: ":L"[ ] Tentacle throw: ")+off+L" + "+click));
        CHECK(has(polish?(lh?L"[ ] Celowanie mack\u0105 praw\u0105 r\u0119k\u0105":L"[ ] Celowanie mack\u0105 lew\u0105 r\u0119k\u0105"):
            (lh?L"[ ] Right-hand tentacle aiming guide":L"[ ] Left-hand tentacle aiming guide")));
        if(!polish) {
            if(tap) {
                CHECK(has(off+L": grab, tap again: throw. "+gun+L" + swing: slash."));
                CHECK(has(L"Tap throw: gaze when available, otherwise controller."));
            } else CHECK(has(off+L": grab and throw. "+gun+L" + swing: slash."));
            CHECK(has(off+L" + "+(ss?L"left":L"right")+L" stick: D-pad (execution choice)."));
            CHECK(has(gun+(lh?L" + Square/Triangle / Cross/Circle":L" + Cross/Circle / Square/Triangle")+L": set in [Input] ComboR1*."));
        } else {
            if(tap) {
                CHECK(has(off+L": chwyt, drugi klik: rzut. "+gun+L" + machni\u0119cie: ci\u0119cie."));
                CHECK(has(L"Rzut po klikni\u0119ciu: wzrok, bez sygna\u0142u kontroler."));
            } else CHECK(has(off+L": chwyt i rzut. "+gun+L" + machni\u0119cie: ci\u0119cie."));
            CHECK(has(off+L" + "+(ss?L"lewa":L"prawa")+L" ga\u0142ka: krzy\u017cak (wyb\u00f3r egzekucji)."));
        }
        using namespace d2vr_settings;
        for(const auto& b:drawnBoxes) {
            CHECK(b.right<=Width && b.bottom<=Height);
            for(unsigned row=0;row<2;++row)if(b.y>=ControlRect(row).y && b.y<ControlRect(row).y+ControlRect(row).h) {
                const auto half=HalfRect(ControlRect(row),b.x>=370);CHECK(b.right<=half.x+half.w);
            }
            if(b.y>=274 && b.text!=(polish?L"Zamknij":L"Close"))CHECK(b.right<=CloseRect.x || b.y+3>=CloseRect.y+CloseRect.h); // 3 px: font leading
        }
        for(size_t i=0;i<drawnBoxes.size();++i)for(size_t j=i+1;j<drawnBoxes.size();++j)
            if(drawnBoxes[i].y>=274 && drawnBoxes[j].y>=274 && drawnBoxes[i].x<CloseRect.x && drawnBoxes[j].x<CloseRect.x)
                CHECK(std::abs(drawnBoxes[i].y-drawnBoxes[j].y)>=16); // hints no longer overprint the status line
        if(bits==0 || bits==3)SaveBitmap(polish?(bits?"controls-pl-left.bmp":"controls-pl.bmp"):(bits?"controls-en-left.bmp":"controls-en.bmp"));
    }
    using F=txvr::hints::Family;
    for(unsigned family=0;family<4;++family)for(unsigned bits=0;bits<4;++bits)
    for(bool tap:{false,true})for(bool pl:{false,true}){
        Reset();auto& o=g_vrSettings.Options();o.page=2;o.polishText=pl;
        o.leftHanded=(bits&1)!=0;o.swapSticks=(bits&2)!=0;o.tentacleTapThrow=tap;
        o.pads[0]=family==0?F::Generic:family==1?F::Index:F::Touch;
        o.pads[1]=family==0?F::Generic:family==2?F::Touch:F::Index;
        ++o.revision;drawnBoxes.clear();drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const auto contains=[&](const std::wstring& part){
            return std::any_of(drawnText.begin(),drawnText.end(),[&](const auto& t){return t.find(part)!=t.npos;});};
        const auto pair=family==0?(pl?L"przyciski":L"face buttons"):
            family==1?(o.leftHanded?L"L A/B / R A/B":L"R A/B / L A/B"):
            family==2?(o.leftHanded?L"X/Y / A/B":L"A/B / X/Y"):
                      (o.leftHanded?L"X/Y / R A/B":L"R A/B / X/Y");
        CHECK(contains(std::wstring(pair)+L": "));
        const auto grip=o.leftHanded?(pl?L"P chwyt":L"R grip"):(pl?L"L chwyt":L"L grip");
        const auto click=o.swapSticks?(pl?L"P klik":L"R click"):(pl?L"L klik":L"L click");
        CHECK(contains(std::wstring(grip)+L" + "+click));
        for(const auto& b:drawnBoxes){
            using namespace d2vr_settings;
            CHECK(b.right<=Width && b.bottom<=Height);
            if(b.y>=274 && b.text!=(pl?L"Zamknij":L"Close")){
                if(b.right>CloseRect.x&&b.y+3<CloseRect.y+CloseRect.h)
                    std::printf("overflow %d y %d family %u bits %u tap %d pl %d\n",b.right,b.y,family,bits,tap,pl);
                CHECK(b.right<=CloseRect.x||b.y+3>=CloseRect.y+CloseRect.h);
            }
        }
        if(family==1&&bits==3&&tap)SaveBitmap(pl?"index-pl.bmp":"index-en.bmp");
    }
    for(unsigned flags=0;flags<128;++flags){
        Reset();auto& o=g_vrSettings.Options();o.page=2;o.polishText=false;
        o.throwStyle=(flags&64)?txvr::interaction::ThrowMode::Motion:txvr::interaction::ThrowMode::Aim;
        o.tentacleButtonThrow=flags&1;o.tentacleTapThrow=flags&2;o.tentacleControllerGuide=flags&4;
        o.gazeForThrow=flags&8;o.gazeForGrab=flags&16;o.headFallback=flags&32;
        ++o.revision;drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
        const auto has=[&](const wchar_t* t){return std::find(drawnText.begin(),drawnText.end(),t)!=drawnText.end();};
        if(flags&1)CHECK(has(L"Button throw: aim with the off-hand controller."));
        else if(flags&2)CHECK(has((flags&28)==24?L"Tap throw: gaze when available, otherwise controller.":L"Tap throw: aim with the controller."));
        else if(flags&64)CHECK(has(L"Object throw: swing in the intended direction."));
        else if(flags&8)CHECK(has((flags&32)?L"Throw: gaze when available, otherwise head direction.":L"Throw: gaze when available, otherwise controller."));
        else CHECK(has((flags&32)?L"Throw: aim with your head.":L"Throw: aim with the controller."));
    }
    Reset();auto& inactive=g_vrSettings.Options();inactive.page=2;inactive.polishText=false;
    inactive.throwShortcutsConfigured=false;inactive.tentacleTapThrow=true;inactive.tentacleButtonThrow=true;
    ++inactive.revision;drawnText.clear();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);
    CHECK(std::find(drawnText.begin(),drawnText.end(),L"Tap and button throws are off in this build or profile.")!=drawnText.end());
    // Repeated opens/stops must release GDI handles, without a GPU/runtime.
    for(unsigned i=0;i<30;++i){Reset();CHECK(RenderVrSettings(quad)==VrSettingsRender::Ready);}
    Reset();CHECK(g_weaponLaserRenderer.Render(quad,true));
    CHECK(sink.firstPixel==0xFFFF4030);CHECK(!owned);
    {const auto dotPixels=static_cast<const uint32_t*>(g_weaponLaserRenderer.pixels);
    CHECK(dotPixels[32]==0 && dotPixels[32+15]==0);
    CHECK(dotPixels[8*640+32+8]==0xFFFFABA0);CHECK(dotPixels[8*640+32+2]==0xFFFF3020);}
    ReleaseVrSettingsRenderer();
    CHECK(GdiFlush());
    const auto after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS);
    std::printf("GDI baseline=%lu after=%lu\n",resources,after);
    CHECK(after==resources);
    std::printf("PASS actual VR settings renderer %u checks\n",checks);
}
