#pragma once
#include <citro3d.h>

#include "world.h"

void lightsLoad(void);
void lightsReset(const World* w);
void lightsUpdate(const World* w, const float eye[3], float dt);
void lightsDraw(const C3D_Mtx* view, int uLoc, C3D_Tex* white, const float cam[3], bool mainView);
void lightsAt(const World* w, const float pos[3], float rgb[3]);
void lightsTint(const World* w, const float pos[3]);
