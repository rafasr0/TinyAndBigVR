#pragma once
#include "common.hpp"
#include "controls.hpp"

namespace vr {
// Use only the OpenAL context already owned by the game. No audio device
// is opened and no Windows settings, output levels or routes are changed.
class Listener {
    using Context=void* (__cdecl*)();
    using Set=void (__cdecl*)(int,const float*);
    Context current{};
    Set set{};
    bool active=false;
public:
    Listener() {
        HMODULE lib=GetModuleHandleW(L"OpenAL32.dll");
        if(!lib)return;
        current=reinterpret_cast<Context>(GetProcAddress(lib,"alcGetCurrentContext"));
        set=reinterpret_cast<Set>(GetProcAddress(lib,"alListenerfv"));
    }
    void sync(const Rig& r) {
        if(!r.origin.ready || !current || !set || !current())return;
        if(!active){note("OpenAL head listener active");active=true;}
        const Pose& a=r.eyes[0];
        const Pose& b=r.eyes[1];
        Vec center=(a.p+b.p)*.5f;
        Vec forward=(a.q.forward()+b.q.forward()).unit();
        Vec right=forward.cross(a.q.up()+b.q.up()).unit();
        Vec up=right.cross(forward).unit();
        if(up.length()<.99f || !center.finite())return;
        const float p[]={center.x,center.y,center.z};
        const float q[]={forward.x,forward.y,forward.z,up.x,up.y,up.z};
        constexpr int position=0x1004,orientation=0x100f;
        set(position,p);
        set(orientation,q);
    }
};
}
