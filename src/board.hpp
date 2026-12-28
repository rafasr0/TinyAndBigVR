#pragma once
#include "common.hpp"
#include "panel.hpp"

namespace vr {
// The UI, screen and hint have fixed poses in OpenXR tracking space.
// Textures belong to the game's graphics context and survive stage swaps.
class Board {
    GLuint menu=0,movie=0,hint=0;
    int movieW=0,movieH=0,priorRow=-1,priorLevel=-1,priorMask=-1;
    Page priorPage=Page::Game;
    Pose screen{},caption{};
    int message=0,priorMessage=-1;
    uint64_t hiddenAt=0;
    bool loading=false;
    void paintMenu(const Panel& panel);
    void paintHint(const Entry& entry,int mask);
public:
    void anchorScreen(const Tracking& t){screen=horizon(t,2.7f,.07f);}
    void showHint(const Tracking& t,int type,uint64_t until) {
        message=type;hiddenAt=until;caption=horizon(t,2.f,.82f);
    }
    void clear(){hiddenAt=0;priorPage=Page::Game;priorMask=-1;}
    void captureFilm();
    void draw(const Panel& panel,const Tracking& t,int eye,bool cinema,int available,uint64_t now);
    void release();
};
}
