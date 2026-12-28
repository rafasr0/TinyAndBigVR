#pragma once
#include "space.hpp"
#include <string_view>

// Only OpenXR input. No access to the mod's menu state or gamepad.
namespace lab {
struct MenuInput {
    int pointing=-1,row=-1;
    bool trigger[2]{},a=false,b=false,y=false,x=false;
    float walk=0,tilt=0,lean=0;
    bool active=false,compact=false;
    MenuInput(std::string_view scenario,int frame){
        auto pulse=[&](int n){return frame>=n && frame<n+3;};
        auto aim=[&](int n,int target,int side=1) {
            if(frame>=n-6 && frame<n+4){pointing=side;row=target;}
            if(pulse(n))trigger[side]=true;
        };
        active=true;
        if(scenario=="menu"){
            aim(18,4);aim(43,0,0);
            b=pulse(65) || pulse(80) || pulse(169) || pulse(199) || pulse(233);
            aim(95,5);aim(109,0,0);aim(122,1);aim(135,2);aim(148,3);
            aim(185,6,0);aim(216,3);aim(249,2);aim(275,6,0);
            y=pulse(325) || pulse(377);
            if(frame>299 && frame<357)walk=.7f;
            if(frame>=304 && frame<=312)trigger[1]=true;
            if(frame>335 && frame<370)tilt=.11f;
        } else if(scenario=="language"){
            // Switch from the title, play in Portuguese, then switch
            // back from the nine-row Settings page while paused.
            aim(18,5);aim(36,4);aim(60,1,0);
            b=pulse(82) || pulse(103) || pulse(267) || pulse(286);
            aim(121,1);aim(142,0,0);
            y=pulse(175) || pulse(308);
            aim(195,6);aim(220,4);aim(246,0,0);
            compact=frame>=214 && frame<224;
        } else if(scenario=="pointer"){
            // Both rays outside the panel. Use the stick + A, then try
            // the checkpoint, reload the level, and press B to resume.
            if(pulse(8) || pulse(28) || pulse(38))walk=-1;
            a=pulse(18) || pulse(48);
            y=pulse(112) || pulse(365) || pulse(458);
            aim(136,1);aim(388,2,0);b=pulse(488);
            if(frame>64 && frame<106)walk=.70f;
        } else if(scenario=="stages") {
            // Start at the cliff. Use the pause menu to visit all 13
            // playable maps and both films without restarting OpenXR.
            const int n=(frame-1)/176;
            const int at=n*176;
            if(n<15) {
                y=pulse(at+7);
                if(n<13) {
                    aim(at+22,n<6?3:4);
                    aim(at+40,n<6?n:n-6,n%2);
                } else {
                    aim(at+22,7);aim(at+38,4);aim(at+54,n-13);
                }
                if(n<13 && frame>=at+133 && frame<=at+149)walk=.61f;
                if(frame>=at+80 && frame<=at+120)lean=.12f*std::sin((frame-at-80)*vr::pi/40);
            }
        } else if(scenario=="journey"){
            aim(17,0);y=pulse(122);aim(148,1,0);
            y=y || pulse(204) || pulse(261);
            if(frame>215 && frame<255)tilt=.13f;
        } else if(scenario=="ending"){
            // Stop advancing before the credits end so the returning
            // title menu cannot accidentally launch a second campaign.
            a=frame<15000 && frame%63<4;
        } else if(scenario=="lesson"){
            if(frame>20 && frame<660 && frame%100>=10)walk=.90f;
        } else if(scenario=="film"){
            if(frame>=85 && frame<=220)lean=.15f*std::sin((frame-85)*vr::pi/135);
            y=pulse(238) || pulse(290);
            if(frame>=325 && frame<=425)lean=.15f*std::sin((frame-325)*vr::pi/100);
            x=pulse(375) || pulse(459);
            // Keep the same manual dialogue open while switching the UI.
            y=y || pulse(501) || pulse(581);
            aim(520,6);aim(540,4);aim(560,1,0);
            compact=frame>=534 && frame<544;
        } else active=false;
    }
    vr::Pose handPose(int side,bool grip) const {
        float sign=side?1.f:-1.f;
        vr::Vec p{.245f*sign,1.34f,-.44f};
        const int center=compact?186+63*row:191+72*row;
        vr::Vec to=side==pointing?vr::Vec{-.25f,1.50f+(400-center)/500.f,-2}:
                                 vr::Vec{1.55f*sign,.535f,-2.f};
        vr::Vec d=to-p;
        auto q=vr::Quat::axis(vr::Y,vr::heading(d))*vr::Quat::axis(vr::X,std::atan2(d.y,std::hypot(d.x,d.z)));
        return grip?vr::Pose{p-q.up()*.055f,q*vr::Quat::axis(vr::X,-.60f)}:vr::Pose{p,q};
    }
};
}
