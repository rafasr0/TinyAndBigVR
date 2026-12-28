// Standalone headset and controller check using the same submission path as
// the game. No game assets, Steam API, profile, input injection or registry.
#include "headset.hpp"
#include "gestures.hpp"
#include "visual.hpp"
#include "range.hpp"
#include <chrono>

using namespace vr;
namespace {
using Clock=std::chrono::steady_clock;
bool leaving=false;
LRESULT CALLBACK messages(HWND window,UINT message,WPARAM w,LPARAM l) {
    if(message==WM_CLOSE || (message==WM_KEYDOWN && w==VK_ESCAPE)){
        leaving=true;return 0;
    }
    return DefWindowProcW(window,message,w,l);
}

struct Window {
    HWND handle{};
    HDC dc{};
    HGLRC context{};
    void open(bool hidden,Language tr) {
        WNDCLASSW type{};
        type.lpszClassName=L"TinyVRCheck";
        type.lpfnWndProc=messages;
        type.hInstance=GetModuleHandleW(nullptr);
        type.hCursor=LoadCursorW(nullptr,MAKEINTRESOURCEW(32512));
        type.style=CS_OWNDC;
        if(!RegisterClassW(&type))throw std::runtime_error("Janela indisponivel");
        RECT bounds{0,0,1080,540};
        DWORD style=WS_OVERLAPPEDWINDOW;
        AdjustWindowRect(&bounds,style,FALSE);
        const auto title=tr(L"TinyAndBigVR   /   Controller check   /   Esc to quit",
                            L"TinyAndBigVR   /   Teste de controles   /   Esc para sair");
        handle=CreateWindowW(type.lpszClassName,title,
                             style,CW_USEDEFAULT,CW_USEDEFAULT,bounds.right-bounds.left,bounds.bottom-bounds.top,
                             nullptr,nullptr,type.hInstance,nullptr);
        if(!handle || !(dc=GetDC(handle)))throw std::runtime_error("Janela indisponivel");
        PIXELFORMATDESCRIPTOR fmt{};
        fmt.nSize=sizeof(fmt);fmt.nVersion=1;
        fmt.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;
        fmt.iPixelType=PFD_TYPE_RGBA;fmt.cColorBits=32;fmt.cDepthBits=24;
        int pixel=ChoosePixelFormat(dc,&fmt);
        if(!pixel || !SetPixelFormat(dc,pixel,&fmt))throw std::runtime_error("Formato OpenGL indisponivel");
        context=wglCreateContext(dc);
        if(!context || !wglMakeCurrent(dc,context))throw std::runtime_error("Contexto OpenGL indisponivel");
        if(auto p=wglGetProcAddress("wglSwapIntervalEXT"); reinterpret_cast<uintptr_t>(p)>3 &&
           reinterpret_cast<uintptr_t>(p)!=~uintptr_t(0)) reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(p)(0);
        if(!hidden)ShowWindow(handle,SW_SHOW);
    }
    bool pump() {
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            TranslateMessage(&msg);DispatchMessageW(&msg);
            if(msg.message==WM_QUIT)leaving=true;
        }
        return !leaving;
    }
    ~Window(){
        if(context){wglMakeCurrent(nullptr,nullptr);wglDeleteContext(context);}
        if(dc)ReleaseDC(handle,dc);
        if(handle)DestroyWindow(handle);
    }
};

struct Buffer {
    PFNGLBINDFRAMEBUFFERPROC bind=glproc<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
    PFNGLDELETERENDERBUFFERSPROC removeRB=glproc<PFNGLDELETERENDERBUFFERSPROC>("glDeleteRenderbuffers");
    PFNGLDELETEFRAMEBUFFERSPROC removeFB=glproc<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
    GLuint fbo{},images[2]{};
    int side=int(config("TINYVR_TEST_SIZE",1536,512,2500));
    void init() {
        glproc<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers")(1,&fbo);
        bind(GL_FRAMEBUFFER,fbo);
        glproc<PFNGLGENRENDERBUFFERSPROC>("glGenRenderbuffers")(2,images);
        for(int i=0;i<2;i++){
            glproc<PFNGLBINDRENDERBUFFERPROC>("glBindRenderbuffer")(GL_RENDERBUFFER,images[i]);
            glproc<PFNGLRENDERBUFFERSTORAGEPROC>("glRenderbufferStorage")(GL_RENDERBUFFER,
                i?GL_DEPTH_COMPONENT24:GL_RGBA8,side,side);
            glproc<PFNGLFRAMEBUFFERRENDERBUFFERPROC>("glFramebufferRenderbuffer")(GL_FRAMEBUFFER,
                i?GL_DEPTH_ATTACHMENT:GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER,images[i]);
        }
        glDrawBuffer(GL_COLOR_ATTACHMENT0);glReadBuffer(GL_COLOR_ATTACHMENT0);
        if(glproc<PFNGLCHECKFRAMEBUFFERSTATUSPROC>("glCheckFramebufferStatus")(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)
            throw std::runtime_error("Falha no buffer de teste");
    }
    ~Buffer(){
        bind(GL_FRAMEBUFFER,0);
        removeRB(2,images);removeFB(1,&fbo);
    }
};

struct Session {
    Headset xr;
    ~Session(){xr.stop();}
};

int run(bool lab) {
    const auto tr=Language::current();
    Window window;
    window.open(lab,tr);
    Buffer screen;screen.init();
    Session s;
    auto& xr=s.xr;
    xr.init();
    range::Scene scene{tr};
    Rig rig;
    // Coordinates in this room are metres. The game uses its own conversion.
    rig.origin.scale=1;
    rig.origin.eyeHeight=0;
    Shortcuts keys;
    int rendered=0,focused=0,both=0,skips=0;
    bool seen[2]{},tools[3]{};
    auto start=Clock::now();
    bool monitor=!lab;
    while(!xr.exiting && window.pump()) {
        if(Clock::now()-start>std::chrono::seconds(rendered?180:30))break;
        Tracking input{};
        if(!xr.begin(input)) {
            keys={};rig.disarm();
            if(!xr.exiting)++skips;
            continue;
        }
        rig.update(input,{0,1.6f,0},FWD,xr.recenter,30);
        xr.recenter=false;
        const auto event=keys.update(input,rig.pad.tool==Tool::None,GetTickCount64());
        if(input.focused)++focused;
        for(int h=0;h<2;++h)seen[h]|=rig.tracked[h];
        if(rig.tracked[0] && rig.tracked[1])++both;
        if(rig.pad.tool!=Tool::None && rig.pad.tool!=rig.pad.previous) {
            int i=int(rig.pad.tool)-1;
            tools[i]=true;
            xr.vibrate(rig.pad.tool==Tool::Rope?0:1,.28f,.045f);
            note("input tool=%d frame=%d",i+1,xr.frameNo);
        }
        scene.aim(rig);
        // Readbacks are for synthetic poses only. Never record the player's
        // physical head position, hand trajectory or room layout.
        if(lab && !rendered)for(int i=0;i<2;i++)if(rig.hits[i].valid) {
            auto p=rig.hits[i].point;
            note("input hand=%d target=%.3f,%.3f,%.3f",i,p.x,p.y,p.z);
        }
        screen.bind(GL_FRAMEBUFFER,screen.fbo);
        glViewport(0,0,screen.side,screen.side);
        for(int eye=0;eye<2;++eye) {
            scene.draw(rig,eye,tools);
            drawTools(rig,eye,range::farClip);
            xr.submit(eye,rig.projection[eye].crop);
        }
        xr.end();++rendered;
        if(auto error=glGetError();error!=GL_NO_ERROR)
            throw std::runtime_error("OpenGL "+std::to_string(error));
        if(monitor){
            screen.bind(GL_FRAMEBUFFER,0);SwapBuffers(window.dc);
        }
        if(event.quit)break;
    }
    bool failed=!rendered || !focused || !both;
    note("diagnostic stereo=%d focused=%d both=%d skips=%d hands=%d%d tools=%d%d%d failed=%d",
         rendered,focused,both,skips,seen[0],seen[1],tools[0],tools[1],tools[2],failed);
    if(!lab){
        std::printf(tr("Pairs sent: %d | focused: %d | both controllers: %d\n",
                       "Pares enviados: %d | com foco: %d | com os dois controles: %d\n"),rendered,focused,both);
        const auto missing=tr("no input","sem comando");
        std::printf(tr("Laser: %s | Hook: %s | Rocket: %s\n","Laser: %s | Gancho: %s | Foguete: %s\n"),
                    tools[0]?"OK":missing,tools[1]?"OK":missing,tools[2]?"OK":missing);
        if(failed)std::puts(tr("Focus the window and turn on both Touch controllers.",
                               "Confira o foco da janela e ligue os dois controles Touch."));
    }
    return failed?2:0;
}
}

int main() {
    const bool lab=std::getenv("TINYVR_LAB")!=nullptr;
    note("TinyAndBigVR %s",lab?"local test":"headset check");
    try {return run(lab);}
    catch(const std::exception& e){
        note("ERROR %s",e.what());std::fprintf(stderr,"%s\n",e.what());return 1;
    }
}
