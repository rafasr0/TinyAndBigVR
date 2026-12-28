#include "headset.hpp"
#include "visual.hpp"
#include "board.hpp"
#include "audio.hpp"
#include "gestures.hpp"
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
    Panel panel;
    Board board;
    int eye=-1;
    Shortcuts shortcuts{};
    bool began=false,latched=false,resetPressed=false;
    float farPlane=1100;
    int captured=0, rendered=0,notice=-1,scheduled=0,credit=0;
    bool pendingCenter=false, quitting=false, failed=false;
    bool cinema=false,firstPlay=true,block=false,departing=false,homeNext=false;
    uint64_t now=0;
    Edge advance,centerScreen;
    bool advancePressed=false;
    Game() {
        panel.language=Language::current();
        panel.comfort.scale=config("TINYVR_SCALE",.64f,.35f,1.4f);
        panel.comfort.height=config("TINYVR_HEIGHT",.35f,.1f,.9f);
        panel.comfort.snap=config("TINYVR_TURN",30.f,10.f,90.f);
        panel.comfort.speed=int(config("TINYVR_SPEED",100,50,100));
        panel.comfort.vignette=int(config("TINYVR_VIGNETTE",0,0,3));
        panel.comfort.handRelative=config("TINYVR_HAND_RELATIVE",0,0,1)>0;
        panel.comfort.teleport=config("TINYVR_TELEPORT",0,0,1)>0;
        panel.story=config("TINYVR_STORY",0,0,1)>0;
        panel.last=int(config("TINYVR_LAST",0,0,100));
        homeNext=config("TINYVR_MENU",0,0,1)>0;
    }
    void enter(int stage,int mask) {
        board.clear();
        advance=centerScreen={};advancePressed=false;
        rig=Rig{};rig.origin.scale=panel.comfort.scale;rig.origin.eyeHeight=panel.comfort.height;
        rig.available=mask;
        panel.enter(stage,homeNext);panel.entries.clear();
        homeNext=false;firstPlay=true;cinema=false;departing=false;
        block=true;resetPressed=latched=false;shortcuts={};
        notice=-1;scheduled=0;credit=0;
        note("stage index=%d frame=%d tools=%d title=%d story=%d",stage,xr.frameNo,mask,panel.open(),panel.story);
    }
    int frame(Vec base,Vec gameDirection,bool movie) {
        if(!began) {
            began=true;
            xr.init();
        }
        if(quitting || failed)return -1;
        resetPressed=false;
        listener.sync(rig);
        if(!xr.begin(tracking)) {
            board.motion={};board.blinkUntil=0;
            rig.disarm();shortcuts={};panel.lost();block=true;advance=centerScreen={};advancePressed=false;
            return xr.exiting?-1:0;
        }
        now=GetTickCount64();
        if(xr.recenter) {pendingCenter=true;xr.recenter=false;}
        const bool wasOpen=panel.open(),wasFilm=cinema;
        const auto wasPage=panel.page;
        cinema=movie || panel.entry(panel.active).group==3;
        const auto& left=tracking.hands[0];
        bool recenterFilm=centerScreen.press(cinema && !wasOpen && tracking.focused && left.tracked,
                                              left.primary,!left.primary);
        if(cinema && (!wasFilm || pendingCenter || recenterFilm))board.anchorScreen(tracking);
        if(recenterFilm)note("cinema centered frame=%d",xr.frameNo);
        if(cinema!=wasFilm)note("cinema=%d frame=%d",cinema,xr.frameNo);
        if(pendingCenter)board.speech.anchored=false;
        panel.update(tracking,now,pendingCenter);
        board.speech.frame(now,tracking.focused && !panel.open(),cinema);
        if(scheduled){panel.target=scheduled;scheduled=0;}
        if(panel.target) {
            if(panel.target<0){homeNext=true;panel.target=panel.first(1)+1;panel.story=false;}
            if(!panel.valid(panel.target))throw std::logic_error("Destino fora do catalogo");
            if(!wasOpen || panel.pendingAnchor)panel.plane=horizon(tracking,Panel::distance,Panel::drop);
            note("load from=%d to=%d frame=%d",panel.active,panel.target,xr.frameNo);
        }
        if(wasPage!=panel.page || panel.changed || panel.buzz>=0 || (panel.open() && xr.frameNo==1))
            note("menu page=%d choice=%d frame=%d hand=%d snap=%.0f scale=%.2f height=%.2f story=%d lang=%s",
                 int(panel.page),panel.selected,xr.frameNo,panel.buzz,panel.comfort.snap,panel.comfort.scale,panel.comfort.height,panel.story,panel.language.code());
        if(panel.changed) {
            const auto change=panel.setting;
            const bool reset=change==Choice::Defaults;
            if(change==Choice::English || change==Choice::Portuguese)
                note("preference language=%s",panel.language.code());
            if(reset || change==Choice::Turn)note("preference turn=%.0f",panel.comfort.snap);
            if(reset || change==Choice::Scale)note("preference scale=%.2f",panel.comfort.scale);
            if(reset || change==Choice::Height)note("preference height=%.2f",panel.comfort.height);
            if(reset || change==Choice::Movement)note("preference teleport=%d",panel.comfort.teleport);
            if(reset || change==Choice::Vignette)note("preference vignette=%d",panel.comfort.vignette);
            if(reset || change==Choice::Speed)note("preference speed=%d",panel.comfort.speed);
            if(reset || change==Choice::Direction)note("preference hand_relative=%d",panel.comfort.handRelative);
            if(reset || change==Choice::Story)note("preference story=%d",panel.story);
        }
        if(panel.buzz>=0)xr.vibrate(panel.buzz,.26f,.026f);
        block=panel.open() || wasOpen || cinema || wasFilm || panel.target || !tracking.focused;
        const auto& right=tracking.hands[1];
        advancePressed=advance.press(cinema && !wasOpen && !panel.open() && !panel.target &&
            tracking.focused && right.tracked,right.primary,!right.primary);
        if(advancePressed)note("advance frame=%d",xr.frameNo);
        if(firstPlay && !cinema && !panel.open() && !panel.target) {
            firstPlay=false;rig.origin.ready=false;
            const auto& e=panel.entry(panel.active);
            if(e.group!=3)panel.last=panel.active;
            if(e.group==2 || panel.active==panel.first(1))notice=0;
            note("playing=%s index=%d frame=%d lang=%s",e.key.c_str(),panel.active,xr.frameNo,panel.language.code());
        }
        if(notice>=0 && !block){
            board.showHint(tracking,notice,now+5200);
            notice=-1;
        }
        rig.origin.scale=panel.comfort.scale;rig.origin.eyeHeight=panel.comfort.height;
        Tracking game=tracking;
        if(block)game.focused=false;
        rig.update(game,base,gameDirection,pendingCenter,panel.comfort);
        board.motion.update(panel.comfort.vignette>0 && !block && !pendingCenter && now>=board.blinkUntil,
                            base,xr.displayTime());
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
        const auto event=shortcuts.update(tracking,!block && rig.pad.tool==Tool::None,now);
        if(event.reset || panel.checkpoint) {
            rig.teleport={};board.motion={};
            resetPressed=true;
            note("checkpoint requested frame=%d",xr.frameNo);
            xr.vibrate(0,.44f,.06f);xr.vibrate(1,.44f,.06f);
        }
        if(event.quit || panel.quit) {quitting=true;xr.end();return -1;}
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
std::wstring wide(lua_State* L,int n) {
    const char* text=lua_tostring(L,n);
    if(!text)throw std::runtime_error("Texto de fase ausente");
    int len=int(std::strlen(text));
    UINT page=CP_UTF8;
    int count=MultiByteToWideChar(page,MB_ERR_INVALID_CHARS,text,len,nullptr,0);
    if(!count) {
        // Some of the retail scripts predate UTF-8.
        page=1252;
        count=MultiByteToWideChar(page,0,text,len,nullptr,0);
    }
    if(count<1 || count>1024)throw std::runtime_error("Texto de fase invalido");
    std::wstring result(count,L'\0');
    MultiByteToWideChar(page,0,text,len,result.data(),count);
    return result;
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
    if(!app->began || app->departing)return ERROR_SUCCESS;
    if(app->resetPressed)g.wButtons|=XINPUT_GAMEPAD_BACK;
    if(app->panel.radio)g.wButtons|=XINPUT_GAMEPAD_DPAD_LEFT;
    if(app->panel.nextSong)g.wButtons|=XINPUT_GAMEPAD_DPAD_RIGHT;
    if(app->advancePressed)g.wButtons|=XINPUT_GAMEPAD_A;
    if(app->block)return ERROR_SUCCESS;
    auto& p=app->rig.pad;
    g.sThumbLX=axis(p.moveX);g.sThumbLY=axis(p.moveY);
    g.sThumbRX=axis(p.cutX);g.sThumbRY=axis(p.cutY);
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
    if(!app) {
        app=std::make_unique<Game>();
        note("TinyAndBigVR start scale=%.3f eyeHeight=%.3f snap=%.1f",app->panel.comfort.scale,app->panel.comfort.height,app->panel.comfort.snap);
    }
    app->enter(int(num(L,1)),int(num(L,2)));
    lua_pushnumber(L,1);return 1;
}
extern "C" int tb_entry(lua_State* L) {
    return call(L,[&](Game& g){
        const char* key=lua_tostring(L,1);
        if(!key)throw std::logic_error("Fase sem identificador");
        g.panel.entries.push_back({key,{wide(L,2),wide(L,3),wide(L,4)},
                                       {wide(L,7),wide(L,8),wide(L,9)},int(num(L,5)),int(num(L,6))});
        return 0;
    });
}
extern "C" int tb_credit(lua_State* L) {
    return call(L,[&](Game& g){
        if(lua_gettop(L)>0){
            int index=int(num(L,1));
            if(index<0 || index>18)throw std::logic_error("Pagina de creditos invalida");
            g.credit=index;
            return 0;
        }
        lua_pushnumber(L,g.credit);return 1;
    });
}
extern "C" int tb_talk(lua_State* L) {
    return call(L,[&](Game& g){
        bool manual=num(L,4)>0;
        auto duration=uint64_t(1000*std::clamp(num(L,3),1.,12.));
        g.board.speech.say(wide(L,1),wide(L,2),duration,manual);
        note("speech frame=%d manual=%d chars=%d",g.xr.frameNo,manual,int(g.board.speech.words.size()));
        return 0;
    });
}
extern "C" int tb_pick(lua_State* L){
    const int mask=int(num(L,1));
    if(app && (mask==1 || mask==2 || mask==4)){
        app->rig.available|=mask;
        app->notice=mask;
        note("pickup=%d tools=%d",mask,app->rig.available);
    }
    return 0;
}
extern "C" int tb_story(lua_State* L){
    bool story=app?(app->panel.story && app->panel.hasGame):config("TINYVR_STORY",0,0,1)>0;
    lua_pushnumber(L,story?1:0);return 1;
}
extern "C" int tb_route(lua_State* L) {
    if(app && !app->departing) {
        auto dest=int(num(L,1));
        if(dest==0 || app->panel.valid(dest)){
            app->scheduled=dest==0?-1:dest;
            note("end stage=%d next=%d frame=%d",app->panel.active,dest,app->xr.frameNo);
        } else note("ERROR fase de destino desconhecida");
    }
    return 0;
}
extern "C" int tb_begin(lua_State* L) {
    return call(L,[&](Game& g){
        g.farPlane=float(num(L,7));
        g.rig.rocketArmed=num(L,8)>0;
        g.rig.cutting=num(L,9)>0;
        int result=g.frame(vectorAt(L,1),vectorAt(L,4),num(L,10)>0);
        lua_pushnumber(L,result);
        lua_pushnumber(L,g.panel.open()?1:0);
        lua_pushnumber(L,g.cinema?1:0);
        lua_pushnumber(L,g.panel.target);
        return 4;
    });
}
extern "C" int tb_film(lua_State* L){
    return call(L,[&](Game& g){g.board.captureFilm();return 0;});
}
extern "C" int tb_leave(lua_State*){
    if(app) {
        app->departing=true;
        app->block=true;
        app->rig.disarm();
        app->shortcuts={};
    }
    return 0;
}
extern "C" int tb_aim(lua_State* L) {
    return call(L,[&](Game& g){
        auto& out=g.rig.pad;
        if(!out.hasRay)return 0;
        push(L,out.ray.p);push(L,out.ray.q.forward());return 6;
    });
}
extern "C" int tb_teleport(lua_State* L) {
    return call(L,[&](Game& g) {
        auto& r=g.rig;
        if(!r.teleport.aiming || g.block || !r.tracked[0])return 0;
        const Vec dir=r.aim[0].q.forward();
        push(L,r.aim[0].p+dir*(.18f*r.origin.scale));push(L,dir);
        return 6;
    });
}
extern "C" int tb_landing(lua_State* L) {
    return call(L,[&](Game& g) {
        auto& t=g.rig.teleport;
        if(!t.aiming || g.block)return 0;
        const bool confirm=t.confirm;
        const bool move=t.land(vectorAt(L,1),vectorAt(L,4),vectorAt(L,7),vectorAt(L,10),num(L,13)>0);
        if(confirm) {
            note("teleport frame=%d accepted=%d",g.xr.frameNo,move);
            g.xr.vibrate(0,move?.42f:.16f,move?.065f:.035f);
            if(move) {
                g.board.motion={};g.board.blinkUntil=g.now+150;
                g.board.speech.anchored=false;
            }
        }
        lua_pushboolean(L,move);return 1;
    });
}
extern "C" int tb_pointer(lua_State* L) {
    return call(L,[&](Game& g){
        int i=int(num(L,1));
        if(i<0 || i>1 || !g.rig.tracked[i] || !g.rig.equipped(i))return 0;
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
        g.board.draw(g.panel,g.tracking,g.eye,g.cinema,g.rig.available,g.now,g.rig.teleport);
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
    lua_pushnumber(L,app?app->now:0);
    lua_pushnumber(L,app?app->board.motion.strength():0);
    lua_pushnumber(L,app?std::hypot(app->rig.pad.moveX,app->rig.pad.moveY):0);
    return 5;
}
extern "C" int tb_stop(lua_State*) {
    if(app) {
        note("stopped completed=%d failed=%d",app->rendered,app->failed);
        app->board.release();app->xr.stop();app.reset();
    }
    return 0;
}
