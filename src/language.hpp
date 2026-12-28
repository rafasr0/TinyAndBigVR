#pragma once
#include <cstdlib>
#include <string_view>

namespace vr {
// Keep both versions of each label together. The original game dialogue
// uses its own language files and is independent of the VR interface.
struct Language {
    bool ptBR=false;
    static Language from(const char* code) {
        return {code && std::string_view(code)=="pt-BR"};
    }
    static Language current() {return from(std::getenv("TINYVR_LANGUAGE"));}
    const char* code() const {return ptBR?"pt-BR":"en";}
    bool operator==(const Language&) const=default;
    template<class Char>
    constexpr const Char* operator()(const Char* english,const Char* portuguese) const {
        return ptBR?portuguese:english;
    }
};
}
