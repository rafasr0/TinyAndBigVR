#pragma once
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
