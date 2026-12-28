#include "controls.hpp"
#include <cassert>
#include <cstdio>

using namespace vr;
static bool same(Vec a,Vec b){ return (a-b).length()<.0001f; }
static void composedPoses(){
    Pose ref{{-1.f,.7f,-.8f},Quat::axis(Y,rad(38))};
    Pose local{{.3f,1.5f,-.6f},Quat::axis(X,rad(-15))};
    Pose combined=ref*local;
    assert(same(combined.p,ref.point(local.p)));
    assert(same(combined.point(FWD),ref.point(local.point(FWD))));
}
static int errors=0;
static void check(bool condition,const char* label) {
    if(!condition){std::fprintf(stderr,"FAIL %s\n",label);++errors;}
}

struct Trial {
    Rig rig{};
    Tracking t{};
    Vec base{12,-36,145};
    Trial(float scale=.64f) {
        rig.origin.scale=scale;
        t.valid=t.focused=true;
        t.hands[0].tracked=t.hands[1].tracked=true;
        t.hands[1].grip.p={.2f,1.3f,-.4f};
        setHead({{0,1.6f,0},{}});
        step();
    }
    void setHead(Pose head) {
        for(int i=0;i<2;++i)
            t.eyes[i].pose=head*Pose{X*(i?.032f:-.032f),{}};
    }
    void step(Vec camera=Z,bool changed=false) {rig.update(t,base,camera,changed,30);}
    Vec center() const {return (rig.eyes[0].p+rig.eyes[1].p)*.5f;}
};

static void equipmentTests() {
    // The campaign and retro maps unlock the same tools in this order.
    for(int mask : {0, 2, 3, 7}) {
        Trial c;
        auto& r=c.rig;
        auto& left=c.t.hands[0];
        auto& right=c.t.hands[1];
        r.available=mask;
        c.step();
        check(r.equipped(0)==bool(mask&2),"left tool visibility");
        check(r.equipped(1)==bool(mask&5),"right tool visibility");
        left.trigger=1;c.step();
        check(r.pad.tool==((mask&2)?Tool::Rope:Tool::None),"grapple unlock");
        left.trigger=0;c.step();
        right.trigger=1;c.step();
        check(r.pad.tool==((mask&1)?Tool::Laser:Tool::None),"laser unlock");
        right.trigger=0;c.step();
        right.secondary=true;c.step();
        check(r.pad.tool==((mask&4)?Tool::Rocket:Tool::None),"rocket unlock");
        right.secondary=false;c.step();
        right.squeeze=1;right.trigger=1;c.step();
        check(r.pad.rocketMode==bool(mask&4),"grip cannot unlock the rocket");
    }
}

static void recenterTests() {
    for(float scale:{.35f,.64f,1.4f}) {
        Trial c(scale);
        auto& r=c.rig;
        auto& left=c.t.hands[0];auto& right=c.t.hands[1];
        c.setHead({{.21f,1.44f,-.09f},Quat::axis(Y,.17f)*Quat::axis(X,.3f)});
        right.stickX=1;c.step();
        right.stickX=0;right.trigger=1;c.step();
        right.grip.p.x+=.20f;c.step();
        auto view=r.eyes[0].q.forward();
        auto hand=r.aim[1].p-c.center();
        auto ray=r.pad.ray;
        Vec swipe{r.pad.cutX,r.pad.cutY,0};
        // Known changes are mapped back into the old space by the headset.
        // Preserve an in-progress cut while the pose samples cross that boundary.
        Pose ref{{-.8f,.6f,.7f},Quat::axis(Y,1.2f)};
        Quat inv=ref.q.inverse();
        Pose shifted{inv.rotate(ref.p*(-1)),inv};
        auto map=[&](Pose& p){p=ref*(shifted*p);};
        for(auto& e:c.t.eyes)map(e.pose);
        for(auto& h:c.t.hands){map(h.aim);map(h.grip);}
        c.step(X);
        check(same(r.pad.ray.p,ray.p) && same(r.pad.ray.q.forward(),ray.q.forward()),"mapped reference keeps aim");
        check(swipe.x>.5f && same(swipe,{r.pad.cutX,r.pad.cutY,0}),"mapped reference keeps swipe");
        // The gameplay camera follows the tool. X only recenters the body.
        left.primary=true;c.step(X);
        check(same(c.center(),c.base+Y*r.origin.eyeHeight),"X centers head");
        check(same(view,r.eyes[0].q.forward()),"X preserves gaze and snap turn");
        check(same(hand,r.aim[1].p-c.center()),"X preserves tool relative to head");
        check(same(r.eyes[1].p-r.eyes[0].p,r.eyes[0].q.right()*(scale*.064f)),"scaled IPD");
        check(r.pad.tool==Tool::None,"X disarms held tool");
        for(auto& e:c.t.eyes)e.pose.p.y+=.1f;
        c.step();
        check(std::abs(c.center().y-c.base.y-r.origin.eyeHeight-.1f*scale)<.0001f,"X rising edge");
        left.primary=false;c.step();
        // An unknown reference change loses position but need not rotate the world.
        view=r.eyes[0].q.forward();
        c.setHead({{-.8f,.22f,.4f},Quat::axis(Y,-1.f)*Quat::axis(X,.3f)});
        c.step(FWD,true);
        check(same(c.center(),c.base+Y*r.origin.eyeHeight),"reference change centers head");
        check(same(view,r.eyes[0].q.forward()),"reference change preserves heading");
    }
}

static void recoveryTests() {
    Trial turn;
    turn.t.hands[1].tracked=false;turn.step();
    turn.t.hands[1].stickX=1;turn.t.hands[1].tracked=true;turn.step();
    check(turn.rig.origin.turn==0,"tracking recovery cannot initiate snap");
    for(int loss=0;loss<3;++loss) {
        Trial c;
        auto& left=c.t.hands[0];auto& right=c.t.hands[1];
        auto& r=c.rig;
        auto start=c.center();
        if(loss==0)c.t.focused=false;
        if(loss==1)c.t.valid=false;
        if(loss==2)left.tracked=right.tracked=false;
        c.step();
        c.t.focused=c.t.valid=left.tracked=right.tracked=true;
        c.setHead({{0,1.7f,0},{}});
        left.primary=right.primary=true;
        left.stickY=right.stickX=right.trigger=1;c.step();c.step();
        check(same(c.center(),start+Y*.064f),"held X after tracking loss");
        check(!r.pad.jump && r.pad.tool==Tool::None,"held A or trigger after tracking loss");
        check(r.pad.moveY==0 && r.pad.moveX==0,"held movement after tracking loss");
        check(r.origin.turn==0,"held snap after tracking loss");
        left.primary=right.primary=false;
        left.stickY=right.stickX=right.trigger=0;c.step();
        right.primary=true;left.stickY=right.stickX=1;c.step();
        check(r.pad.jump && r.pad.moveY>.8f && r.origin.turn<0,"controls rearmed on release");
    }
}

static void verticalTests(){
    Trial start;
    start.rig=Rig{};
    start.setHead({{0,1.6f,0},Quat::axis(Y,.9f)*Quat::axis(X,pi/2)});
    start.step();
    check(same(start.rig.eyes[0].q.right(),X*(-1)),"vertical startup keeps headset yaw");
    Trial walk;
    walk.setHead({{0,1.6f,0},Quat::axis(X,pi/2)});
    walk.t.hands[0].stickY=walk.t.hands[1].stickX=1;walk.step();
    check(std::abs(walk.rig.pad.moveX-.5f)<.0001f,"overhead snap updates movement");
    for(float pitch:{89.5f,-89.5f,75.f,-75.f}) {
        Trial c;
        auto& right=c.t.hands[1];
        right.aim.q=Quat::axis(Y,.9f)*Quat::axis(X,rad(pitch));
        right.trigger=1;c.step();
        auto ray=c.rig.pad.ray.q.forward();
        // The camera uses +Z as up when pointing straight up or down.
        Vec cameraRight=ray.cross(std::abs(pitch)>89?Z:Y).unit();
        check(same(c.rig.flatRight,cameraRight),"laser axis matches gameplay camera");
        right.grip.p=right.grip.p+c.rig.origin.basis().inverse().rotate(cameraRight)*.25f;
        c.step();
        check(c.rig.pad.cutX>.75f && std::abs(c.rig.pad.cutY)<.001f,"horizontal wrist swipe");
    }
}

int main() {
    composedPoses();equipmentTests();recenterTests();recoveryTests();verticalTests();
    if(errors)return 1;
    Tracking t{};
    t.focused=t.valid=true;
    t.eyes[0].pose.p={-.032f,1.61f,-.2f};
    t.eyes[1].pose.p={ .032f,1.61f,-.2f};
    t.hands[1].tracked=t.hands[0].tracked=true;
    t.hands[1].aim.p={.3f,1.43f,-.48f};
    Rig r{};
    Vec base={1,2,3};
    auto step=[&](){r.update(t,base,Z,false,30);};
    step();
    assert(same(r.eyes[1].p-r.eyes[0].p,X*(-.064f*.64f)));
    assert(same((r.eyes[1].p+r.eyes[0].p)*.5f,base+Y*.35f));
    t.hands[1].trigger=1;step();
    auto target=r.pad.ray;
    assert(r.pad.tool==Tool::Laser && same(target.q.forward(),Z));
    auto eye=r.eyes[0];
    for(auto& e:t.eyes){e.pose.p=e.pose.p+Vec{.2f,.1f,-.15f};e.pose.q=Quat::axis(Y,.6f)*Quat::axis(Z,.15f)*Quat::axis(X,.53f);}
    step();
    assert(same(r.eyes[0].p-eye.p,Vec{-.2f,.1f,.15f}*.64f));
    assert(same(target.p,r.pad.ray.p) && same(target.q.forward(),r.pad.ray.q.forward()));
    assert(r.pad.cutX==0 && r.pad.cutY==0);
    t.hands[1].aim.q=Quat::axis(Y,-.2f);step();
    assert(r.pad.cutX>.9f && std::abs(r.pad.cutY)<.001f);
    t.hands[1].tracked=false;step();
    assert(r.pad.tool==Tool::None);
    t.hands[1].tracked=true;step();assert(r.pad.tool==Tool::None);
    t.hands[1].trigger=0;t.hands[1].squeeze=1;step();
    t.hands[1].trigger=.9f;step();assert(r.pad.tool==Tool::Rocket);
    t.hands[1].trigger=0;step();t.hands[0].trigger=1;step();
    assert(r.pad.tool==Tool::Rope && same(r.pad.ray.p,r.aim[0].p));
    t.hands[0].grip.p.x+=.3f;step();assert(r.pad.pull==0);
    t.hands[0].grip.p.z+=.15f;step();assert(r.pad.pull>.7f && r.pad.pull<.9f);
    t.hands[0].grip.p.z+=.1f;step();assert(r.pad.pull==1);
    t.focused=false;step();assert(r.pad.tool==Tool::None && !r.tracked[1]);
    t.focused=true;t.hands[0].trigger=0;step();
    auto center=(r.eyes[0].p+r.eyes[1].p)*.5f;
    t.hands[1].stickX=1;step();
    assert(same(center,(r.eyes[0].p+r.eyes[1].p)*.5f));
    float turn=r.origin.turn;step();assert(turn==r.origin.turn && turn<0);
    for(float l:{-.68f,-.9f,-1.02f}) {
        Fov f{l,.73f,.89f,-.86f};auto p=Projection::from(f);
        assert(std::abs((p.crop.x0*2.f-1.f)*p.tangent-std::tan(l))<1e-5);
        assert(std::abs((p.crop.y1*2.f-1.f)*p.tangent-std::tan(f.up))<1e-5);
        assert(p.crop.x0>=0 && p.crop.y0>=0 && p.crop.x1<=1 && p.crop.y1<=1);
    }
    std::puts("PASS stereo, six axes, scaling, controller aim, gestures, tracking loss, snap turn and asymmetric FOV");
    std::puts("PASS equipment, recenter, space changes, input rearming, vertical movement and laser axes");
}
