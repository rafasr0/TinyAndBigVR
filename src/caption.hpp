#pragma once
#include "language.hpp"
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vr {
// One speech event, delivered by Scape's scheduler. Only advance its
// reading clock on visible gameplay frames, once per stereo pair.
struct Caption {
    std::wstring speaker,words;
    uint64_t remaining=0,previous=0;
    bool active=false,manual=false,dirty=false,anchored=false;
    bool film=false,ticking=false;
    bool prompt() const {return active && manual && film;}

    void say(std::wstring name,std::wstring text,uint64_t duration,bool wait) {
        speaker=std::move(name);words=std::move(text);remaining=duration;
        active=!words.empty();dirty=true;manual=wait;
        ticking=false;anchored=false;film=false;
    }
    void frame(uint64_t now,bool visible,bool cinema) {
        if(!active)return;
        if(film && !cinema) {active=false;return;}
        if(film!=cinema){dirty=true;anchored=false;film=cinema;}
        if(ticking && visible && !prompt()){
            auto elapsed=now-previous;
            if(elapsed>=remaining){remaining=0;active=false;return;}
            remaining-=elapsed;
        }
        previous=now;
        ticking=visible;
    }
    // Resolve input tags at paint time so a paused caption can change
    // its button prompts without re-running the game's dialogue event.
    static std::wstring controls(std::wstring words,Language tr) {
        struct Binding {std::wstring_view tag,value;};
        const Binding buttons[]={
            {L"<jump>",L"A"}, {L"<move>",tr(L"left stick",L"analógico esquerdo")},
            {L"<use_laser>",tr(L"right trigger",L"gatilho direito")},
            {L"<use_rope>",tr(L"left trigger",L"gatilho esquerdo")},
            {L"<use_rocket>",L"B"}, {L"<restart>",tr(L"both sticks",L"os dois analógicos")},
            {L"<radio_skip>",tr(L"Y > Settings > Next track",L"Y > Ajustes > Próxima música")},
            {L"<radio_play_stop>",tr(L"Y > Settings > Radio",L"Y > Ajustes > Rádio")},
            {L"<inventory>",L"Y"}
        };
        for(auto [tag,value]:buttons) {
            size_t pos=0;
            while((pos=words.find(tag,pos))!=words.npos) {
                words.replace(pos,tag.size(),value);
                pos+=value.size();
            }
        }
        return words;
    }
    static std::vector<std::wstring> wrap(std::wstring_view s,size_t limit) {
        std::vector<std::wstring> lines;
        while(!s.empty()) {
            size_t n=s.size();
            if(n>limit) {
                n=s.rfind(L' ',limit);
                if(n==s.npos)n=s.find(L' ');
                if(n==s.npos)n=s.size();
            }
            if(n)lines.emplace_back(s.substr(0,n));
            s.remove_prefix(n);
            while(!s.empty() && s.front()==L' ')s.remove_prefix(1);
        }
        return lines;
    }
};
}
