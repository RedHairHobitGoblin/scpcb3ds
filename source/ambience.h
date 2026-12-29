#pragma once
#include <stdbool.h>

#include "world.h"

void ambienceLoad(void);
void ambienceReset(const World* w);
void ambienceUpdate(const World* w, const float pos[3], const float eye[3], float dt);
