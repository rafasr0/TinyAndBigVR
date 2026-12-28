#include "headset.hpp"

namespace vr {
void Transfer::init(const XrGraphicsRequirementsD3D11KHR& req) {
    ComPtr<IDXGIFactory1> factory;
    dx(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf())),"CreateDXGIFactory1");
    ComPtr<IDXGIAdapter1> adapter;
    for(UINT i=0;;i++) {
        HRESULT hr=factory->EnumAdapters1(i,adapter.ReleaseAndGetAddressOf());
        if(hr==DXGI_ERROR_NOT_FOUND) throw std::runtime_error("GPU solicitada pelo OpenXR nao encontrada");
        dx(hr,"EnumAdapters1");
        DXGI_ADAPTER_DESC1 desc{};
        dx(adapter->GetDesc1(&desc),"GetDesc1");
        if(desc.AdapterLuid.HighPart==req.adapterLuid.HighPart &&
           desc.AdapterLuid.LowPart==req.adapterLuid.LowPart) break;
    }
    D3D_FEATURE_LEVEL actual{};
    // D3D11's default list stops at 11.0, even on more capable hardware.
    const auto* minimum=req.minFeatureLevel>D3D_FEATURE_LEVEL_11_0?&req.minFeatureLevel:nullptr;
    dx(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                         minimum,minimum?1:0,D3D11_SDK_VERSION,device.GetAddressOf(),&actual,context.GetAddressOf()),"D3D11CreateDevice");
    if(actual<req.minFeatureLevel) throw std::runtime_error("GPU abaixo do nivel Direct3D solicitado");
    open=glproc<decltype(open)>("wglDXOpenDeviceNV");
    close=glproc<decltype(close)>("wglDXCloseDeviceNV");
    registerDX=glproc<decltype(registerDX)>("wglDXRegisterObjectNV");
    unregisterDX=glproc<decltype(unregisterDX)>("wglDXUnregisterObjectNV");
    lock=glproc<decltype(lock)>("wglDXLockObjectsNV");
    unlock=glproc<decltype(unlock)>("wglDXUnlockObjectsNV");
    genFBO=glproc<decltype(genFBO)>("glGenFramebuffers");
    delFBO=glproc<decltype(delFBO)>("glDeleteFramebuffers");
    bind=glproc<decltype(bind)>("glBindFramebuffer");
    attach=glproc<decltype(attach)>("glFramebufferTexture2D");
    status=glproc<decltype(status)>("glCheckFramebufferStatus");
    blit=glproc<decltype(blit)>("glBlitFramebuffer");
    shared=open(device.Get());
    if(!shared) throw std::runtime_error("WGL_NV_DX_interop2: OpenGL e OpenXR precisam usar a mesma GPU NVIDIA");
    note("OpenGL %s | %s | D3D feature %x | WGL_NV_DX_interop2",glGetString(GL_VERSION),glGetString(GL_RENDERER),int(actual));
}

void Transfer::allocate(int i,int w,int h,DXGI_FORMAT format) {
    auto& s=surface[i];
    s.width=w; s.height=h;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=w; d.Height=h; d.MipLevels=d.ArraySize=d.SampleDesc.Count=1;
    // The shared texture stores bytes. The swapchain determines how the
    // compositor interprets those bytes after the copy.
    d.Format=(format==DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || format==DXGI_FORMAT_B8G8R8A8_UNORM)?
             DXGI_FORMAT_B8G8R8A8_UNORM:DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BindFlags=D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    dx(device->CreateTexture2D(&d,nullptr,s.texture.GetAddressOf()),"CreateTexture2D");
    glGenTextures(1,&s.name);
    s.resource=registerDX(shared,s.texture.Get(),s.name,GL_TEXTURE_2D,WGL_ACCESS_WRITE_DISCARD_NV);
    if(!s.resource) throw std::runtime_error("Falha no registro de textura DX/GL: "+std::to_string(GetLastError()));
    genFBO(1,&s.fbo);
    if(!lock(shared,1,&s.resource)) throw std::runtime_error("Falha ao adquirir textura compartilhada");
    GLint prev{};
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
    bind(GL_DRAW_FRAMEBUFFER,s.fbo);
    attach(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.name,0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);
    GLenum completion=status(GL_DRAW_FRAMEBUFFER);
    bind(GL_DRAW_FRAMEBUFFER,prev);
    BOOL ok=unlock(shared,1,&s.resource);
    if(!ok || !s.fbo || completion!=GL_FRAMEBUFFER_COMPLETE)
        throw std::runtime_error("Framebuffer DX/GL incompleto: "+std::to_string(completion));
    if(format==DXGI_FORMAT_R8G8B8A8_UNORM || format==DXGI_FORMAT_B8G8R8A8_UNORM) {
        // Linear-only runtime. First capture the game's display-referred
        // colors in an sRGB buffer, then decode to the linear swapchain.
        auto gen=glproc<PFNGLGENRENDERBUFFERSPROC>("glGenRenderbuffers");
        auto set=glproc<PFNGLBINDRENDERBUFFERPROC>("glBindRenderbuffer");
        auto storage=glproc<PFNGLRENDERBUFFERSTORAGEPROC>("glRenderbufferStorage");
        auto link=glproc<PFNGLFRAMEBUFFERRENDERBUFFERPROC>("glFramebufferRenderbuffer");
        delRB=glproc<PFNGLDELETERENDERBUFFERSPROC>("glDeleteRenderbuffers");
        GLint rb=0;
        glGetIntegerv(GL_RENDERBUFFER_BINDING,&rb);
        gen(1,&s.srgbColor);
        set(GL_RENDERBUFFER,s.srgbColor);
        storage(GL_RENDERBUFFER,GL_SRGB8_ALPHA8,w,h);
        set(GL_RENDERBUFFER,rb);
        genFBO(1,&s.srgbFbo);
        bind(GL_DRAW_FRAMEBUFFER,s.srgbFbo);
        link(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,s.srgbColor);
        completion=status(GL_DRAW_FRAMEBUFFER);
        bind(GL_DRAW_FRAMEBUFFER,prev);
        if(!s.srgbFbo || !s.srgbColor || completion!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Framebuffer sRGB incompleto");
    }
}

void Transfer::copy(int eye,Crop rect,ID3D11Texture2D* dst,bool mirror) {
    auto& s=surface[eye];
    GLint vp[4]{},prev{},read{};
    glGetIntegerv(GL_VIEWPORT,vp);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&prev);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    if(!prev || !dst || vp[2]<=0 || vp[3]<=0) throw std::runtime_error("Alvo de renderizacao invalido");
    if(!lock(shared,1,&s.resource)) throw std::runtime_error("Falha ao bloquear textura do olho");
    bool scissor=glIsEnabled(GL_SCISSOR_TEST),srgb=glIsEnabled(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    bind(GL_READ_FRAMEBUFFER,prev);
    bind(GL_DRAW_FRAMEBUFFER,s.srgbFbo?s.srgbFbo:s.fbo);
    int left=vp[0]+std::lround(rect.x0*vp[2]),right=vp[0]+std::lround(rect.x1*vp[2]);
    int bottom=vp[1]+std::lround(rect.y0*vp[3]),top=vp[1]+std::lround(rect.y1*vp[3]);
    // GL origin bottom left, DXGI top left. Scale and flip in one pass.
    blit(left,bottom,right,top,0,s.height,s.width,0,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    if(s.srgbFbo) {
        glEnable(GL_FRAMEBUFFER_SRGB);
        bind(GL_READ_FRAMEBUFFER,s.srgbFbo);
        bind(GL_DRAW_FRAMEBUFFER,s.fbo);
        blit(0,0,s.width,s.height,0,0,s.width,s.height,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        bind(GL_READ_FRAMEBUFFER,prev);
        glDisable(GL_FRAMEBUFFER_SRGB);
    }
    BOOL ok=unlock(shared,1,&s.resource);
    if(mirror) {
        RECT window{};
        if(GetClientRect(WindowFromDC(wglGetCurrentDC()),&window) && window.right>1 && window.bottom>1) {
            bind(GL_DRAW_FRAMEBUFFER,0);
            int half=window.right/2;
            int side=std::min<int>(half,window.bottom);
            int x=(half-side)/2+eye*half, y=(window.bottom-side)/2;
            blit(vp[0],vp[1],vp[0]+vp[2],vp[1]+vp[3],x,y,x+side,y+side,GL_COLOR_BUFFER_BIT,GL_LINEAR);
        }
    }
    bind(GL_DRAW_FRAMEBUFFER,prev);bind(GL_READ_FRAMEBUFFER,read);
    if(scissor)glEnable(GL_SCISSOR_TEST);
    if(srgb)glEnable(GL_FRAMEBUFFER_SRGB);
    if(!ok)throw std::runtime_error("Falha ao desbloquear textura do olho");
    context->CopySubresourceRegion(dst,0,0,0,0,s.texture.Get(),0,nullptr);
    // The command must be submitted before the OpenXR runtime takes ownership.
    context->Flush();
}

void Transfer::shutdown() {
    for(auto& s:surface) {
        if(wglGetCurrentContext()) {
            if(s.srgbFbo)delFBO(1,&s.srgbFbo);
            if(s.srgbColor)delRB(1,&s.srgbColor);
            if(s.fbo)delFBO(1,&s.fbo);
            if(s.resource)unregisterDX(shared,s.resource);
            if(s.name)glDeleteTextures(1,&s.name);
        }
        s={};
    }
    if(shared && wglGetCurrentContext()) close(shared);
    shared=nullptr;
    context.Reset();
    device.Reset();
}
}
