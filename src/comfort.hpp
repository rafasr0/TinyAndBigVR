#pragma once
#include "space.hpp"
#include <cstdint>

namespace vr {
struct Comfort {
    float snap=30,scale=.64f,height=.35f;
    int speed=100,vignette=0;
    bool handRelative=false,teleport=false;
};

// A teleport is a separate, deliberate gesture. Releasing the stick,
// losing tracking or leaving gameplay cancels it. A can't also jump.
struct Teleport {
    bool ready=false,aiming=false,confirm=false,visible=false,valid=false;
    Vec start{},end{},normal{},bend{};
    void input(const Tracking& t,bool free) {
        const auto& left=t.hands[0];
        const auto& right=t.hands[1];
        confirm=false;
        if(!free || !t.focused || !t.valid || !left.tracked || !right.tracked ||
           left.primary || left.secondary || left.stickClick || right.stickClick || right.secondary ||
           std::abs(right.stickX)>.5f || left.trigger>.3f || right.trigger>.3f) {
            *this={};return;
        }
        if(aiming && left.stickY<.4f) *this={};
        if(!aiming && std::abs(left.stickY)<.2f && std::abs(left.stickX)<.2f && !right.primary)
            ready=true;
        if(ready && !aiming && left.stickY>.7f && !right.primary) {
            aiming=true;ready=false;
        } else if(aiming && right.primary)confirm=true;
    }
    // A target must have been shown in the previous stereo pair and be
    // checked again immediately before the engine is asked to move.
    bool land(Vec from,Vec to,Vec midpoint,Vec up,bool allowed) {
        const bool stable=visible && valid && (end-to).length()<.18f;
        const bool safe=from.finite() && to.finite() && midpoint.finite() && up.finite();
        visible=safe;valid=safe && allowed && up.y>.78f;
        start=from;end=to;bend=midpoint;normal=up.unit();
        const bool move=confirm && stable && valid;
        if(confirm)*this={};
        return move;
    }
};

// Use the character's translation, never the headset's physical motion.
// Sample once per predicted stereo frame, including when physics updates
// at a lower rate. Discontinuities must not carry a fade into a new scene.
struct MotionVignette {
    Vec last{};
    int64_t previous=0;
    float fade=0,hold=0;
    bool ready=false;
    void update(bool enabled,Vec base,int64_t displayTime) {
        if(!enabled || !base.finite()){*this={};return;}
        const float dt=ready?float(displayTime-previous)*1.e-9f:0;
        const float distance=(base-last).length();
        last=base;previous=displayTime;ready=true;
        if(dt<=0 || dt>.2f || distance>std::max(1.25f,55.f*dt)) {
            fade=hold=0;
            return;
        }
        if(distance>std::max(.001f,.18f*dt))hold=.075f;
        else hold=std::max(0.f,hold-dt);
        fade=std::clamp(fade+(hold>0?dt/.18f:-dt/.32f),0.f,1.f);
    }
    float strength() const {return fade*fade*(3.f-2.f*fade);}
};
}
