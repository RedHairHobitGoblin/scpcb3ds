#pragma once
#include <stdbool.h>

#include "world.h"

typedef struct {
	float* pos;
	float* yaw;
	float* pitch;
	float* blinkTimer;
	bool* frozen;
	bool holding;
	const float* eye;
} IntroPlayer;

void introStart(World* w, IntroPlayer* p);
const char* introUpdate(World* w, IntroPlayer* p, float dt);
bool introRunning(void);
bool introHover(void);
bool introInteract(World* w);
float introPace(const float pos[3]);
const char* introMusic(void);

void introDebugSkip(World* w, IntroPlayer* p, int part);
