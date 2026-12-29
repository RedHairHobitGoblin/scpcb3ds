// SCP: Containment Breach 3DS port. Based on SCP - Containment Breach (CC BY-SA 3.0).

#include "lights.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "body.h"
#include "fx.h"
#include "hud.h"

#define MAX_LIGHT_DEFS 640
#define MAX_LIGHTS 2048
#define MAX_NEAR 48
#define NEAR 10.0f

typedef struct {
	char room[24];
	float pos[3], range;
	uint8_t rgb[3];
	bool cone;
} LightDef;

typedef struct {
	float pos[3];
	uint16_t def;
	uint8_t flicker, seen;
	float size, spark, spin;
} Light;

static LightDef s_defs[MAX_LIGHT_DEFS];
static Light s_lights[MAX_LIGHTS];
static int s_ndefs, s_nlights, s_near[MAX_NEAR], s_nnear, s_turn;
static float s_timer;
static Room s_cone;

static float frand(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }

void lightsLoad(void)
{
	FILE* f = fopen("romfs:/ents.txt", "r");
	if (!f) return;
	char line[256], cones[16][24];
	int ncones = 0;
	while (fgets(line, sizeof(line), f)) {
		int r, g, b, decals, cone;
		if (line[0] == 'L' && s_ndefs < MAX_LIGHT_DEFS) {
			LightDef* d = &s_defs[s_ndefs];
			if (sscanf(line, "L\t%23s\t%f\t%f\t%f\t%f\t%d\t%d\t%d", d->room, &d->pos[0], &d->pos[1], &d->pos[2], &d->range, &r, &g, &b) != 8) continue;
			d->rgb[0] = r;
			d->rgb[1] = g;
			d->rgb[2] = b;
			s_ndefs++;
		} else if (line[0] == 'K' && ncones < 16) {
			if (sscanf(line, "K\t%23s\t%d\t%d", cones[ncones], &decals, &cone) == 3 && cone) ncones++;
		}
	}
	fclose(f);
	for (int i = 0; i < s_ndefs; i++)
		for (int k = 0; k < ncones; k++)
			if (!strcmp(s_defs[i].room, cones[k])) s_defs[i].cone = true;
	roomLoad(&s_cone, "romfs:/models/lightcone.scr");
}

void lightsReset(const World* w)
{
	s_nlights = s_nnear = 0;
	s_timer = 0;
	for (int r = 0; r < w->map.nrooms; r++)
		for (int i = 0; i < s_ndefs && s_nlights < MAX_LIGHTS; i++) {
			if (strcmp(s_defs[i].room, w->tpl[w->map.rooms[r].tpl].info.name)) continue;
			Light* l = &s_lights[s_nlights++];
			*l = (Light){ .def = i, .flicker = 1 + rand() % 10, .size = 0.4f, .spin = rand() % 360 };
			worldRoomToWorld(w, r, s_defs[i].pos, l->pos);
		}
}

static float dist3(const float a[3], const float b[3])
{
	float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return sqrtf(x * x + y * y + z * z);
}

void lightsUpdate(const World* w, const float eye[3], float dt)
{
	for (int i = 0; i < s_nnear; i++)
		if (s_lights[s_near[i]].spark > 0) s_lights[s_near[i]].spark -= dt * 70;
	s_timer -= dt * 70;
	if (s_timer <= 0) {
		s_timer = 8;
		s_nnear = 0;
		bool steady = !strcmp(worldRoomAt(w, eye), "173");
		for (int i = 0; i < s_nlights && s_nnear < MAX_NEAR; i++) {
			Light* l = &s_lights[i];
			if (fabsf(l->pos[1] - eye[1]) > NEAR || fabsf(l->pos[0] - eye[0]) > NEAR || fabsf(l->pos[2] - eye[2]) > NEAR) {
				l->seen = false;
				continue;
			}
			s_near[s_nnear++] = i;
			float spread = steady || l->flicker < 5 ? 0.02f : l->flicker < 10 ? 0.05f : 0.1f;
			l->size = frand(0.4f - spread, 0.4f + spread);
			if (s_defs[l->def].cone && l->flicker > 4 && g_body.lights > 0.5f && rand() % 400 == 0) {
				char snd[24];
				snprintf(snd, sizeof(snd), "room/intro/light%d", 1 + rand() % 3);
				sfxPlay3D(snd, l->pos, 10, 1);
				fxSparks(l->pos);
				l->spark = 10;
			}
		}
	}
	for (int k = 0; k < 3 && s_nnear; k++) {
		Light* l = &s_lights[s_near[s_turn++ % s_nnear]];
		float d = dist3(l->pos, eye);
		float to[3];
		for (int i = 0; i < 3; i++) to[i] = l->pos[i] + (eye[i] - l->pos[i]) * fminf(0.5f, 0.08f / fmaxf(d, 0.08f));
		l->seen = d < 8.5f && worldLineOfSight(w, eye, to);
	}
}

void lightsDraw(const C3D_Mtx* view, int uLoc, C3D_Tex* white, const float cam[3], bool mainView)
{
	if (!g_settings.lights || g_body.lights <= 0.5f) return;
	static const uint8_t plain[3] = { 255, 255, 255 };
	C3D_Tex* bulb = fxTexture("light");
	for (int i = 0; i < s_nnear; i++) {
		const Light* l = &s_lights[s_near[i]];
		fxSprite(bulb, FX_ADD, l->pos, 0.13f, 0, plain, 1);
		if (l->spark > 0) {
			float at[3] = { l->pos[0], l->pos[1] + 0.05f, l->pos[2] };
			fxPlane(fxTexture("p8"), FX_ADD, at, -90, 0, 1, 1, plain, 1);
		}
	}
	fxFlush(view, uLoc, true);
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ONE);
	C3D_CullFace(GPU_CULL_NONE);
	for (int i = 0; i < s_nnear; i++) {
		const Light* l = &s_lights[s_near[i]];
		const LightDef* d = &s_defs[l->def];
		if (!d->cone) continue;
		float rgb[3];
		for (int k = 0; k < 3; k++) rgb[k] = d->rgb[k] / 255.0f * 0.15f;
		roomSetTint(rgb);
		worldDrawModelEx(&s_cone, l->pos[0], l->pos[1], l->pos[2], 0, 0, 0.5f + fmaxf((l->size - 0.4f) * 2.5f, 0), view, uLoc, white);
	}
	roomSetTint(NULL);
	C3D_CullFace(GPU_CULL_FRONT_CCW);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
	if (!mainView) return;
	C3D_Tex* glow = fxTexture("glow");
	for (int i = 0; i < s_nnear; i++) {
		const Light* l = &s_lights[s_near[i]];
		float alpha = 1 - (dist3(cam, l->pos) + 0.5f) / 7.5f;
		if (l->seen && alpha > 0) fxSprite(glow, FX_ADD, l->pos, l->size, l->spin, s_defs[l->def].rgb, alpha);
	}
	fxFlush(view, uLoc, false);
}

void lightsAt(const World* w, const float pos[3], float rgb[3])
{
	rgb[0] = rgb[1] = rgb[2] = w->fogNear > 0 ? 0.8f : 0.4f;
	for (int i = 0; i < s_nnear && g_body.lights > 0.5f; i++) {
		const Light* l = &s_lights[s_near[i]];
		const LightDef* d = &s_defs[l->def];
		float dist = dist3(l->pos, pos);
		if (dist > 6) continue;
		float power = fminf(1, d->range / fmaxf(dist, 0.3f)) / 255;
		for (int k = 0; k < 3; k++) rgb[k] += d->rgb[k] * power;
	}
	for (int k = 0; k < 3; k++) rgb[k] = fminf(rgb[k], 1);
}

void lightsTint(const World* w, const float pos[3])
{
	float rgb[3];
	lightsAt(w, pos, rgb);
	roomSetTint(rgb);
}
