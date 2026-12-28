#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <GL/wglext.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <wrl/client.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include "space.hpp"

namespace vr {
using Microsoft::WRL::ComPtr;
inline void note(const char* fmt,...) {
    if (FILE* f=std::fopen("TinyVR.log","a")) {
        va_list ap; va_start(ap,fmt); std::vfprintf(f,fmt,ap);va_end(ap);
        std::fputc('\n',f);
        std::fclose(f);
    }
}
inline float config(const char* key,float fallback,float lo,float hi) {
    const char* v=std::getenv(key);
    if(!v || !*v) return fallback;
    char* end=nullptr; float value=std::strtof(v,&end);
    return end && !*end && std::isfinite(value)?std::clamp(value,lo,hi):fallback;
}
inline void check(XrResult r,const char* op) {
    if (XR_FAILED(r)) throw std::runtime_error(std::string(op)+" OpenXR "+std::to_string(int(r)));
}
inline void dx(HRESULT r,const char* op) {
    if (FAILED(r)) throw std::runtime_error(std::string(op)+" D3D "+std::to_string(unsigned(r)));
}
template<class T> T glproc(const char* name) {
    auto addr=wglGetProcAddress(name);
    auto value=reinterpret_cast<uintptr_t>(addr);
    if(value<=3 || value==~uintptr_t(0)) throw std::runtime_error(std::string("OpenGL indisponivel: ")+name);
    return reinterpret_cast<T>(addr);
}
inline Vec vec(XrVector3f p) {return {p.x,p.y,p.z};}
inline Pose pose(XrPosef p) {return {vec(p.position),{p.orientation.x,p.orientation.y,p.orientation.z,p.orientation.w}};}
constexpr XrPosef identity{{0,0,0,1},{0,0,0}};
}
