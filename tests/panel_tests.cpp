#include "panel.hpp"
#include <cassert>
#include <iostream>
using namespace vr;

int main() {
    Panel menu;
    for(int k=1;k<=15;k++) menu.entries.push_back({std::to_string(k),L"Nome",L"Linha 1",L"Linha 2",7,k<7?1:k<14?2:3});
    menu.enter(2,true);
    Tracking t{};
    t.valid=t.focused=true;
    t.eyes[0].pose.p={-.032f,1.60f,0};t.eyes[1].pose.p={.032f,1.60f,0};
    auto& l=t.hands[0];auto& r=t.hands[1];
    l.tracked=r.tracked=true;
    l.aim.p={-1.8f,1.f,-.34f};r.aim.p={1.8f,1.f,-.34f};
    uint64_t now=100;
    auto run=[&](){menu.update(t,now+=16,false);};
    auto flick=[&](float value){l.stickY=value;run();run();l.stickY=0;run();};
    auto click=[&](bool& button){button=true;run();run();button=false;run();};
    auto point=[&](Hand& h,int index){
        Vec delta=menu.plane.point({Panel::u(260),Panel::v(Panel::rowY(index)),0})-h.aim.p;
        h.aim.q=Quat::axis(Y,heading(delta))*Quat::axis(X,std::atan2(delta.y,std::hypot(delta.x,delta.z)));
    };
    r.primary=true;run();run();
    assert(!menu.target && menu.page==Page::Home);
    r.primary=false;run();flick(-1);
    assert(menu.selected==1);
    click(r.primary);
    assert(menu.page==Page::Campaign);
    Vec anchored=menu.plane.p;
    t.eyes[0].pose.p.x+=.24f;t.eyes[1].pose.p.x+=.24f;run();
    assert((anchored-menu.plane.p).length()<.0001f);
    point(r,4);run();
    assert(menu.selected==4 && menu.pointer[1].hit==4);
    r.trigger=1;t.focused=false;run();t.focused=true;run();
    assert(!menu.target);
    r.trigger=0;run();r.trigger=1;run();
    assert(menu.target==5 && !menu.story);
    menu.enter(5,false);run();
    assert(!menu.open() && !menu.target);
    r.trigger=0;run();
    click(l.secondary);assert(menu.page==Page::Pause);
    click(r.secondary);assert(!menu.open());
    l.secondary=true;run();now+=1700;l.secondary=false;run();
    assert(!menu.open());
    click(l.secondary);assert(menu.open());
    r.aim.q={};run();point(l,4);run();
    assert(menu.selected==4);
    l.trigger=1;run();l.trigger=0;run();
    assert(menu.page==Page::Retro);
    point(l,6);run();l.trigger=1;run();
    assert(menu.target==13);
    menu.enter(1,true);l.trigger=0;l.aim.q={};run();
    flick(1);click(r.primary);
    assert(menu.page==Page::Confirm);
    click(r.secondary);assert(menu.page==Page::Home && !menu.quit);
    menu.enter(1,true);run();click(r.primary);
    assert(menu.target==14 && menu.story);
    menu.enter(14,false);run();click(l.secondary);
    assert(menu.page==Page::Pause);
    l.secondary=true;run();l.tracked=false;run();l.secondary=false;l.tracked=true;run();
    assert(menu.open());
    click(l.secondary);
    assert(!menu.open());
    std::cout<<"Panel input OK\n";
}
