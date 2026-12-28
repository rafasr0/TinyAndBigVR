#include "controls.hpp"
#include <cassert>
#include <cstdio>

using namespace vr;
static bool same(Vec a,Vec b){ return (a-b).length()<.0001f; }
int main() {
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
}
