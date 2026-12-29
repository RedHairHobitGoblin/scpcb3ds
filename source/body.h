#pragma once
#include <stdbool.h>

#include "world.h"

enum { DISEASE_COLD, DISEASE_POX, DISEASE_LUNGS, DISEASE_APPENDICITIS, DISEASE_ASTHMA, DISEASE_CARDIAC, DISEASES };
enum { STEP_NORMAL, STEP_POCKET, STEP_FOREST, STEP_CONCRETE };

typedef struct {
	float sanity;
	bool keepSanity;
	float blurTimer, blur;
	float heartVolume, heartRate, heartTimer;
	float shake, shakeTimer;
	float zoom;
	float eyeIrritation, eyeStuck;
	bool inSmoke;
	float disease[DISEASES];
	float vomitTimer, retch;
	bool vomiting;
	float savedInjuries, savedBloodloss;
	bool superman;
	float supermanTimer;
	float deathTimer;
	float explosionTimer;
	char deathMessage[400];
	float lightFlash;
	float deafTimer;
	float forceMove, forceAngle;
	bool unableToMove, zombie;
	float fallTimer;
	bool invertLook;
	float lights, dim;
	float eyeUp, eyeRoll;
	bool noControl;
	int stepKind;
	int breathChan, coughChan, vomitChan, locketChan[2];
	float deadTime, deadDrop, deadY;
	int deadAnim;
} Body;

extern Body g_body;

void bodyReset(void);
void bodyDeathMessage(const char* msg);
const char* bodyUpdate(World* w, bool sprinting, float dt);
void bodyFootstep(World* w, bool running);
void bodyDied(void);
void bodyFall(void);
void bodyDeadCamera(World* w, float dt);
void bodyCough(void);
void bodyDamageSound(int first, int last);
bool bodyShoot(World* w, const float from[3], float hitChance, bool marks);

bool bodyCanUse(bool withHazmat, bool withGasMask, bool withEyewear);

typedef struct {
	float roll, up, pitch, yaw, zoom;
} BodyView;
void bodyView(BodyView* v);
