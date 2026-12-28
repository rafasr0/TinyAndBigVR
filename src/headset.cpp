#include "headset.hpp"
namespace vr {

XrPath Headset::path(const char* s) {
    XrPath p{};
    check(xrStringToPath(instance,s,&p),s);
    return p;
}

void Headset::init() {
    if(instance || !wglGetCurrentContext()) throw std::runtime_error("Contexto OpenGL ausente ou repetido");
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strcpy(ci.applicationInfo.applicationName,"TinyAndBigVR");
    std::strcpy(ci.applicationInfo.engineName,"Scape");
    ci.applicationInfo.applicationVersion=1;
    ci.applicationInfo.engineVersion=332;
    ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
    uint32_t count=0;
    check(xrEnumerateInstanceExtensionProperties(nullptr,0,&count,nullptr),"xrEnumerateInstanceExtensionProperties");
    std::vector<XrExtensionProperties> available(count,{XR_TYPE_EXTENSION_PROPERTIES});
    check(xrEnumerateInstanceExtensionProperties(nullptr,count,&count,available.data()),"xrEnumerateInstanceExtensionProperties");
    bool touchPlus=std::any_of(available.begin(),available.end(),[](const auto& ext){
        return std::strcmp(ext.extensionName,XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME)==0;
    });
    const char* extensions[]={XR_KHR_D3D11_ENABLE_EXTENSION_NAME,XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME};
    ci.enabledExtensionCount=touchPlus?2:1;ci.enabledExtensionNames=extensions;
    check(xrCreateInstance(&ci,&instance),"xrCreateInstance");
    XrInstanceProperties properties{XR_TYPE_INSTANCE_PROPERTIES};
    check(xrGetInstanceProperties(instance,&properties),"xrGetInstanceProperties");
    note("OpenXR runtime %s",properties.runtimeName);
    XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};
    si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    check(xrGetSystem(instance,&si,&system),"xrGetSystem");
    XrSystemProperties hw{XR_TYPE_SYSTEM_PROPERTIES};
    check(xrGetSystemProperties(instance,system,&hw),"xrGetSystemProperties");
    note("Headset %s, position %d rotation %d",hw.systemName,
         hw.trackingProperties.positionTracking,hw.trackingProperties.orientationTracking);
    if(!hw.trackingProperties.positionTracking || !hw.trackingProperties.orientationTracking)
        throw std::runtime_error("O headset precisa oferecer 6DoF");
    PFN_xrGetD3D11GraphicsRequirementsKHR requirements=nullptr;
    check(xrGetInstanceProcAddr(instance,"xrGetD3D11GraphicsRequirementsKHR",
         reinterpret_cast<PFN_xrVoidFunction*>(&requirements)),"xrGetInstanceProcAddr");
    XrGraphicsRequirementsD3D11KHR dxreq{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    check(requirements(instance,system,&dxreq),"xrGetD3D11GraphicsRequirementsKHR");
    gpu.init(dxreq);
    XrGraphicsBindingD3D11KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
    binding.device=gpu.device.Get();
    XrSessionCreateInfo sessionInfo{XR_TYPE_SESSION_CREATE_INFO};
    sessionInfo.systemId=system;
    sessionInfo.next=&binding;
    check(xrCreateSession(instance,&sessionInfo,&session),"xrCreateSession");
    XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    ri.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;
    ri.poseInReferenceSpace=identity;
    check(xrCreateReferenceSpace(session,&ri,&space),"xrCreateReferenceSpace");
    actions(touchPlus);
    XrViewConfigurationView config[2]{{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    check(xrEnumerateViewConfigurationViews(instance,system,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,
                                            &count,config),"xrEnumerateViewConfigurationViews");
    if(count!=2)throw std::runtime_error("Sao necessarias duas vistas");
    check(xrEnumerateSwapchainFormats(session,0,&count,nullptr),"xrEnumerateSwapchainFormats");
    std::vector<int64_t> formats(count);
    check(xrEnumerateSwapchainFormats(session,count,&count,formats.data()),"xrEnumerateSwapchainFormats");
    DXGI_FORMAT chosen=DXGI_FORMAT_UNKNOWN;
    for(auto f:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM}) {
        if(std::find(formats.begin(),formats.end(),int64_t(f))!=formats.end()){chosen=f;break;}
    }
    if(chosen==DXGI_FORMAT_UNKNOWN) throw std::runtime_error("Nenhum formato de imagem colorida compativel");
    for(int i=0;i<2;++i) {
        Target& dest=target[i];
        XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sc.format=chosen;sc.sampleCount=sc.faceCount=sc.arraySize=sc.mipCount=1;
        sc.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT|XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
        sc.width=config[i].recommendedImageRectWidth;
        sc.height=config[i].recommendedImageRectHeight;
        check(xrCreateSwapchain(session,&sc,&dest.chain),"xrCreateSwapchain");
        check(xrEnumerateSwapchainImages(dest.chain,0,&count,nullptr),"xrEnumerateSwapchainImages");
        dest.images.assign(count,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
        check(xrEnumerateSwapchainImages(dest.chain,count,&count,
              reinterpret_cast<XrSwapchainImageBaseHeader*>(dest.images.data())),"xrEnumerateSwapchainImages");
        dest.view.subImage.swapchain=dest.chain;
        dest.view.subImage.imageRect.extent={int32_t(sc.width),int32_t(sc.height)};
        gpu.allocate(i,sc.width,sc.height,chosen);
        note("Swapchain %d: %ux%u format %d images %u",i,sc.width,sc.height,int(chosen),count);
    }
}

void Headset::events() {
    for(;;) {
        XrEventDataBuffer data{XR_TYPE_EVENT_DATA_BUFFER};
        XrResult r=xrPollEvent(instance,&data);
        if(r==XR_EVENT_UNAVAILABLE) break;
        check(r,"xrPollEvent");
        if(data.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {exiting=true;break;}
        if(data.type==XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) {
            auto& e=reinterpret_cast<const XrEventDataInteractionProfileChanged&>(data);
            if(e.session==session)reportProfiles();
            continue;
        }
        if(data.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
            auto& e=reinterpret_cast<const XrEventDataReferenceSpaceChangePending&>(data);
            if(e.session!=session || e.referenceSpaceType!=XR_REFERENCE_SPACE_TYPE_LOCAL)continue;
            Pose delta=e.poseValid?pose(e.poseInPreviousSpace):Pose{};
            auto it=std::upper_bound(changes.begin(),changes.end(),e.changeTime,
                [](XrTime t,const Change& c){return t<c.time;});
            changes.insert(it,{e.changeTime,delta,e.poseValid && delta.valid()});
            continue;
        }
        if(data.type!=XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED)continue;
        auto& e=reinterpret_cast<const XrEventDataSessionStateChanged&>(data);
        if(e.session!=session)continue;
        note("Session state %d",int(e.state));
        state=e.state;
        if(state==XR_SESSION_STATE_READY && !running) {
            XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO};
            info.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            check(xrBeginSession(session,&info),"xrBeginSession");
            running=true;
        } else if(state==XR_SESSION_STATE_STOPPING && running) {
            check(xrEndSession(session),"xrEndSession");
            running=false;
        } else if(state==XR_SESSION_STATE_EXITING || state==XR_SESSION_STATE_LOSS_PENDING) {
            exiting=true;running=false;
        }
    }
}

void Headset::updateOrigin(Tracking& t) {
    // Reference-space changes can arrive several frames early. Keep the
    // gameplay poses continuous but submit the runtime's original view poses.
    while(!changes.empty() && changes.front().time<=frame.predictedDisplayTime) {
        const auto& change=changes.front();
        if(change.known) trackingFromLocal=trackingFromLocal*change.previousFromNew;
        else {trackingFromLocal={};recenter=true;}
        note("LOCAL frame=%d known=%d",frameNo,int(change.known));
        changes.erase(changes.begin());
    }
    for(int i=0;i<2;i++) {
        t.eyes[i].pose=trackingFromLocal*t.eyes[i].pose;
        auto& h=t.hands[i];
        if(h.tracked) {
            h.aim=trackingFromLocal*h.aim;
            h.grip=trackingFromLocal*h.grip;
        }
    }
}

bool Headset::begin(Tracking& t) {
    t={};
    events();
    if(!running || exiting) {Sleep(8);return false;}
    if(inFrame)throw std::runtime_error("Quadro anterior incompleto");
    XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
    check(xrWaitFrame(session,&wi,&frame),"xrWaitFrame");
    XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
    check(xrBeginFrame(session,&bi),"xrBeginFrame");
    ++frameNo;inFrame=true;drawable=false;
    target[0].ready=target[1].ready=false;
    if(!frame.shouldRender) {end();return false;}
    XrViewLocateInfo info{XR_TYPE_VIEW_LOCATE_INFO};
    info.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    info.displayTime=frame.predictedDisplayTime;
    info.space=space;
    XrViewState vs{XR_TYPE_VIEW_STATE};
    uint32_t n=0;
    check(xrLocateViews(session,&info,&vs,2,&n,views),"xrLocateViews");
    constexpr auto need=XR_VIEW_STATE_POSITION_VALID_BIT|XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    if(n!=2 || (vs.viewStateFlags&need)!=need){end();return false;}
    for(int i=0;i<2;++i) {
        auto& v=views[i];
        if(!pose(v.pose).valid()){end();return false;}
        t.eyes[i]={pose(v.pose),{v.fov.angleLeft,v.fov.angleRight,v.fov.angleUp,v.fov.angleDown}};
        target[i].view.pose=v.pose;target[i].view.fov=v.fov;
    }
    t.valid=true;
    t.focused=state==XR_SESSION_STATE_FOCUSED;
    if(t.focused) locateHands(t);
    updateOrigin(t);
    drawable=true;
    return true;
}

void Headset::submit(int i,Crop rect) {
    if(!inFrame || !drawable || i<0 || i>1 || target[i].ready)
        throw std::logic_error("Ordem de renderizacao invalida");
    auto& x=target[i];
    uint32_t index=0;
    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    check(xrAcquireSwapchainImage(x.chain,&ai,&index),"xrAcquireSwapchainImage");
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout=XR_INFINITE_DURATION;
    XrResult waited;
    do {waited=xrWaitSwapchainImage(x.chain,&wi);} while(waited==XR_TIMEOUT_EXPIRED);
    check(waited,"xrWaitSwapchainImage");
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
    try {
        gpu.copy(i,rect,x.images.at(index).texture,true);
    } catch(...) { xrReleaseSwapchainImage(x.chain,&ri);throw; }
    check(xrReleaseSwapchainImage(x.chain,&ri),"xrReleaseSwapchainImage");
    x.ready=true;
}

void Headset::end() {
    if(!inFrame)return;
    const XrCompositionLayerProjectionView stereo[]={target[0].view,target[1].view};
    XrCompositionLayerProjection projection{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    projection.space=space;
    projection.viewCount=2;projection.views=stereo;
    const auto* layer=reinterpret_cast<const XrCompositionLayerBaseHeader*>(&projection);
    XrFrameEndInfo info{XR_TYPE_FRAME_END_INFO};
    info.displayTime=frame.predictedDisplayTime;
    info.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    if(drawable && target[0].ready && target[1].ready){
        info.layerCount=1;
        info.layers=&layer;
    }
    inFrame=drawable=false;
    check(xrEndFrame(session,&info),"xrEndFrame");
}

void Headset::stop() {
    if(inFrame) {drawable=false; try{end();}catch(...){}}
    if(running) {
        xrRequestExitSession(session);
        try{events();}catch(...){}
    }
    for(int i=0;i<2;++i) {
        if(target[i].chain)xrDestroySwapchain(target[i].chain);
        if(aimSpace[i])xrDestroySpace(aimSpace[i]);
        if(gripSpace[i])xrDestroySpace(gripSpace[i]);
        target[i]={};aimSpace[i]=gripSpace[i]=XR_NULL_HANDLE;
    }
    if(space)xrDestroySpace(space);
    if(session)xrDestroySession(session);
    if(actionSet)xrDestroyActionSet(actionSet);
    if(instance)xrDestroyInstance(instance);
    instance=XR_NULL_HANDLE;session=XR_NULL_HANDLE;space=XR_NULL_HANDLE;actionSet=XR_NULL_HANDLE;
    gpu.shutdown();
    changes.clear();trackingFromLocal={};recenter=exiting=running=false;
    state=XR_SESSION_STATE_UNKNOWN;
    note("OpenXR shutdown %d frames",frameNo);
}
}
