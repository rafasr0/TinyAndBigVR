#pragma once
#include "common.hpp"

namespace vr {
class Transfer {
    PFNWGLDXOPENDEVICENVPROC open{};
    PFNWGLDXCLOSEDEVICENVPROC close{};
    PFNWGLDXREGISTEROBJECTNVPROC registerDX{};
    PFNWGLDXUNREGISTEROBJECTNVPROC unregisterDX{};
    PFNWGLDXLOCKOBJECTSNVPROC lock{};
    PFNWGLDXUNLOCKOBJECTSNVPROC unlock{};
    PFNGLGENFRAMEBUFFERSPROC genFBO{};
    PFNGLDELETEFRAMEBUFFERSPROC delFBO{};
    PFNGLBINDFRAMEBUFFERPROC bind{};
    PFNGLFRAMEBUFFERTEXTURE2DPROC attach{};
    PFNGLCHECKFRAMEBUFFERSTATUSPROC status{};
    PFNGLBLITFRAMEBUFFERPROC blit{};
    PFNGLDELETERENDERBUFFERSPROC delRB{};
    HANDLE shared=nullptr;
    struct Surface {
        ComPtr<ID3D11Texture2D> texture;
        GLuint name=0,fbo=0,srgbFbo=0,srgbColor=0;
        int width=0,height=0;
        HANDLE resource=nullptr;
    } surface[2];
public:
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    void init(const XrGraphicsRequirementsD3D11KHR&);
    void allocate(int,int,int,DXGI_FORMAT);
    void copy(int,Crop,ID3D11Texture2D*,bool);
    void shutdown();
};
class Headset {
    XrInstance instance=XR_NULL_HANDLE;
    XrSession session=XR_NULL_HANDLE;
    XrSpace space=XR_NULL_HANDLE;
    XrSystemId system=XR_NULL_SYSTEM_ID;
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    XrActionSet actionSet=XR_NULL_HANDLE;
    XrAction aim{},grip{},trigger{},squeeze{},stick{},primary{},secondary{},stickClick{},vibration{};
    XrPath handPaths[2]{};
    XrSpace aimSpace[2]{},gripSpace[2]{};
    XrFrameState frame{XR_TYPE_FRAME_STATE};
    XrView views[2]{{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
    Pose trackingFromLocal{};
    struct Change { XrTime time; Pose previousFromNew; bool known; };
    std::vector<Change> changes;
    struct Target {
        XrSwapchain chain=XR_NULL_HANDLE;
        std::vector<XrSwapchainImageD3D11KHR> images;
        XrCompositionLayerProjectionView view{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        bool ready=false;
    } target[2];
    Transfer gpu;
    bool running=false,inFrame=false,drawable=false;
    XrPath path(const char*);
    void actions(bool touchPlus);
    void reportProfiles();
    void updateOrigin(Tracking&);
    void locateHands(Tracking&);
    void events();
public:
    bool recenter=false,exiting=false;
    int frameNo=0;
    XrTime displayTime() const {return frame.predictedDisplayTime;}
    void init();
    bool begin(Tracking&);
    void submit(int,Crop);
    void end();
    void stop();
    void vibrate(int,float,float);
};
}
