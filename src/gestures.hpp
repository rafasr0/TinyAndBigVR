#pragma once
#include "space.hpp"
#include <cstdint>

namespace vr {
// A held button cannot become a new press after focus or tracking returns.
// Time spent in a loading screen / compositor pause never arms a shortcut.
class LongPress {
    enum class State { blocked, ready, down };
    State state=State::blocked;
    uint64_t since=0;
public:
    bool poll(uint64_t now, uint64_t duration, bool available, bool held, bool released) {
        if(!available)state=State::blocked;
        else if(released)state=State::ready;
        else if(!held) {
            if(state==State::down)state=State::ready;
        } else if(state==State::ready) {
            state=State::down;
            since=now;
        } else if(state==State::down && now-since>=duration) {
            state=State::blocked;
            return true;
        }
        return false;
    }
};

struct Shortcuts {
    struct Event { bool reset, quit; };
    LongPress checkpoint,exit;
    Event update(const Tracking& t, bool idle, uint64_t now) {
        const auto &l=t.hands[0], &r=t.hands[1];
        bool active=t.valid && t.focused && l.tracked;
        bool stop=exit.poll(now,1600,active,l.secondary,!l.secondary);
        bool reset=checkpoint.poll(now,700,active && r.tracked && idle && !l.secondary,
                                   l.stickClick && r.stickClick,!l.stickClick && !r.stickClick);
        return {reset,stop};
    }
};
}
