#pragma once
#include "space.hpp"
#include <cstdint>
#include <string>
#include <vector>
#include <stdexcept>

namespace vr {
enum class Page { Game, Home, Pause, Campaign, Retro, Films, Help, Tools, Settings, Confirm };
enum class Choice { Stage, New, Resume, Checkpoint, Restart, Campaign, Retro, Films,
                    Controls, Tools, Settings, Home, Turn, Scale, Height, Story, Defaults,
                    Close, Confirm, Back, Skip, Replay, Radio, NextSong };
struct Entry {
    std::string key;
    std::wstring title, line1, line2;
    int tools=0,group=0;
};
struct Row {
    std::wstring label;
    Choice choice;
    int target=0;
};
struct Edge {
    bool armed=false;
    bool press(bool available,bool down,bool neutral) {
        if(!available)armed=false;
        else if(neutral)armed=true;
        else if(armed && down){armed=false;return true;}
        return false;
    }
};
struct Tap {
    bool ready=false,started=false;
    uint64_t since=0;
    bool poll(bool available,bool down,uint64_t now) {
        if(!available) {ready=started=false;return false;}
        if(!down) {
            bool result=started && now-since<800;
            ready=true;started=false;
            return result;
        }
        if(ready){started=true;ready=false;since=now;}
        return false;
    }
};

inline Pose horizon(const Tracking& t,float distance,float drop) {
    Vec f=t.forward();f.y=0;
    if(f.length()<.25f)f=Y.cross(t.eyes[0].pose.q.right()+t.eyes[1].pose.q.right());
    auto q=Quat::axis(Y,heading(f));
    return {t.center()+q.forward()*distance-Y*drop,q};
}

struct Panel {
    struct Cursor {
        float x=0,y=0;
        int hit=-1;
        bool visible=false;
        Vec point{};
    };
    std::vector<Entry> entries;
    std::vector<Row> rows;
    Page page=Page::Game,parent=Page::Home;
    Choice setting=Choice::Defaults;
    int active=0,target=0,selected=0,hand=1,last=0;
    bool story=false,quit=false,checkpoint=false,hasGame=false;
    bool pendingAnchor=true,changed=false,radio=false,nextSong=false;
    int buzz=-1;
    float snap=30,scale=.64f,height=.35f;
    Cursor pointer[2];
    Pose plane{};
    Tap toggle;
    Edge upDown,confirm,back,click[2],center;
    bool stick=false;
    float parked[2][2]{};
    static constexpr float distance=2.f,drop=.10f;
    static constexpr float u(float x) {return (x-600)/500.f;}
    static constexpr float v(float y) {return (400-y)/500.f;}
    static constexpr float rowY(int i) {return 191.f+i*72.f;}
    static constexpr float rowLeft=52,rowRight=641;
    bool open() const {return page!=Page::Game;}
    bool valid(int number) const {return number>0 && number<=int(entries.size());}
    const Entry& entry(int number) const {return entries.at(number-1);}
    int first(int group) const {
        for(int i=1;i<=int(entries.size());i++)if(entry(i).group==group)return i;
        throw std::logic_error("Catalogo de fases incompleto");
    }
    void enter(int index,bool title) {
        active=index;target=0;checkpoint=radio=nextSong=false;
        page=title?Page::Home:Page::Game;parent=Page::Home;
        hasGame=!title;selected=0;pendingAnchor=true;
        toggle={};clearInput();
        rows.clear();
    }
    void clearInput() {
        upDown=confirm=back=center=click[0]=click[1]=Edge{};
        stick=false;pointer[0]=pointer[1]=Cursor{};
    }
    void show(Page value,int focus=0) {
        if(value==Page::Game || value==Page::Home || value==Page::Pause)parent=value;
        if(!open() && value!=Page::Game)pendingAnchor=true;
        page=value;selected=focus;
        rows.clear();clearInput();
    }
    void returnToParent() {
        if(page==Page::Home){if(hasGame)show(Page::Pause);}
        else if(page==Page::Pause)show(Page::Game);
        else if(page==Page::Tools)show(Page::Help);
        else show(parent);
    }
    static std::wstring decimal(float val) {
        int n=int(std::lround(val*100));
        return std::to_wstring(n/100)+L","+(n%100<10?L"0":L"")+std::to_wstring(n%100);
    }
    void fill() {
        rows.clear();
        auto add=[&](std::wstring text,Choice code,int number=0){rows.push_back({std::move(text),code,number});};
        auto group=[&](int type){
            for(int i=1;i<=int(entries.size());i++)if(entry(i).group==type)add(entry(i).title,Choice::Stage,i);
        };
        switch(page) {
        case Page::Game:return;
        case Page::Home:
            if(hasGame)add(L"Voltar ao jogo",Choice::Resume);
            else if(valid(last) && entry(last).group!=3)add(L"Repetir última fase",Choice::Replay,last);
            add(L"Nova campanha",Choice::New,first(3));
            add(L"Fases",Choice::Campaign);
            add(L"Desafios retrô",Choice::Retro);
            add(L"Cenas",Choice::Films);
            add(L"Controles",Choice::Controls);
            add(L"Ajustes",Choice::Settings);
            add(L"Sair",Choice::Close);
            break;
        case Page::Pause:
            add(L"Voltar ao jogo",Choice::Resume);
            if(entry(active).group==3)add(L"Pular cena",Choice::Skip);
            else add(L"Último checkpoint",Choice::Checkpoint);
            add(entry(active).group==3?L"Rever cena":L"Reiniciar fase",Choice::Restart,active);
            add(L"Fases",Choice::Campaign);
            add(L"Desafios retrô",Choice::Retro);
            add(L"Controles",Choice::Controls);
            add(L"Ajustes",Choice::Settings);
            add(L"Menu inicial",Choice::Home);
            break;
        case Page::Campaign:group(1);break;
        case Page::Retro:group(2);break;
        case Page::Films:group(3);break;
        case Page::Help:add(L"Ferramentas",Choice::Tools);break;
        case Page::Tools:break;
        case Page::Settings:
            add(L"Giro   "+std::to_wstring(int(snap))+L"°",Choice::Turn);
            add(L"Escala   "+decimal(scale),Choice::Scale);
            add(L"Altura   "+decimal(height),Choice::Height);
            add(story?L"Aberturas   Sim":L"Aberturas   Não",Choice::Story);
            add(L"Restaurar padrões",Choice::Defaults);
            if(hasGame && entry(active).group!=3){
                add(L"Rádio   Ligar / desligar",Choice::Radio);
                add(L"Próxima música",Choice::NextSong);
            }
            break;
        case Page::Confirm:
            add(L"Cancelar",Choice::Back);add(L"Sair do jogo",Choice::Confirm);break;
        }
        if(page!=Page::Home && page!=Page::Pause && page!=Page::Confirm)add(L"Voltar",Choice::Back);
        selected=std::clamp(selected,0,int(rows.size())-1);
    }
    static float next(float value,std::initializer_list<float> list) {
        for(float v:list)if(v>value+.001f)return v;
        return *list.begin();
    }
    void choose(const Row& row) {
        switch(row.choice){
        case Choice::New:story=true;target=row.target;return;
        case Choice::Stage:case Choice::Replay:case Choice::Restart:target=row.target;return;
        case Choice::Skip:target=active==first(3)?first(1):-1;return;
        case Choice::Resume:show(Page::Game);return;
        case Choice::Checkpoint:checkpoint=true;show(Page::Game);return;
        case Choice::Campaign:show(Page::Campaign);return;
        case Choice::Retro:show(Page::Retro);return;
        case Choice::Films:show(Page::Films);return;
        case Choice::Controls:show(Page::Help);return;
        case Choice::Tools:show(Page::Tools);return;
        case Choice::Settings:show(Page::Settings);return;
        case Choice::Home:show(Page::Home);return;
        case Choice::Close:show(Page::Confirm);return;
        case Choice::Confirm:quit=true;return;
        case Choice::Back:returnToParent();return;
        case Choice::Turn:snap=next(snap,{15,30,45,60,90});break;
        case Choice::Scale:scale=next(scale,{.45f,.55f,.64f,.75f,.85f,1.f});break;
        case Choice::Height:height=next(height,{.20f,.25f,.30f,.35f,.40f,.45f,.50f});break;
        case Choice::Story:story=!story;break;
        case Choice::Defaults:snap=30;scale=.64f;height=.35f;story=false;break;
        case Choice::Radio:radio=true;show(Page::Game);return;
        case Choice::NextSong:nextSong=true;show(Page::Game);return;
        }
        setting=row.choice;changed=true;rows.clear();
    }
    Cursor cast(Pose ray) const {
        Vec n=plane.q.forward(),d=ray.q.forward();
        float cosine=n.dot(d);
        if(cosine<=.02f)return {};
        float depth=(plane.p-ray.p).dot(n)/cosine;
        if(depth<.02f || depth>8.f)return {};
        Vec p=ray.p+d*depth;
        Vec local=plane.q.inverse().rotate(p-plane.p);
        Cursor hit{600+500*local.x,400-500*local.y,-1,true,p};
        if(hit.x>=rowLeft && hit.x<=rowRight){
            for(int i=0;i<int(rows.size());i++)if(std::abs(hit.y-rowY(i))<=32)hit.hit=i;
        }
        return hit;
    }
    void lost() {clearInput();toggle={};}
    void update(const Tracking& t,uint64_t now,bool recenter) {
        buzz=-1;checkpoint=changed=radio=nextSong=false;
        if(recenter)pendingAnchor=true;
        if(!t.valid || !t.focused){lost();return;}
        auto& l=t.hands[0];auto& r=t.hands[1];
        if(toggle.poll(l.tracked,l.secondary,now)) {
            if(open() && hasGame)show(Page::Game);
            else if(!open())show(Page::Pause);
            else show(Page::Home);
        }
        if(!open())return;
        if(rows.empty())fill();
        if(center.press(l.tracked,l.primary,!l.primary))pendingAnchor=true;
        if(pendingAnchor){plane=horizon(t,distance,drop);pendingAnchor=false;stick=false;}
        int hovered=-1,clicked=-1;
        for(int i=0;i<2;i++) {
            auto& h=t.hands[i];
            auto& p=pointer[i];
            p=h.tracked?cast(h.aim):Cursor{};
            if(p.hit>=0) {
                if(hovered<0 || i==hand)hovered=i;
                if(stick && std::hypot(parked[i][0]-p.x,parked[i][1]-p.y)>48)stick=false;
            }
            if(click[i].press(h.tracked,h.trigger>.65f,h.trigger<.28f) && p.hit>=0)clicked=i;
        }
        if(upDown.press(l.tracked,std::abs(l.stickY)>.65f,std::abs(l.stickY)<.32f)){
            const int n=int(rows.size());
            selected=(selected+n+(l.stickY>0?-1:1))%n;
            stick=true;buzz=0;
            for(int i=0;i<2;i++){parked[i][0]=pointer[i].x;parked[i][1]=pointer[i].y;}
        }
        if(hovered>=0 && !stick){hand=hovered;selected=pointer[hand].hit;}
        if(clicked>=0){hand=clicked;selected=pointer[hand].hit;stick=false;}
        bool accept=confirm.press(r.tracked,r.primary,!r.primary);
        if(back.press(r.tracked,r.secondary,!r.secondary)){returnToParent();buzz=1;}
        else if(clicked>=0 || accept){buzz=clicked<0?1:clicked;choose(rows.at(selected));}
        if(open() && rows.empty())fill();
    }
};
}
