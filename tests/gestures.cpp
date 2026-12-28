#include "gestures.hpp"
#include <cassert>
#include <cstdio>
using namespace vr;

int main() {
    Shortcuts keys;
    Tracking t;
    t.valid=t.focused=t.hands[0].tracked=t.hands[1].tracked=true;
    auto step=[&](uint64_t now, bool y, bool sticks, bool idle=true) {
        t.hands[0].secondary=y;
        t.hands[0].stickClick=t.hands[1].stickClick=sticks;
        return keys.update(t,idle,now);
    };
    // A controller already held when the session opens has no rising edge.
    assert(!step(0,true,false).quit && !step(3000,true,false).quit);
    step(3100,false,false);
    step(3200,true,false);
    assert(!step(4799,true,false).quit);
    assert(step(4800,true,false).quit);
    assert(!step(7000,true,false).quit);
    step(7001,false,false);
    step(8000,false,true);
    assert(!step(8699,false,true).reset);
    assert(step(8700,false,true).reset);
    assert(!step(9800,false,true).reset);
    // Check focus loss, lost poses and both controllers independently.
    for(int mode=0;mode<4;++mode) {
        keys={};
        step(0,false,false);
        step(50,false,true);
        Tracking missing=t;
        if(!mode)missing.focused=false;
        if(mode==1)missing.valid=false;
        if(mode==2)missing.hands[0].tracked=false;
        if(mode==3)missing.hands[1].tracked=false;
        keys.update(missing,true,200);
        assert(!step(500,false,true).reset);
        assert(!step(1900,false,true).reset);
        step(2050,false,false);
        step(2150,false,true);
        assert(step(2850,false,true).reset);
        if(mode==3)continue; // Y is on the left controller only.
        step(3000,false,false);
        step(3100,true,false);
        keys.update(missing,true,3200);
        step(3300,true,false);
        assert(!step(6000,true,false).quit);
        step(6100,false,false);
        step(6200,true,false);
        assert(step(7800,true,false).quit);
    }
    step(8000,false,false);
    step(8100,false,true,false);
    step(8300,false,true);
    assert(!step(9200,false,true).reset);
    step(9300,false,false);
    step(9400,true,true);
    assert(!step(10400,true,true).reset);
    std::puts("PASS hold thresholds, single activation, focus loss, tracking loss, overlapping buttons");
}
