#pragma once
#include "controls.hpp"

namespace vr {
constexpr float nearPlane=.025f;
void drawTools(const Rig& rig, int eye, float farPlane);
}
