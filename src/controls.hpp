#pragma once
#include "space.hpp"

namespace vr {
enum class Tool { None, Laser, Rope, Rocket };
struct Output {
    Tool tool=Tool::None,previous=Tool::None;
    Pose ray{};
    float moveX=0,moveY=0,cutX=0,cutY=0,pull=0;
    bool jump=false,rocketMode=false,hasRay=false;
};
struct Contact {
    Vec point{},normal{};
    bool valid=false,attached=false;
};
struct Rig {
    Contact hits[2];
    static constexpr int spans=6;
    std::array<Vec,2*spans+1> line{};
    std::array<bool,2*spans+1> pointValid{};
    bool rocketArmed=false,cutting=false;
    Origin origin;
    Pose eyes[2],aim[2],grips[2];
    bool tracked[2]{};
    Projection projection[2];
    Output pad{};
    bool recentered=false,turnReady=true,leftReady=false,rightReady=false;
    Vec anchor{},lockedForward{},flatRight{},flatUp{};
    Pose localStart{},ropeStart{};
    Vec lastFlat=FWD;

    void disarm() {
        pad={};tracked[0]=tracked[1]=false;
        leftReady=rightReady=turnReady=false;
    }
    void update(const Tracking& t,Vec base,Vec gameDirection,bool recenter,float snapDegrees) {
        pointValid.fill(false);
        if(!t.valid){disarm();return;}
        const auto& left=t.hands[0];
        const auto& right=t.hands[1];
        const bool resetButton=t.focused && left.tracked && left.primary;
        if(!origin.ready || recenter || (resetButton && !recentered)) {
            origin.reset(t,gameDirection);
            disarm();
        }
        recentered=resetButton;
        if(std::abs(right.stickX)<.35f) turnReady=true;
        if(turnReady && t.focused && right.tracked && std::abs(right.stickX)>.75f && pad.tool==Tool::None) {
            origin.snap(-std::copysign(rad(snapDegrees),right.stickX),t.center());
            turnReady=false;
        }
        for(int i=0;i<2;i++){
            hits[i]={};
            eyes[i]=origin.world(t.eyes[i].pose,base);
            projection[i]=Projection::from(t.eyes[i].fov);
            tracked[i]=t.focused && t.hands[i].tracked;
            if(tracked[i]) {
                aim[i]=origin.world(t.hands[i].aim,base);
                grips[i]=origin.world(t.hands[i].grip,base);
                // The controller's grip is in the palm. Keep the tool axis
                // above it and use the runtime's aim direction for both
                // the rendered barrel and the game's picking ray.
                aim[i].p=grips[i].p+aim[i].q.up()*(.055f*origin.scale);
            }
        }
        if(!t.focused){disarm();return;}
        // Avoid immediately firing when a controller returns while squeezed.
        if(!tracked[0])leftReady=false;
        if(!tracked[1])rightReady=false;
        if(tracked[0] && left.trigger<.30f)leftReady=true;
        if(tracked[1] && right.trigger<.30f && !right.secondary)rightReady=true;
        Tool old=pad.tool;
        Pose oldRay=pad.ray;
        pad={};pad.previous=old;
        pad.rocketMode=rocketArmed || right.squeeze>.55f || right.secondary;
        const bool useLeft=leftReady && left.trigger>(old==Tool::Rope?.35f:.62f);
        const bool useRight=rightReady && (right.trigger>((old==Tool::Laser || old==Tool::Rocket)?.35f:.62f) || right.secondary);
        if(old==Tool::Rope && useLeft) pad.tool=Tool::Rope;
        else if((old==Tool::Laser || old==Tool::Rocket) && useRight) pad.tool=old;
        else if(old==Tool::None) {
            if(useLeft)pad.tool=Tool::Rope;
            else if(useRight)pad.tool=pad.rocketMode?Tool::Rocket:Tool::Laser;
        }
        if(pad.tool==Tool::Rope) {
            if(old!=Tool::Rope)ropeStart={left.grip.p,left.aim.q};
            // Positive only when the hand is drawn back along the initial
            // pointing direction. Head and stick motion do not add tension.
            float retreat=(ropeStart.p-left.grip.p).dot(ropeStart.q.forward());
            pad.pull=std::clamp((retreat-.045f)/.135f,0.f,1.f);
        }
        if(pad.tool==Tool::Laser) {
            pad.rocketMode=false;
            if(old!=Tool::Laser) {
                localStart=right.aim;
                lockedForward=aim[1].q.forward();
                flatRight=lockedForward.cross(Y).unit();
                if(flatRight.length()<.5f)flatRight=aim[1].q.right();
                flatUp=flatRight.cross(lockedForward).unit();
                anchor=aim[1].p-base;
            }
            // Tiny draws a symmetric line about the original picked point.
            // Use hand movement/rotation, never head motion, to steer this line.
            pad.hasRay=true;
            pad.ray={base+anchor,origin.basis()*localStart.q};
            Vec delta=aim[1].q.forward()-lockedForward+(aim[1].p-pad.ray.p)*(.45f/origin.scale);
            float dx=delta.dot(flatRight),dy=delta.dot(flatUp);
            float length=std::hypot(dx,dy);
            if(length>.014f) {
                float mag=std::clamp(.27f+length*4.9f,0.f,1.f);
                pad.cutX=mag*dx/length;pad.cutY=mag*dy/length;
            }
        } else if(pad.tool!=Tool::None) {
            pad.hasRay=true;
            pad.ray=aim[pad.tool==Tool::Rope?0:1];
        } else if(old!=Tool::None) {
            pad.hasRay=true;pad.ray=oldRay;
        }
        pad.jump=right.tracked && right.primary;
        Vec forward=origin.basis().rotate(t.forward());
        forward.y=0;
        if(forward.length()>.25f)lastFlat=forward.unit();
        Vec walk=lastFlat*dead(left.stickY)+lastFlat.cross(Y)*dead(left.stickX);
        if(!left.tracked)walk={};
        gameDirection.y=0;
        Vec face=gameDirection.unit();
        float inv=1.f/std::max(1.f,walk.length());
        pad.moveX=walk.dot(face.cross(Y))*inv;
        pad.moveY=walk.dot(face)*inv;
    }
};
}
