#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace vr {
constexpr float pi = 3.14159265358979323846f;
constexpr float rad(float degrees) { return degrees * pi / 180.f; }

struct Vec {
    float x=0, y=0, z=0;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float s) const { return {x*s,y*s,z*s}; }
    float dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
    Vec cross(Vec b) const { return {y*b.z-z*b.y, z*b.x-x*b.z, x*b.y-y*b.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    Vec unit() const { float n = length(); return n>0.00001f ? *this*(1.f/n) : Vec{}; }
    bool finite() const { return std::isfinite(x) && std::isfinite(y) && std::isfinite(z); }
};
constexpr Vec X{1,0,0}, Y{0,1,0}, Z{0,0,1}, FWD{0,0,-1};

struct Quat {
    float x=0, y=0, z=0, w=1;
    Quat inverse() const { return {-x,-y,-z,w}; }
    static Quat axis(Vec a, float radians) {
        Vec v=a.unit()*std::sin(radians*.5f);
        return {v.x,v.y,v.z,std::cos(radians*.5f)};
    }
    Quat operator*(Quat b) const {
        Vec av{x,y,z},bv{b.x,b.y,b.z};
        Vec v=bv*w+av*b.w+av.cross(bv);
        return {v.x,v.y,v.z,w*b.w-av.dot(bv)};
    }
    Vec rotate(Vec v) const {
        Vec u{x,y,z}; Vec t=u.cross(v)*2.f;
        return v + t*w + u.cross(t);
    }
    Vec forward() const { return rotate(FWD); }
    Vec right() const { return rotate(X); }
    Vec up() const { return rotate(Y); }
    bool valid() const { return std::abs(x*x+y*y+z*z+w*w-1.f)<0.002f; }
};

struct Pose {
    Vec p;
    Quat q;
    Vec point(Vec local) const { return p+q.rotate(local); }
    Pose operator*(Pose child) const { return {point(child.p),q*child.q}; }
    bool valid() const { return p.finite() && q.valid(); }
};

inline float heading(Vec fwd) { return std::atan2(-fwd.x,-fwd.z); }
struct Fov {
    float left=-pi/4, right=pi/4, up=pi/4, down=-pi/4;
};
struct Crop {
    float x0=0, y0=0, x1=1, y1=1;
};
// Scape only exposes symmetric projection. Render the enclosing square,
// then select the exact asymmetric tangent-space rectangle for this eye.
struct Projection {
    float tangent=1.f;
    Crop crop;
    static Projection from(Fov a) {
        float l=std::tan(a.left),r=std::tan(a.right),b=std::tan(a.down),t=std::tan(a.up);
        float k=std::max({-l,r,-b,t});
        if (!(l<r && b<t && k>.1f && k<20.f)) return {};
        auto uv=[k](float x) {return .5f+.5f*x/k;};
        return {k,{uv(l),uv(b),uv(r),uv(t)}};
    }
    float radians() const { return 2.f*std::atan(tangent); }
};
struct View {
    Pose pose;
    Fov fov;
};
struct Hand {
    Pose aim, grip;
    bool tracked=false;
    float trigger=0, squeeze=0;
    float stickX=0,stickY=0;
    bool primary=false, secondary=false, stickClick=false;
};
struct Tracking {
    View eyes[2];
    Hand hands[2];
    bool valid=false, focused=false;
    Vec center() const {return (eyes[0].pose.p+eyes[1].pose.p)*.5f;}
    Vec forward() const {return (eyes[0].pose.q.forward()+eyes[1].pose.q.forward()).unit();}
};

struct Origin {
    Vec neutral;
    float localYaw=0, worldYaw=0, turn=0;
    // The model's eyes are ~0.98 game units above the ground. The world
    // origin of the actor is ~0.63 above it. Keep one scale for head, IPD
    // and both hands. Recenter never copies the cinematic camera's pitch.
    float scale=.64f, eyeHeight=.35f;
    bool ready=false;
    void reset(const Tracking& t, Vec direction) {
        neutral=t.center();
        Vec flat=t.forward();flat.y=0;
        // A vertical gaze has no reliable horizontal heading. The eye
        // right vectors still define the horizon in this pose.
        if(flat.length()<=.25f)
            flat=Y.cross(t.eyes[0].pose.q.right()+t.eyes[1].pose.q.right());
        localYaw=heading(flat);
        direction.y=0;
        worldYaw=direction.length()>.0001f?heading(direction):0.f;
        turn=0; ready=true;
    }
    Quat basis() const { return Quat::axis(Y,worldYaw-localYaw+turn); }
    Pose world(Pose p, Vec actor) const {
        Quat rot=basis();
        return {actor+Y*eyeHeight+rot.rotate(p.p-neutral)*scale, rot*p.q};
    }
    // Rotate around the current eyes instead of the tracking origin.
    void snap(float delta,Vec head) {
        Vec prev=basis().rotate(head-neutral);
        turn=std::remainder(turn+delta,2*pi);
        neutral=head-basis().inverse().rotate(prev);
    }
};
inline float dead(float x, float zone=.20f) {
    return std::copysign(std::clamp((std::abs(x)-zone)/(1.f-zone),0.f,1.f),x);
}
}
