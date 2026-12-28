// Test-only OpenXR runtime. Loaded only through a per-process XR_RUNTIME_JSON.
// It owns real D3D11 swapchains, reads the frames presented by the game and
// checks ordering and dimensions. No driver or registry changes.
#include "common.hpp"
#include "panel_input.hpp"
#include <openxr/openxr_loader_negotiation.h>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <chrono>
#include <thread>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <memory>
#include <cstdint>

namespace lab {
using namespace vr;
using Clock=std::chrono::steady_clock;
constexpr XrVersion version=XR_MAKE_VERSION(1,0,34);
constexpr XrDuration period=11111111;
template<class T> T handle(uintptr_t n){return reinterpret_cast<T>(n);}
static XrInstance instance=handle<XrInstance>(1);
static XrSession session=handle<XrSession>(2);
constexpr XrSystemId sys=1;
static XrSpace local=handle<XrSpace>(3);
static XrActionSet set=handle<XrActionSet>(4);
static int frame=0,received=0,phase=0,failures=0,total=0,haptics=0;
static bool running=false;
static std::deque<XrSessionState> events;
static std::unordered_map<XrPath,std::string> paths;
static std::unordered_map<XrAction,std::string> actions;
struct Point {int hand; bool grip;};
static std::unordered_map<XrSpace,Point> spaces;
static ComPtr<ID3D11Device> device;
static std::string scenario="demo";
static int step=0;
static Clock::time_point start;
static std::unordered_set<int> shots;
static std::filesystem::path folder;
static std::ofstream logFile;
// The device test announces an optional extension before xrCreateSession.
// Keep the other scenarios on the baseline OpenXR 1.0 profile.
static bool plusEnabled=false,profilePending=false;
static XrPath plusProfile=XR_NULL_PATH;
static int originEvent=0;
static bool retried=false;
bool deviceTest() {
    const char* scene=std::getenv("TINYVR_SCENE");
    return scene && !std::strcmp(scene,"device");
}
bool asymmetric(){return scenario=="tracking" || scenario=="device" || scenario=="comfort";}
const Pose previousFromNew{{.28f,-.12f,.39f},Quat::axis(Y,.37f)};
// Compute raw poses in the changed LOCAL reference space. The simulated
// physical headset and both hands remain stationary across the transition.
Pose runtimePose(Pose p) {
    if(scenario!="device" || frame<21)return p;
    Quat inv=previousFromNew.q.inverse();
    return {inv.rotate(p.p-previousFromNew.p),inv*p.q};
}

template<class ...Args> void log(Args&&...args) {
    (logFile<<...<<args)<<'\n';
    logFile.flush();
}
XrResult invalid(const char* msg) {
    ++failures;log("FAIL frame=",frame," ",msg);
    return XR_ERROR_VALIDATION_FAILURE;
}
struct Chain {
    static constexpr int count=3;
    ComPtr<ID3D11Texture2D> textures[count];
    int w=0,h=0,index=-1,phase=0,lastFrame=-1;
    DXGI_FORMAT format{};
};
static std::vector<std::unique_ptr<Chain>> swaps;
Chain* target(XrSwapchain c) {return reinterpret_cast<Chain*>(c);}
XrTime timeNow(){return 1000000000ll+frame*period;}
int hand(XrPath p) {return paths[p].find("/right")!=std::string::npos;}
float smooth(float a,float b,float x) {
    float t=std::clamp((x-a)/(b-a),0.f,1.f);
    return t*t*(3-2*t);
}
float arc(float a,float b,float x) {
    return std::sin(smooth(a,b,x)*pi);
}
// Longer sequence for an eye-level desktop walkthrough. All interaction
// still goes through OpenXR actions and the normal in-game controls.
float trigger(int side) {
    if(auto ui=MenuInput(scenario,frame);ui.active)return ui.trigger[side];
    if(scenario=="device")return side?frame>=42 && frame<=52:frame>=29 && frame<=37;
    if(scenario=="tour")return side?frame>=300 && frame<396:frame>=600 && frame<839;
    if(scenario=="rope")return side==0 && frame>=38 && frame<326;
    if(scenario=="tug")return side==0 && frame>=38 && frame<258;
    if(scenario=="loss")return side==1 && frame>15 && frame<90;
    if(scenario=="demo" && side==0)return frame>=275 && frame<437;
    if(scenario=="demo" || scenario=="cut" || scenario=="vertical")return side==1 && frame>=80 && frame<146;
    return 0;
}
float aimedX(int side) {
    float sweep=0.f;
    if(side==1 && scenario=="tour")sweep=.248f*(smooth(307,378,frame)-smooth(416,543,frame));
    if(side==1 && (scenario=="demo" || scenario=="cut" || scenario=="vertical")) {
        sweep=.29f*(smooth(84,118,frame)-smooth(147,202,frame));
    }
    return scenario=="vertical"?0.f:sweep;
}
Pose head() {
    if(auto ui=MenuInput(scenario,frame);ui.active)
        return {{ui.lean,1.60f,0},Quat::axis(Z,ui.tilt)};
    if(scenario=="device") {
        float t=smooth(64,80,frame);
        return {{.135f*t,1.60f,0},Quat::axis(Z,-.16f*t)};
    }
    if(scenario=="explore"){
        float lean=arc(20,246,frame);
        float sweep=arc(170,407,frame);
        float lift=arc(92,390,frame);
        return {{.076f*lean,1.60f+.018f*lift,-.060f*lean},
                Quat::axis(Y,-.27f*lean+.46f*sweep)*Quat::axis(X,-.17f*lean+.33f*lift)*Quat::axis(Z,.036f*sweep)};
    }
    if(scenario=="tour"){
        float gaze=arc(8,242,frame);
        float center=smooth(172,306,frame)-smooth(1250,1440,frame);
        float yaw=.72f*gaze-.295f*center-.13f*arc(428,700,frame)-.24f*arc(861,1265,frame);
        float pitch=.52f*gaze-.07f*center+.08f*arc(451,625,frame)+.36f*arc(1220,1440,frame);
        float lean=.105f*arc(305,500,frame)-.07f*arc(575,800,frame);
        return {{lean,1.6f-.055f*arc(442,616,frame),-.095f*arc(263,669,frame)},
                Quat::axis(Y,yaw)*Quat::axis(X,pitch)*Quat::axis(Z,.037f*gaze-.32f*lean)};
    }
    float k=arc(10,74,frame);
    if(scenario=="still" || scenario=="linear" || scenario=="fall" || scenario=="walk" || scenario=="tug" || scenario=="turn")k=0;
    if(scenario=="demo")k+=.68f*arc(90,177,frame)-.5f*arc(204,264,frame);
    return {{.145f*k,1.6f+.068f*k,-.09f*k},
            Quat::axis(Y,-.21f*k)*Quat::axis(X,.125f*k)*Quat::axis(Z,.09f*k)};
}
Pose tracked(int side,bool grip) {
    if(auto ui=MenuInput(scenario,frame);ui.active)return ui.handPose(side,grip);
    float sideSign=side?1.f:-1.f;
    if(scenario=="device") {
        Vec p{.24f*sideSign,1.32f,-.44f};
        Vec d=Vec{.67f*sideSign,1.52f,-2.56f}-p;
        Quat q=Quat::axis(Y,heading(d))*Quat::axis(X,std::atan2(d.y,std::hypot(d.x,d.z)));
        // The origin of the physical grip is below the barrel.
        return grip?Pose{p-q.up()*.055f,q*Quat::axis(X,-.60f)}:Pose{p,q};
    }
    float pitch=.028f;
    if(scenario=="vertical" && side)pitch+=.29f*(smooth(84,118,frame)-smooth(147,202,frame));
    float yaw=side?-.504f:-.531f;
    if(scenario=="demo") {
        if(!side)yaw+=.85f*(1-smooth(206,267,frame)+smooth(440,505,frame));
        if(side)yaw+=.20f*arc(200,334,frame);
    }
    if(scenario=="tour"){
        float grab=smooth(456,582,frame)-smooth(840,943,frame);
        float laser=smooth(161,289,frame)-smooth(403,530,frame);
        float rocket=smooth(807,915,frame)-smooth(1194,1320,frame);
        yaw=side?-.085f-.419f*(laser+rocket):-.073f-.458f*grab;
        pitch=side?-.155f+.183f*laser+.145f*rocket:-.11f+.207f*grab;
    }
    if(!side && scenario!="demo" && scenario!="rope" && scenario!="tug" && scenario!="tour")yaw=.28f;
    yaw-=aimedX(side);
    Quat q=Quat::axis(Y,yaw)*Quat::axis(X,pitch);
    Vec p{.27f*sideSign,1.32f,-.42f};
    if(!side && (scenario=="demo" || scenario=="tug")){
        float t=scenario=="demo"?smooth(334,385,frame)-smooth(440,488,frame):
                                  smooth(117,178,frame)-smooth(260,310,frame);
        p.z+=.20f*t;p.x-=.075f*t;
    }
    if(scenario=="explore"){
        float f=frame/90.f;
        p={.232f*sideSign,1.327f+.018f*std::sin(1.75f*f+side),-.477f+.014f*std::sin(1.65f*f)};
        q=Quat::axis(Y,-sideSign*.046f-.063f*std::sin(2.1f*f+side))*
          Quat::axis(X,-.19f+.075f*std::sin(1.2f*f))*Quat::axis(Z,-sideSign*.18f);
    }
    if(scenario=="tour"){
        float pull=smooth(680,754,frame)-smooth(845,937,frame);
        float grab=smooth(459,582,frame)-smooth(840,943,frame);
        float use=smooth(180,283,frame)-smooth(440,557,frame)+smooth(808,908,frame)-smooth(1206,1330,frame);
        float sweep=smooth(311,378,frame)-smooth(416,537,frame);
        float f=frame/90.f;
        p.x=side?.23f+.038f*use+.060f*sweep:-.24f+.050f*grab-.025f*pull;
        p.y=1.335f+.012f*std::sin(2.f*f+side)+(side?.058f*use:.074f*grab);
        p.z=side?-.46f-.04f*use:-.46f-.064f*grab+.210f*pull;
        q=q*Quat::axis(Z,side?-.14f+.19f*sweep:.16f-.26f*grab);
    }
    if(grip) return {p-q.forward()*.025f,q*Quat::axis(X,-.60f)};
    return {p,q};
}
template<class T>void put(std::ostream& out,T value){out.write(reinterpret_cast<const char*>(&value),sizeof(value));}
bool capture(Chain& s,int eye) {
    auto color=s.textures[s.index].Get();
    D3D11_TEXTURE2D_DESC d{};color->GetDesc(&d);
    d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;d.BindFlags=d.MiscFlags=0;
    ComPtr<ID3D11Texture2D> staging;
    if(FAILED(device->CreateTexture2D(&d,nullptr,&staging)))return false;
    ComPtr<ID3D11DeviceContext> ctx;device->GetImmediateContext(&ctx);
    ctx->CopyResource(staging.Get(),color);
    D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&map)))return false;
    char name[64];std::snprintf(name,sizeof name,"eye-%04d-%c.bmp",frame,eye?'R':'L');
    std::ofstream out(folder/name,std::ios::binary);
    int stride=(s.w*3+3)&~3;
    put<uint16_t>(out,0x4d42);put<uint32_t>(out,54+stride*s.h);put<uint32_t>(out,0);
    put<uint32_t>(out,54);put<uint32_t>(out,40);put<int32_t>(out,s.w);put<int32_t>(out,-s.h);
    put<uint16_t>(out,1);put<uint16_t>(out,24);put<uint32_t>(out,0);put<uint32_t>(out,stride*s.h);
    for(int i=0;i<4;i++)put<int32_t>(out,0);
    std::vector<unsigned char> row(stride);
    const int red=(d.Format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || d.Format==DXGI_FORMAT_B8G8R8A8_UNORM)?2:0;
    int lo=255,hi=0;
    for(int y=0;y<s.h;y++){
        auto pix=static_cast<const unsigned char*>(map.pData)+y*map.RowPitch;
        for(int x=0;x<s.w;x++) {
            row[x*3]=pix[x*4+2-red];row[x*3+1]=pix[x*4+1];row[x*3+2]=pix[x*4+red];
            hi=std::max(hi,int(row[x*3+1]));lo=std::min(lo,int(row[x*3+1]));
        }
        out.write(reinterpret_cast<const char*>(row.data()),stride);
    }
    ctx->Unmap(staging.Get(),0);
    log("image ",name," range ",lo,"..",hi);
    return out.good() && hi-lo>25;
}
}
using namespace lab;

#define XR_FN(name) XRAPI_ATTR XrResult XRAPI_CALL name

extern "C" {
XR_FN(xrEnumerateInstanceExtensionProperties)(const char* layer,uint32_t cap,uint32_t* count,XrExtensionProperties* out) {
    if(layer)return XR_ERROR_API_LAYER_NOT_PRESENT;
    *count=deviceTest()?2:1;
    if(!cap)return XR_SUCCESS;
    if(cap<*count)return XR_ERROR_SIZE_INSUFFICIENT;
    std::strcpy(out[0].extensionName,XR_KHR_D3D11_ENABLE_EXTENSION_NAME);out[0].extensionVersion=9;
    if(*count==2) {
        std::strcpy(out[1].extensionName,XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME);
        out[1].extensionVersion=XR_META_touch_controller_plus_SPEC_VERSION;
    }
    return XR_SUCCESS;
}
XR_FN(xrCreateInstance)(const XrInstanceCreateInfo* info,XrInstance* out) {
    if(!std::getenv("TINYVR_LAB"))return XR_ERROR_RUNTIME_FAILURE;
    if(std::strcmp(info->applicationInfo.applicationName,"TinyAndBigVR"))return XR_ERROR_RUNTIME_FAILURE;
    plusEnabled=false;
    for(uint32_t i=0;i<info->enabledExtensionCount;i++) {
        if(!std::strcmp(info->enabledExtensionNames[i],XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME)) {
            if(!deviceTest())return XR_ERROR_EXTENSION_NOT_PRESENT;
            plusEnabled=true;
        }
    }
    *out=instance;
    return XR_SUCCESS;
}
XR_FN(xrDestroyInstance)(XrInstance) {return XR_SUCCESS;}
XR_FN(xrGetInstanceProperties)(XrInstance,XrInstanceProperties* out){
    out->runtimeVersion=version;std::strcpy(out->runtimeName,"TinyVRLab - SIMULADO");return XR_SUCCESS;
}
XR_FN(xrGetSystem)(XrInstance,const XrSystemGetInfo*,XrSystemId* out){*out=sys;return XR_SUCCESS;}
XR_FN(xrGetSystemProperties)(XrInstance,XrSystemId,XrSystemProperties* p){
    p->systemId=sys;p->vendorId=0;std::strcpy(p->systemName,"Teste local sem headset");
    p->graphicsProperties={4096,4096,4};p->trackingProperties={XR_TRUE,XR_TRUE};return XR_SUCCESS;
}
XR_FN(xrGetD3D11GraphicsRequirementsKHR)(XrInstance,XrSystemId,XrGraphicsRequirementsD3D11KHR* out){
    ComPtr<IDXGIFactory1> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))return XR_ERROR_RUNTIME_FAILURE;
    ComPtr<IDXGIAdapter1> adapter;
    for(UINT i=0;SUCCEEDED(factory->EnumAdapters1(i,adapter.ReleaseAndGetAddressOf()));i++){
        DXGI_ADAPTER_DESC1 desc{};adapter->GetDesc1(&desc);
        if(desc.VendorId!=0x10de)continue;
        out->adapterLuid=desc.AdapterLuid;out->minFeatureLevel=D3D_FEATURE_LEVEL_11_0;
        return XR_SUCCESS;
    }
    return XR_ERROR_GRAPHICS_DEVICE_INVALID;
}
XR_FN(xrCreateSession)(XrInstance,const XrSessionCreateInfo* info,XrSession* out) {
    auto binding=static_cast<const XrGraphicsBindingD3D11KHR*>(info->next);
    if(!binding || binding->type!=XR_TYPE_GRAPHICS_BINDING_D3D11_KHR || !binding->device)return XR_ERROR_GRAPHICS_DEVICE_INVALID;
    device=binding->device;
    const char* root=std::getenv("TINYVR_OUT");
    if(!root) return XR_ERROR_RUNTIME_FAILURE;
    folder=std::filesystem::path(root);
    logFile.open(folder/"runtime.log",std::ios::trunc);
    if(auto s=std::getenv("TINYVR_SCENE"))scenario=s;
    total=int(config("TINYVR_FRAMES",890,3,20000));
    step=int(config("TINYVR_RECORD_STEP",0,0,90));
    if(auto list=std::getenv("TINYVR_SHOTS")){
        std::stringstream csv(list);std::string val;
        while(std::getline(csv,val,','))shots.insert(std::atoi(val.c_str()));
    }
    log("start ",scenario," frames=",total);
    *out=session;
    events.push_back(XR_SESSION_STATE_IDLE);events.push_back(XR_SESSION_STATE_READY);
    return XR_SUCCESS;
}
XR_FN(xrBeginSession)(XrSession,const XrSessionBeginInfo*) {
    if(running)return XR_ERROR_SESSION_RUNNING;
    running=true;start=Clock::now();
    profilePending=scenario=="device";
    events.push_back(XR_SESSION_STATE_SYNCHRONIZED);events.push_back(XR_SESSION_STATE_VISIBLE);
    events.push_back(XR_SESSION_STATE_FOCUSED);return XR_SUCCESS;
}
XR_FN(xrRequestExitSession)(XrSession){events.push_back(XR_SESSION_STATE_STOPPING);return XR_SUCCESS;}
XR_FN(xrEndSession)(XrSession){
    running=false;events.push_back(XR_SESSION_STATE_IDLE);events.push_back(XR_SESSION_STATE_EXITING);
    return XR_SUCCESS;
}
XR_FN(xrDestroySession)(XrSession){
    const auto seconds=std::chrono::duration<double>(Clock::now()-start).count();
    log("end frames=",frame," stereo=",received," errors=",failures," pulses=",haptics," seconds=",seconds);
    swaps.clear();device.Reset();logFile.close();
    return XR_SUCCESS;
}
XR_FN(xrPollEvent)(XrInstance,XrEventDataBuffer* out) {
    if(profilePending && events.empty()) {
        XrEventDataInteractionProfileChanged e{XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED};
        e.session=session;profilePending=false;
        std::memcpy(out,&e,sizeof e);
        return XR_SUCCESS;
    }
    if(scenario=="device") {
        constexpr int announce[]={3,9,17},effective[]={6,14,21};
        if(originEvent<3 && frame==announce[originEvent]) {
            int n=originEvent++;
            XrEventDataReferenceSpaceChangePending e{XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING};
            e.session=session;e.changeTime=timeNow()+(effective[n]-frame)*period;
            e.referenceSpaceType=n?XR_REFERENCE_SPACE_TYPE_LOCAL:XR_REFERENCE_SPACE_TYPE_STAGE;
            e.poseValid=n==2;
            if(e.poseValid) {
                auto p=previousFromNew.p;auto q=previousFromNew.q;
                e.poseInPreviousSpace={{q.x,q.y,q.z,q.w},{p.x,p.y,p.z}};
            }
            log(n?"LOCAL":"STAGE"," pending frame=",frame," effective=",effective[n]," known=",e.poseValid);
            std::memcpy(out,&e,sizeof e);
            return XR_SUCCESS;
        }
    }
    if(events.empty())return XR_EVENT_UNAVAILABLE;
    XrEventDataSessionStateChanged e{XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED};
    e.session=session;e.state=events.front();e.time=timeNow();
    events.pop_front();
    std::memcpy(out,&e,sizeof e);
    return XR_SUCCESS;
}
XR_FN(xrCreateReferenceSpace)(XrSession,const XrReferenceSpaceCreateInfo* info,XrSpace* out) {
    if(info->referenceSpaceType!=XR_REFERENCE_SPACE_TYPE_LOCAL)return XR_ERROR_REFERENCE_SPACE_UNSUPPORTED;
    *out=local;return XR_SUCCESS;
}
XR_FN(xrDestroySpace)(XrSpace){return XR_SUCCESS;}
XR_FN(xrEnumerateViewConfigurationViews)(XrInstance,XrSystemId,XrViewConfigurationType,uint32_t cap,uint32_t* count,XrViewConfigurationView* out) {
    *count=2;if(!cap)return XR_SUCCESS;if(cap<2)return XR_ERROR_SIZE_INSUFFICIENT;
    uint32_t size=uint32_t(config("TINYVR_TEST_SIZE",768,256,2500));
    for(int i=0;i<2;++i){
        out[i].recommendedImageRectWidth=out[i].recommendedImageRectHeight=size;
        if(asymmetric())out[i].recommendedImageRectHeight=size*9/8;
        out[i].maxImageRectWidth=out[i].maxImageRectHeight=4096;
        out[i].recommendedSwapchainSampleCount=out[i].maxSwapchainSampleCount=1;
    }
    return XR_SUCCESS;
}
XR_FN(xrEnumerateSwapchainFormats)(XrSession,uint32_t cap,uint32_t* n,int64_t* out){
    *n=1;
    if(cap)*out=scenario=="linear"?DXGI_FORMAT_B8G8R8A8_UNORM:
        asymmetric()?DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    return XR_SUCCESS;
}
XR_FN(xrCreateSwapchain)(XrSession,const XrSwapchainCreateInfo* info,XrSwapchain* out){
    auto s=std::make_unique<Chain>();
    if(info->sampleCount!=1 || info->arraySize!=1 || swaps.size()>=2)return invalid("CreateSwapchain");
    s->w=info->width;s->h=info->height;s->format=DXGI_FORMAT(info->format);
    D3D11_TEXTURE2D_DESC d{};
    d.Width=s->w;d.Height=s->h;d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    d.Format=s->format;d.BindFlags=D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    for(auto& t:s->textures)if(FAILED(device->CreateTexture2D(&d,nullptr,&t)))return XR_ERROR_RUNTIME_FAILURE;
    *out=reinterpret_cast<XrSwapchain>(s.get());
    swaps.push_back(std::move(s));
    return XR_SUCCESS;
}
XR_FN(xrDestroySwapchain)(XrSwapchain c) {return target(c)->phase?invalid("destroy acquired image"):XR_SUCCESS;}
XR_FN(xrEnumerateSwapchainImages)(XrSwapchain c,uint32_t cap,uint32_t* n,XrSwapchainImageBaseHeader* raw) {
    *n=Chain::count;if(!cap)return XR_SUCCESS;if(cap<*n)return XR_ERROR_SIZE_INSUFFICIENT;
    auto out=reinterpret_cast<XrSwapchainImageD3D11KHR*>(raw);
    for(uint32_t i=0;i<*n;i++){
        if(out[i].type!=XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR)return invalid("binding");
        out[i].texture=target(c)->textures[i].Get();
    }
    return XR_SUCCESS;
}
XR_FN(xrAcquireSwapchainImage)(XrSwapchain c,const XrSwapchainImageAcquireInfo*,uint32_t* out){
    auto s=target(c);
    if(phase!=2 || s->phase || s->lastFrame==frame)return invalid("duplicate acquisition");
    s->phase=1;*out=s->index=(s->index+1)%Chain::count;return XR_SUCCESS;
}
XR_FN(xrWaitSwapchainImage)(XrSwapchain c,const XrSwapchainImageWaitInfo*){
    auto s=target(c);if(s->phase!=1)return invalid("wait without acquire");
    if(scenario=="device" && frame==5 && s==swaps.front().get()){
        if(!retried) {retried=true;log("timeout eye=0 frame=5");return XR_TIMEOUT_EXPIRED;}
        log("retry eye=0 frame=5");
    }
    s->phase=2;return XR_SUCCESS;
}
XR_FN(xrReleaseSwapchainImage)(XrSwapchain c,const XrSwapchainImageReleaseInfo*){
    auto s=target(c);if(s->phase!=2)return invalid("release without wait");
    s->phase=0;s->lastFrame=frame;return XR_SUCCESS;
}

XR_FN(xrWaitFrame)(XrSession,const XrFrameWaitInfo*,XrFrameState* out){
    if(!running || phase)return invalid("wait frame");
    phase=1;++frame;
    static Clock::time_point tick=Clock::now();
    tick=std::max(tick+std::chrono::nanoseconds(period),Clock::now());
    std::this_thread::sleep_until(tick);
    out->predictedDisplayTime=timeNow();out->predictedDisplayPeriod=period;
    out->shouldRender=!(scenario=="loss" && frame>=43 && frame<=45);
    return XR_SUCCESS;
}
XR_FN(xrBeginFrame)(XrSession,const XrFrameBeginInfo*){
    if(phase!=1)return invalid("begin frame");
    phase=2;return XR_SUCCESS;
}
static XrView current[2];
XR_FN(xrLocateViews)(XrSession,const XrViewLocateInfo* info,XrViewState* st,uint32_t cap,uint32_t* n,XrView* out){
    if(info->displayTime!=timeNow() || info->space!=local || cap<2)return invalid("locate views");
    *n=2;st->viewStateFlags=15;
    if(scenario=="loss" && frame>=46 && frame<=48)st->viewStateFlags=0;
    Pose h=runtimePose(head());
    for(int i=0;i<2;i++){
        Vec p=h.point(X*(i?.032f:-.032f));auto q=h.q;
        out[i].pose={{q.x,q.y,q.z,q.w},{p.x,p.y,p.z}};
        // Use asymmetric lenses in the tracking test. Keep the test pair
        // symmetric for pixel-parallax measurements in the still test.
        out[i].fov={-.82f,.82f,.82f,-.82f};
        if(asymmetric())out[i].fov={i?-.76f:-.89f,i?.89f:.76f,.84f,-.79f};
        current[i]=out[i];
    }
    return XR_SUCCESS;
}
// The listener supplied by the game should receive the head pose even
// when the controller (and therefore the gameplay camera) aims elsewhere.
static bool audioMatches() {
    if(scenario!="tracking" || frame!=42)return true;
    HMODULE lib=GetModuleHandleW(L"OpenAL32.dll");
    if(!lib)return true;
    using Get=void(__cdecl*)(int,float*);
    using Ctx=void*(__cdecl*)();
    auto context=reinterpret_cast<Ctx>(GetProcAddress(lib,"alcGetCurrentContext"));
    auto get=reinterpret_cast<Get>(GetProcAddress(lib,"alGetListenerfv"));
    if(!context || !get || !context())return true;
    float p[3]{},r[6]{};get(0x1004,p);get(0x100f,r);
    log("listener ",frame," ",p[0],",",p[1],",",p[2]," forward ",r[0],",",r[1],",",r[2]);
    // Neutral forward for 01bcliff is +Z. Absolute position varies
    // slightly as the player's feet settle on the first physics tick.
    const auto rot=Quat::axis(Y,pi)*head().q;
    return (rot.forward()-Vec{r[0],r[1],r[2]}).length()<.005f &&
           (rot.up()-Vec{r[3],r[4],r[5]}).length()<.005f &&
           (Vec{35.083f,-122.63f,57.353f}-Vec{p[0],p[1],p[2]}).length()<.085f;
}
XR_FN(xrEndFrame)(XrSession,const XrFrameEndInfo* info){
    if(phase!=2 || info->displayTime!=timeNow())return invalid("end frame");
    phase=0;
    if(!audioMatches())return invalid("audio listener did not follow the head");
    if(scenario=="quit" && !info->layerCount) {
        if(frame<18 || Clock::now()-start<std::chrono::milliseconds(1500))
            return invalid("premature exit");
        log("held exit received");
        return XR_SUCCESS;
    }
    if(scenario=="loss" && frame>=43 && frame<=48){
        if(info->layerCount!=0)return invalid("invalid tracking submitted");
    } else {
        if(info->layerCount!=1 || !info->layers || info->layers[0]->type!=XR_TYPE_COMPOSITION_LAYER_PROJECTION)
            return invalid("missing projection layer");
        const auto* layer=reinterpret_cast<const XrCompositionLayerProjection*>(info->layers[0]);
        if(layer->viewCount!=2 || layer->space!=local)return invalid("stereo");
        for(int i=0;i<2;i++) {
            const auto& v=layer->views[i];
            auto s=target(v.subImage.swapchain);
            if(s!=swaps[i].get() || s->phase || s->lastFrame!=frame)return invalid("eye order");
            if(std::memcmp(&v.pose,&current[i].pose,sizeof v.pose) || std::memcmp(&v.fov,&current[i].fov,sizeof v.fov))
                return invalid("pose or projection mismatch");
            if((shots.contains(frame) || shots.contains(-1) || (step && !i && (frame-1)%step==0)) && !capture(*s,i)) return invalid("blank image or capture failed");
        }
        ++received;
    }
    if(frame==total)events.push_back(XR_SESSION_STATE_STOPPING);
    if(scenario=="loss" && frame==60)events.push_back(XR_SESSION_STATE_VISIBLE);
    if(scenario=="loss" && frame==66)events.push_back(XR_SESSION_STATE_FOCUSED);
    return XR_SUCCESS;
}

XR_FN(xrStringToPath)(XrInstance,const char* s,XrPath* out){
    for(auto& [k,v]:paths)if(v==s){*out=k;return XR_SUCCESS;}
    *out=XrPath(paths.size()+1);paths[*out]=s;return XR_SUCCESS;
}
XR_FN(xrPathToString)(XrInstance,XrPath v,uint32_t cap,uint32_t* n,char* dest){
    if(!paths.contains(v))return XR_ERROR_PATH_INVALID;
    auto& s=paths[v];*n=uint32_t(s.length()+1);if(!cap)return XR_SUCCESS;
    if(cap<*n)return XR_ERROR_SIZE_INSUFFICIENT;
    std::strcpy(dest,s.c_str());return XR_SUCCESS;
}
XR_FN(xrCreateActionSet)(XrInstance,const XrActionSetCreateInfo*, XrActionSet* out){
    *out=lab::set;return XR_SUCCESS;
}
XR_FN(xrDestroyActionSet)(XrActionSet){return XR_SUCCESS;}
XR_FN(xrCreateAction)(XrActionSet,const XrActionCreateInfo* info,XrAction* out) {
    *out=handle<XrAction>(actions.size()+256);actions[*out]=info->actionName;return XR_SUCCESS;
}
XR_FN(xrDestroyAction)(XrAction){return XR_SUCCESS;}
XR_FN(xrCreateActionSpace)(XrSession,const XrActionSpaceCreateInfo* info,XrSpace* out) {
    *out=handle<XrSpace>(spaces.size()+512);
    spaces[*out]={hand(info->subactionPath),actions.at(info->action)=="hold"};
    return XR_SUCCESS;
}
XR_FN(xrSuggestInteractionProfileBindings)(XrInstance,const XrInteractionProfileSuggestedBinding* b){
    log("profile ",paths[b->interactionProfile]," bindings=",b->countSuggestedBindings);
    if(paths[b->interactionProfile]=="/interaction_profiles/meta/touch_controller_plus") {
        if(!plusEnabled)return invalid("Touch Plus extension not enabled");
        std::unordered_map<std::string,std::string> expected;
        for(int side=0;side<2;side++) {
            std::string p=side?"/user/hand/right/":"/user/hand/left/";
            expected[p+"input/aim/pose"]="point";expected[p+"input/grip/pose"]="hold";
            expected[p+"input/squeeze/value"]="squeeze";expected[p+"input/trigger/value"]="trigger";
            expected[p+"input/thumbstick"]="stick";expected[p+"input/thumbstick/click"]="stickclick";
            expected[p+(side?"input/a/click":"input/x/click")]="primary";
            expected[p+(side?"input/b/click":"input/y/click")]="secondary";
            expected[p+"output/haptic"]="vibrate";
        }
        for(uint32_t i=0;i<b->countSuggestedBindings;i++){
            const auto& binding=b->suggestedBindings[i];
            auto item=expected.find(paths[binding.binding]);
            if(item==expected.end() || item->second!=actions[binding.action])return invalid("invalid Touch Plus binding");
            expected.erase(item);
        }
        if(!expected.empty())return invalid("missing Touch Plus binding");
        plusProfile=b->interactionProfile;
    }
    return XR_SUCCESS;
}
XR_FN(xrAttachSessionActionSets)(XrSession,const XrSessionActionSetsAttachInfo*){
    if(scenario=="device" && plusProfile==XR_NULL_PATH)return invalid("missing Touch Plus profile");
    return XR_SUCCESS;
}
XR_FN(xrGetCurrentInteractionProfile)(XrSession,XrPath user,XrInteractionProfileState* out) {
    auto path=paths.find(user);
    if(path==paths.end())return XR_ERROR_PATH_INVALID;
    if(path->second!="/user/hand/left" && path->second!="/user/hand/right")return XR_ERROR_PATH_UNSUPPORTED;
    out->interactionProfile=plusProfile;
    return XR_SUCCESS;
}
XR_FN(xrSyncActions)(XrSession,const XrActionsSyncInfo*){return XR_SUCCESS;}
XR_FN(xrGetActionStatePose)(XrSession,const XrActionStateGetInfo*,XrActionStatePose* out){
    out->isActive=XR_TRUE;return XR_SUCCESS;
}
XR_FN(xrLocateSpace)(XrSpace s,XrSpace base,XrTime time,XrSpaceLocation* out){
    if(!spaces.contains(s) || base!=local || time!=timeNow())return invalid("action pose");
    auto item=spaces.at(s);
    Pose p=runtimePose(tracked(item.hand,item.grip));
    out->locationFlags=(scenario=="loss" && item.hand==1 && frame>=23 && frame<33)?0:15;
    out->pose={{p.q.x,p.q.y,p.q.z,p.q.w},{p.p.x,p.p.y,p.p.z}};return XR_SUCCESS;
}
XR_FN(xrGetActionStateFloat)(XrSession,const XrActionStateGetInfo* info,XrActionStateFloat* out){
    out->isActive=XR_TRUE;
    int i=hand(info->subactionPath);
    out->currentState=actions.at(info->action)=="trigger"?trigger(i):0.f;
    return XR_SUCCESS;
}
XR_FN(xrGetActionStateBoolean)(XrSession,const XrActionStateGetInfo* info,XrActionStateBoolean* out){
    out->isActive=XR_TRUE;
    int i=hand(info->subactionPath);
    bool rocket=scenario=="rocket"?((frame>=32 && frame<44) || (frame>=166 && frame<293)):
                (scenario=="demo" && ((frame>=490 && frame<502) || (frame>=649 && frame<800)));
    if(scenario=="tour")rocket=(frame>=920 && frame<937) || (frame>=1060 && frame<1195);
    if(scenario=="device")rocket=frame>=56 && frame<=63;
    auto& name=actions.at(info->action);
    if(auto ui=MenuInput(scenario,frame);ui.active){
        out->currentState=(name=="primary" && (i?ui.a:ui.x)) ||
                          (name=="secondary" && (i?ui.b:ui.y));
        return XR_SUCCESS;
    }
    out->currentState=i==1 && ((rocket && name=="secondary") ||
        (name=="primary" && scenario=="walk" && frame>148 && frame<162));
    if(scenario=="quit" && i==0 && frame>=18 && name=="secondary")out->currentState=XR_TRUE;
    if(scenario=="reset" && frame>=130 && frame<235 && name=="stickclick")out->currentState=XR_TRUE;
    return XR_SUCCESS;
}
XR_FN(xrGetActionStateVector2f)(XrSession,const XrActionStateGetInfo* info,XrActionStateVector2f* out){
    out->isActive=XR_TRUE;out->currentState={};
    if(!hand(info->subactionPath)){
        if(auto ui=MenuInput(scenario,frame);ui.active)out->currentState.y=ui.walk;
        if(scenario=="reset" && frame>22 && frame<100)out->currentState.y=.75f;
        if(scenario=="fall" && frame>14 && frame<135)out->currentState.x=-1.f;
        if(scenario=="explore" && frame>=18 && frame<139)out->currentState.y=.66f;
        if(scenario=="rope" && frame>128 && frame<275)out->currentState.y=-.74f;
        if(scenario=="walk" && frame>=20 && frame<84)out->currentState.y=.72f;
        if(scenario=="walk" && frame>=94 && frame<135)out->currentState.x=.73f;
        if(scenario=="turn" && frame>=52 && frame<111)out->currentState.y=.68f;
    } else if(scenario=="turn" && frame>=18 && frame<43)out->currentState.x=1;
    return XR_SUCCESS;
}
XR_FN(xrApplyHapticFeedback)(XrSession current,const XrHapticActionInfo* info,const XrHapticBaseHeader* raw){
    if(current!=session || !info || !raw || raw->type!=XR_TYPE_HAPTIC_VIBRATION ||
       !actions.contains(info->action) || actions.at(info->action)!="vibrate" ||
       !paths.contains(info->subactionPath))return invalid("haptic action");
    const auto* pulse=reinterpret_cast<const XrHapticVibration*>(raw);
    if(!(pulse->amplitude>0 && pulse->amplitude<=1) || pulse->duration<1)
        return invalid("haptic duration or amplitude");
    log("pulse frame=",frame," hand=",hand(info->subactionPath)," duration=",pulse->duration);
    ++haptics;return XR_SUCCESS;
}
XR_FN(xrStopHapticFeedback)(XrSession,const XrHapticActionInfo*){return XR_SUCCESS;}

XR_FN(xrGetInstanceProcAddr)(XrInstance,const char* name,PFN_xrVoidFunction* out) {
    if(!out || !name)return XR_ERROR_VALIDATION_FAILURE;
#define FN(fn) if(std::strcmp(name,#fn)==0){*out=reinterpret_cast<PFN_xrVoidFunction>(&fn);return XR_SUCCESS;}
    FN(xrEnumerateInstanceExtensionProperties)
    FN(xrCreateInstance)
    FN(xrDestroyInstance)
    FN(xrGetInstanceProperties)
    FN(xrGetSystem)
    FN(xrGetSystemProperties)
    FN(xrGetD3D11GraphicsRequirementsKHR)
    FN(xrCreateSession)
    FN(xrBeginSession)
    FN(xrRequestExitSession)
    FN(xrEndSession)
    FN(xrDestroySession)
    FN(xrPollEvent)
    FN(xrCreateReferenceSpace)
    FN(xrDestroySpace)
    FN(xrEnumerateViewConfigurationViews)
    FN(xrEnumerateSwapchainFormats)
    FN(xrCreateSwapchain)
    FN(xrDestroySwapchain)
    FN(xrEnumerateSwapchainImages)
    FN(xrAcquireSwapchainImage)
    FN(xrWaitSwapchainImage)
    FN(xrReleaseSwapchainImage)
    FN(xrWaitFrame)
    FN(xrBeginFrame)
    FN(xrLocateViews)
    FN(xrEndFrame)
    FN(xrStringToPath)
    FN(xrPathToString)
    FN(xrCreateActionSet)
    FN(xrDestroyActionSet)
    FN(xrCreateAction)
    FN(xrDestroyAction)
    FN(xrCreateActionSpace)
    FN(xrSuggestInteractionProfileBindings)
    FN(xrAttachSessionActionSets)
    FN(xrGetCurrentInteractionProfile)
    FN(xrSyncActions)
    FN(xrGetActionStatePose)
    FN(xrLocateSpace)
    FN(xrGetActionStateFloat)
    FN(xrGetActionStateBoolean)
    FN(xrGetActionStateVector2f)
    FN(xrApplyHapticFeedback)
    FN(xrStopHapticFeedback)
    FN(xrGetInstanceProcAddr)
#undef FN
    *out=nullptr;return XR_ERROR_FUNCTION_UNSUPPORTED;
}
__declspec(dllexport) XR_FN(xrNegotiateLoaderRuntimeInterface)(const XrNegotiateLoaderInfo* input,XrNegotiateRuntimeRequest* req) {
    if(!input || !req || input->minInterfaceVersion>1 || input->maxInterfaceVersion<1 ||
       input->maxApiVersion<XR_MAKE_VERSION(1,0,0))return XR_ERROR_INITIALIZATION_FAILED;
    req->runtimeInterfaceVersion=1;
    req->runtimeApiVersion=version;
    req->getInstanceProcAddr=xrGetInstanceProcAddr;
    return XR_SUCCESS;
}
}
