#pragma once
#include <citro3d.h>
#include <stdbool.h>

#include "world.h"

typedef struct {
	float pos[3];
	float yaw, pitch;
	float zoom;
} CamFeed;

void camsLoad(void);
void camsReset(const World* w);
const char* camsUpdate(World* w, const float eye[3], float dt);

bool camsFeed(CamFeed* out);
C3D_RenderTarget* camsTarget(void);
void camsDraw(const World* w, const C3D_Mtx* view, int uLoc, C3D_Tex* white, const float cam[3], bool feed);

const char* camsScreen(void);
bool camsSaveMonitor(void);
bool camsSpotted(void);
void camsBroadcast895(bool on);
