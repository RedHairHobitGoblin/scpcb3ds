#pragma once
#include <stdbool.h>

typedef struct {
	float pos[3], vel[3];
	float yaw, pitch;
	bool noclip, crouch;
	float crouchState;
	float blinkTimer, blinkFreq;
	float blinkEffect, blinkEffectTime;
	float stamina;
	float speed;
	float shake;
	float injuries, bloodloss;
	float noise;
	bool dead;
	float dark;
	float fade;
	bool frozen;
} Player;

extern Player g_player;

float playerEyeHeight(void);
