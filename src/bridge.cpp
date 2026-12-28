#include "headset.hpp"
#include "visual.hpp"
#include "audio.hpp"
#include <xinput.h>
#include <memory>
#include <string_view>
#include <exception>
extern "C" {
#include "lua.h"
}

namespace {
using namespace vr;
struct Game {
    Headset xr;
    Listener listener;
    Tracking tracking{};
    Rig rig{};
    int eye=-1;
    bool began=false,latched=false,resetPressed=false,resetQueued=false;
    float farPlane=1100, snap=30;
    int captured=0, rendered=0;
    bool pendingCenter=false, quitting=false, failed=false;
    ULONGLONG armedAt=GetTickCount64(),exitSince=0,resetSince=0;
    Game() {
        rig.origin.scale=config("TINYVR_SCALE",.64f,.35f,1.4f);
        rig.origin.eyeHeight=config("TINYVR_HEIGHT",.35f,.1f,.9f);
        snap=config("TINYVR_TURN",30.f,10.f,90.f);
    }
    int frame(Vec base, Vec gameDirection) {
        if(!began) {
            began=true;
            xr.init();
        }
        if(quitting || failed) return -1;
        resetPressed=false;
        // Scape updates its listener from the third-person camera before
        // this callback. Restore the last pose before waiting on OpenXR.
        listener.sync(rig);
        if(!xr.begin(tracking)) {
            rig.disarm();exitSince=resetSince=0;
            return xr.exiting?-1:0;
        }
        if(xr.recenter) {pendingCenter=true;xr.recenter=false;}
        rig.update(tracking,base,gameDirection,pendingCenter,snap);
        pendingCenter=false;
        listener.sync(rig);
        if(rig.pad.tool!=rig.pad.previous) {
            const bool pressed=rig.pad.tool!=Tool::None;
            Tool event=pressed?rig.pad.tool:rig.pad.previous;
            int hand=event==Tool::Rope ? 0:1;
            if(tracking.focused && rig.tracked[hand])xr.vibrate(hand,pressed?.30f:.53f,pressed?.022f:.039f);
            note("frame=%d tool=%d ray=(%.3f %.3f %.3f)",xr.frameNo,int(rig.pad.tool),
                 rig.pad.ray.q.forward().x,rig.pad.ray.q.forward().y,rig.pad.ray.q.forward().z);
        }
        if(rig.tracked[0] && rig.tracked[1] && tracking.hands[0].stickClick &&
           tracking.hands[1].stickClick && rig.pad.tool==Tool::None) {
            if(!resetSince)resetSince=GetTickCount64();
            if(!resetQueued && GetTickCount64()-resetSince>700) {
                resetPressed=resetQueued=true;
                note("checkpoint requested frame=%d",xr.frameNo);
                xr.vibrate(0,.44f,.06f);xr.vibrate(1,.44f,.06f);
            }
        } else {resetSince=0;resetQueued=false;}
        if(tracking.hands[0].secondary && rig.tracked[0] && tracking.focused) {
            if(!exitSince)exitSince=GetTickCount64();
            else if(GetTickCount64()-exitSince>1600)quitting=true;
        } else exitSince=0;
        if(quitting) {xr.end();return -1;}
        captured=0;eye=-1;
        return 1;
    }
};
std::unique_ptr<Game> app;
inline double num(lua_State* L,int n){return lua_tonumber(L,n);}
inline Vec vectorAt(lua_State* L,int n){return {float(num(L,n)),float(num(L,n+1)),float(num(L,n+2))};}
void push(lua_State* L,Vec v) {lua_pushnumber(L,v.x);lua_pushnumber(L,v.y);lua_pushnumber(L,v.z);}
template<class F> int call(lua_State* L,F&& f) {
    try {
        if(!app || app->failed) throw std::logic_error("Sessao inativa");
        return f(*app);
    } catch(const std::exception& e) {
        note("ERROR %s",e.what());
        if(app){app->failed=true;app->rig.disarm();}
        lua_pushnumber(L,-2);
        return 1;
    }
}
SHORT axis(float x){return SHORT(std::lround(std::clamp(x,-1.f,1.f)*32767.f));}
}

extern "C" DWORD WINAPI GetGamepadState(DWORD i, XINPUT_STATE* state) {
    if(i!=0 || !state)return ERROR_DEVICE_NOT_CONNECTED;
    *state={};
    static DWORD sequence=0;
    state->dwPacketNumber=++sequence;
    if(!app || app->failed)return ERROR_SUCCESS;
    auto& g=state->Gamepad;
    if(!app->began) {
        // Only on the play area's "press a key" loading screen.
        auto t=GetTickCount64()-app->armedAt;
        if(t>150 && (t%1100)>825)g.wButtons=XINPUT_GAMEPAD_A;
        return ERROR_SUCCESS;
    }
    auto& p=app->rig.pad;
    g.sThumbLX=axis(p.moveX);g.sThumbLY=axis(p.moveY);
    g.sThumbRX=axis(p.cutX);g.sThumbRY=axis(p.cutY);
    if(app->resetPressed)g.wButtons|=XINPUT_GAMEPAD_BACK;
    if(p.jump)g.wButtons|=XINPUT_GAMEPAD_A;
    if(p.tool==Tool::Laser)g.wButtons|=XINPUT_GAMEPAD_LEFT_SHOULDER;
    if(p.tool==Tool::Rocket)g.wButtons|=XINPUT_GAMEPAD_RIGHT_SHOULDER;
    if(p.tool==Tool::Rope)g.wButtons|=XINPUT_GAMEPAD_B;
    return ERROR_SUCCESS;
}
extern "C" DWORD WINAPI SetGamepadVibration(DWORD i,XINPUT_VIBRATION*) {
    return i==0 ? ERROR_SUCCESS:ERROR_DEVICE_NOT_CONNECTED;
}

extern "C" int tb_start(lua_State* L) {
    if(app) {app->xr.stop();app.reset();}
    if(auto f=std::fopen("TinyVR.log","w"))std::fclose(f);
    app=std::make_unique<Game>();
    note("TinyAndBigVR start scale=%.3f eyeHeight=%.3f snap=%.1f",app->rig.origin.scale,app->rig.origin.eyeHeight,app->snap);
    lua_pushnumber(L,1);return 1;
}
extern "C" int tb_begin(lua_State* L) {
    return call(L,[&](Game& g){
        g.farPlane=float(num(L,7));
        g.rig.rocketArmed=num(L,8)>0;
        g.rig.cutting=num(L,9)>0;
        int result=g.frame(vectorAt(L,1),vectorAt(L,4));
        lua_pushnumber(L,result);
        return 1;
    });
}
extern "C" int tb_aim(lua_State* L) {
    return call(L,[&](Game& g){
        auto& out=g.rig.pad;
        if(!out.hasRay)return 0;
        push(L,out.ray.p);push(L,out.ray.q.forward());return 6;
    });
}
extern "C" int tb_pointer(lua_State* L) {
    return call(L,[&](Game& g){
        int i=int(num(L,1));
        if(i<0 || i>1 || !g.rig.tracked[i])return 0;
        auto const& r=g.rig;
        auto const& target=(i==1 && r.pad.tool==Tool::Laser)?r.pad.ray:r.aim[i];
        push(L,target.p);push(L,target.q.forward());
        lua_pushnumber(L,int(r.pad.tool));lua_pushnumber(L,r.pad.pull);return 8;
    });
}
extern "C" int tb_muzzle(lua_State* L) {
    return call(L,[&](Game& g){
        auto& r=g.rig;
        if(!r.tracked[1])return 0;
        push(L,r.aim[1].p+r.aim[1].q.forward()*(.218f*r.origin.scale));
        return 3;
    });
}
extern "C" int tb_hit(lua_State* L) {
    return call(L,[&](Game& g){
        int i=int(num(L,1));
        if(i<0 || i>1)return 0;
        Vec p=vectorAt(L,2),n=vectorAt(L,5);
        if(p.finite() && n.finite())g.rig.hits[i]={p,n.unit(),true,num(L,8)>0};
        return 0;
    });
}
extern "C" int tb_guide(lua_State* L) {
    return call(L,[&](Game& g){
        auto& r=g.rig;
        if(r.pad.tool!=Tool::Laser)return 0;
        Vec swipe=r.flatRight*r.pad.cutX+r.flatUp*r.pad.cutY;
        if(swipe.length()<.02f)return 0;
        push(L,swipe*(.175f/Rig::spans));lua_pushnumber(L,Rig::spans);
        return 4;
    });
}
extern "C" int tb_sample(lua_State* L) {
    return call(L,[&](Game& g){
        int k=int(num(L,1))+Rig::spans;
        Vec p=vectorAt(L,2);
        if(k>=0 && k<=Rig::spans*2 && p.finite()){
            g.rig.line[k]=p;g.rig.pointValid[k]=true;
        }
        return 0;
    });
}
extern "C" int tb_eye(lua_State* L) {
    return call(L,[&](Game& g){
        int eye=int(num(L,1));
        if(eye!=g.captured || eye<0 || eye>1)throw std::logic_error("Ordem dos olhos");
        g.eye=eye;
        auto& cam=g.rig.eyes[eye];
        auto& lens=g.rig.projection[eye];
        // Scape stores the inverse of the OpenXR orientation.
        auto q=cam.q.inverse();
        push(L,cam.p);
        lua_pushnumber(L,q.x);lua_pushnumber(L,q.y);lua_pushnumber(L,q.z);lua_pushnumber(L,q.w);
        lua_pushnumber(L,lens.radians());lua_pushnumber(L,nearPlane);
        return 9;
    });
}
extern "C" int tb_draw(lua_State* L) {
    return call(L,[&](Game& g){
        if(g.eye<0 || g.eye>1) throw std::logic_error("Passagem de ferramentas fora da cena");
        drawTools(g.rig,g.eye,g.farPlane);
        return 0;
    });
}
extern "C" int tb_capture(lua_State* L) {
    return call(L,[&](Game& g){
        if(g.eye<0 || g.eye>1) throw std::logic_error("Captura fora da cena");
        g.xr.submit(g.eye,g.rig.projection[g.eye].crop);
        ++g.captured;
        return 0;
    });
}
extern "C" int tb_finish(lua_State* L) {
    return call(L,[&](Game& g){
        if(g.rig.hits[0].attached && !g.latched)g.xr.vibrate(0,.71f,.057f);
        g.latched=g.rig.hits[0].attached;
        g.xr.end();g.eye=-1;
        if(g.captured!=2)throw std::logic_error("Faltou uma das duas imagens");
        ++g.rendered;
        if(g.rendered==1 || g.rendered%300==0) {
            auto& r=g.rig;
            note("stereo=%d frame=%d left=%d right=%d separation=%.5f",
                 g.rendered,g.xr.frameNo,r.tracked[0],r.tracked[1],(r.eyes[1].p-r.eyes[0].p).length());
        }
        lua_pushnumber(L,1);return 1;
    });
}
extern "C" int tb_note(lua_State* L) {
    const char* line=lua_tostring(L,1);
    if(line)note("Scape %.500s",line);
    return 0;
}
extern "C" int tb_stats(lua_State* L) {
    lua_pushnumber(L,app?app->xr.frameNo:0);
    lua_pushnumber(L,app?app->rendered:0);
    return 2;
}
extern "C" int tb_stop(lua_State*) {
    if(app) {
        note("stopped completed=%d failed=%d",app->rendered,app->failed);
        app->xr.stop();app.reset();
    }
    return 0;
}
