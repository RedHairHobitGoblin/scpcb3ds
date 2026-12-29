#pragma once
#include <citro3d.h>
#include <stdbool.h>
#include <stdio.h>

#include "world.h"

#define DECAL_CORROSION 0
#define DECAL_CORROSION_SMALL 1
#define DECAL_BLOOD_POOL 3
#define DECAL_PAPER 7
#define DECAL_BULLET 13
#define DECAL_DRIP 15
#define DECAL_427 20

enum { PART_SMOKE, PART_FLASH, PART_DUST, PART_HG, PART_SUN, PART_BLOOD, PART_SMOKE2, PART_SPARK, PART_DOT, PART_ELECTRIC, PART_COUNT };

typedef enum { FX_ALPHA, FX_SMOKE, FX_ADD, FX_MULTIPLY } FxBlend;

typedef struct {
	bool active;
	uint8_t id, blend;
	float pos[3];
	float pitch, yaw;
	float size, sizeChange, maxSize;
	float alpha, alphaChange;
	float timer, life;
	uint8_t rgb[3];
} Decal;

typedef struct {
	bool active;
	uint8_t image;
	float pos[3], dir[3];
	float speed, yspeed, gravity;
	float size, sizeChange, alpha, alphaChange;
	float life, spin;
	uint8_t rgb[3];
} Particle;

void fxLoad(void);
void fxBeginFrame(void);
void fxReset(const World* w);
void fxSave(FILE* f);
bool fxRestore(FILE* f);

Decal* fxDecal(int id, const float pos[3], float pitch, float yaw, float size);
Decal* fxFloorDecal(const World* w, int id, const float pos[3], float size);
Decal* fxBloodDrip(const World* w, const float feet[3], float size);
void fxDecalsClearNear(const float pos[3], float range, int id);

Particle* fxParticle(const float pos[3], int image, float size, float gravity, float life);
void fxAim(Particle* p, float pitch, float yaw);
void fxSparks(const float pos[3]);
enum { GAS_CELL, GAS_TESTROOM, GAS_TUNNEL, GAS_CRASH, GAS_035 };
void fxGas(const float pos[3], int kind);
void fxGasSet(const float pos[3], int kind, bool on);
void fxMuzzleFlash(const float pos[3]);
void fxBurst(const float pos[3], int image, int count, float size, float speed, float life);

void fxUpdate(World* w, const float player[3], float dt);
void fxDraw(World* w, const C3D_Mtx* view, int uLoc, const float cam[3], float yaw, float pitch, float viewDist, bool mainView);

C3D_Tex* fxTexture(const char* key);
void fxSky(const float eye[3], float yaw, const C3D_Mtx* view, int uLoc);

void fxQuad(C3D_Tex* tex, FxBlend blend, const float c[4][3], const float uv[4], const uint8_t rgb[3], float alpha);
void fxSprite(C3D_Tex* tex, FxBlend blend, const float pos[3], float half, float spin, const uint8_t rgb[3], float alpha);
void fxPlane(C3D_Tex* tex, FxBlend blend, const float pos[3], float pitch, float yaw, float hw, float hh, const uint8_t rgb[3], float alpha);
void fxPlaneFrame(C3D_Tex* tex, FxBlend blend, const float pos[3], float yaw, float hw, float hh, int frame, int frames);
void fxFlush(const C3D_Mtx* view, int uLoc, bool depthTest);
