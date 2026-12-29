// SCP: Containment Breach 3DS port. Based on SCP - Containment Breach (CC BY-SA 3.0).

#include "cams.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "body.h"
#include "events.h"
#include "fx.h"
#include "hud.h"
#include "player.h"
#include "wear.h"

#define DEG2RAD ((float)M_PI / 180.0f)
#define FRAMES(dt) ((dt) * 70.0f)
#define MAX_CAM_DEFS 40
#define MAX_CAMS 64
#define MAX_SCREENS 32
#define FEED_SIZE 128
#define MONITOR_W 0.2606f
#define MONITOR_H 0.176f

typedef struct {
	char room[16];
	float pos[3], angle, turn, pitch;
	int follow, coffin, screen;
	float scr[3], scrYaw;
	int saving, monitorHidden;
} CamDef;

typedef struct {
	const CamDef* def;
	int room;
	float pos[3], scr[3];
	float yaw, pitch, turned, timer;
	float scare;
	bool back, near, inSight;
	int coffin, chan;
	const char* overlay;
} Cam;

typedef struct {
	char room[16];
	float pos[3];
	char key[16];
} ScreenDef;

static CamDef s_defs[MAX_CAM_DEFS];
static int s_ndefs;
static ScreenDef s_screenDefs[MAX_SCREENS];
static int s_nscreenDefs;
static Cam s_cams[MAX_CAMS];
static int s_ncams;
static Room s_base, s_head, s_monitor;
static C3D_Tex s_feedTex;
static C3D_RenderTarget* s_feedTarget;
static bool s_feedReady;
static int s_feedCam = -1;
static const char* s_lookedScreen;
static bool s_saveMonitor, s_spotted, s_broadcast895;

void camsLoad(void)
{
	roomLoad(&s_base, "romfs:/models/cambase.scr");
	roomLoad(&s_head, "romfs:/models/camhead.scr");
	roomLoad(&s_monitor, "romfs:/models/monitor.scr");
	if (C3D_TexInitVRAM(&s_feedTex, FEED_SIZE, FEED_SIZE, GPU_RGB565)) {
		C3D_TexSetFilter(&s_feedTex, GPU_LINEAR, GPU_LINEAR);
		s_feedTarget = C3D_RenderTargetCreateFromTex(&s_feedTex, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH16);
	}
	FILE* f = fopen("romfs:/ents.txt", "r");
	if (!f) return;
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		if (line[0] == 'C' && s_ndefs < MAX_CAM_DEFS) {
			CamDef* d = &s_defs[s_ndefs];
			if (sscanf(line, "C\t%15s\t%f\t%f\t%f\t%f\t%f\t%f\t%d\t%d\t%d\t%f\t%f\t%f\t%f\t%d\t%d", d->room, &d->pos[0], &d->pos[1], &d->pos[2], &d->angle,
			           &d->turn, &d->pitch, &d->follow, &d->coffin, &d->screen, &d->scr[0], &d->scr[1], &d->scr[2], &d->scrYaw, &d->saving,
			           &d->monitorHidden) != 16)
				continue;
			if (d->scr[0] == 0 && d->scr[1] == 0 && d->scr[2] == 0) d->screen = 0;
			s_ndefs++;
		} else if (line[0] == 'N' && s_nscreenDefs < MAX_SCREENS) {
			ScreenDef* d = &s_screenDefs[s_nscreenDefs];
			if (sscanf(line, "N\t%15s\t%f\t%f\t%f\t%15s", d->room, &d->pos[0], &d->pos[1], &d->pos[2], d->key) == 5) s_nscreenDefs++;
		}
	}
	fclose(f);
}

void camsReset(const World* w)
{
	for (int i = 0; i < s_ncams; i++) sfxStop(s_cams[i].chan);
	memset(s_cams, 0, sizeof(s_cams));
	s_ncams = 0;
	s_feedCam = -1;
	s_feedReady = s_saveMonitor = s_spotted = s_broadcast895 = false;
	s_lookedScreen = NULL;
	for (int r = 0; r < w->map.nrooms; r++)
		for (int i = 0; i < s_ndefs && s_ncams < MAX_CAMS; i++) {
			if (strcmp(s_defs[i].room, w->tpl[w->map.rooms[r].tpl].info.name)) continue;
			Cam* c = &s_cams[s_ncams++];
			c->def = &s_defs[i];
			c->room = r;
			c->chan = -1;
			c->pitch = c->def->pitch;
			c->yaw = w->map.rooms[r].angle + c->def->angle;
			c->coffin = strcmp(c->def->room, "room2sl") ? c->def->coffin : 0;
			c->overlay = "static";
			worldRoomToWorld(w, r, c->def->pos, c->pos);
			worldRoomToWorld(w, r, c->def->scr, c->scr);
		}
}

void camsBroadcast895(bool on)
{
	if (s_broadcast895 == on) return;
	s_broadcast895 = on;
	for (int i = 0; i < s_ncams; i++) {
		Cam* c = &s_cams[i];
		if (c->coffin == 1 || !strcmp(c->def->room, "room106") || !strcmp(c->def->room, "room205")) continue;
		c->coffin = on ? 2 : 0;
	}
}

static float dist3(const float a[3], const float b[3])
{
	float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return sqrtf(x * x + y * y + z * z);
}

static float curveAngle(float target, float old, float smooth, float dt)
{
	return old + remainderf(target - old, 360) * fminf(1, FRAMES(dt) / smooth);
}

static bool onScreen(const float eye[3], const float at[3])
{
	float y = g_player.yaw * DEG2RAD, p = g_player.pitch * DEG2RAD;
	float d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
	float ahead = d[0] * sinf(y) - d[2] * cosf(y);
	float depth = ahead * cosf(p) + d[1] * sinf(p);
	return depth > 0.05f && fabsf(d[0] * cosf(y) + d[2] * sinf(y)) < depth * 1.17f && fabsf(d[1] * cosf(p) - ahead * sinf(p)) < depth * 0.7f;
}

static float aimDistance(const float eye[3], const float at[3])
{
	float y = g_player.yaw * DEG2RAD, p = g_player.pitch * DEG2RAD;
	float f[3] = { sinf(y) * cosf(p), sinf(p), -cosf(y) * cosf(p) }, d[3] = { at[0] - eye[0], at[1] - eye[1], at[2] - eye[2] };
	float t = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
	if (t <= 0) return 100;
	float near[3] = { eye[0] + f[0] * t, eye[1] + f[1] * t, eye[2] + f[2] * t };
	return dist3(near, at);
}

static bool protectedFrom895(void) { return g_wear.ring714 || g_wear.hazmat >= 3 || g_wear.gasMask >= 3; }

static void stare(const float eye[3], const float at[3], float dt)
{
	float smooth = g_body.sanity < 0 ? fminf(fmaxf(15000.0f / -g_body.sanity, 20), 200) : 200;
	float dx = at[0] - eye[0], dz = at[2] - eye[2];
	g_player.yaw = curveAngle(atan2f(dx, -dz) / DEG2RAD, g_player.yaw, smooth, dt);
	g_player.pitch = curveAngle(atan2f(at[1] - eye[1], hypotf(dx, dz)) / DEG2RAD, g_player.pitch, smooth, dt);
}

static const char* gore(void)
{
	static const char* pics[6] = { "gore0", "gore1", "gore2", "gore3", "gore4", "gore5" };
	return pics[rand() % 6];
}

static void turn(const World* w, Cam* c, const float eye[3], float dt)
{
	const CamDef* d = c->def;
	if (d->follow) {
		float dx = eye[0] - c->pos[0], dy = eye[1] - c->pos[1], dz = eye[2] - c->pos[2];
		c->yaw = curveAngle(atan2f(-dx, -dz) / DEG2RAD, c->yaw, 75, dt);
		c->pitch = curveAngle(fminf(fmaxf(atan2f(-dy, hypotf(dx, dz)) / DEG2RAD, 40), 70), c->pitch, 75, dt);
		return;
	}
	if (d->turn > 0) {
		c->turned += (c->back ? -0.2f : 0.2f) * FRAMES(dt);
		if (c->turned > d->turn * 1.3f) c->back = true;
		if (c->turned < -d->turn * 1.3f) c->back = false;
	}
	c->yaw = w->map.rooms[c->room].angle + d->angle + fmaxf(fminf(c->turned, d->turn), -d->turn);
}

static const char* watch(Cam* c, const float eye[3], float dt)
{
	bool effect = (c->coffin == 1 || c->coffin == 3) && !protectedFrom895();
	if (c->inSight && effect) {
		g_body.sanity -= FRAMES(dt);
		g_body.keepSanity = true;
		stare(eye, c->scr, dt);
		if (g_body.sanity < -800) {
			if (rand() % 3 == 0) c->overlay = "static";
			if (rand() % 6 < 5) {
				c->overlay = gore();
				if (c->scare == 1) sfxPlay("horror/horror1", 1.0f);
				c->scare = 2;
				if (!sfxPlaying(c->chan)) c->chan = sfxPlay("horror/horror4", 1.0f);
				if (c->coffin == 3 && rand() % 200 == 0) {
					c->coffin = 2;
					c->scare = 10000 + rand() % 10000;
				}
			}
			g_body.blurTimer = 1000;
			if (g_body.vomitTimer == 0) g_body.vomitTimer = 1;
		} else if (g_body.sanity < -500) {
			if (rand() % 7 == 0) c->overlay = "static";
			if (rand() % 50 == 0) {
				c->overlay = gore();
				if (c->scare == 0) sfxPlay("horror/horror0", 1.0f);
				c->scare = fmaxf(c->scare, 1);
				if (c->coffin == 3 && rand() % 100 == 0) {
					c->coffin = 2;
					c->scare = 10000 + rand() % 10000;
				}
			}
		} else {
			c->overlay = "static";
		}
	} else if (c->inSight && protectedFrom895()) {
		c->overlay = "static";
	}
	if (g_body.vomitTimer < 0 && g_body.sanity < -800) {
		g_body.keepSanity = true;
		g_body.sanity = -1010;
	}
	if ((c->inSight && c->coffin == 0) || c->coffin == 2) {
		if (c->scare == 0) c->scare = 60000 + rand() % 5001;
		if (rand() % 500 == 0) c->overlay = "ai0";
		if ((int)(osGetTime() % (u64)c->scare) >= 1 + rand() % 600) {
			c->overlay = "static";
		} else {
			if (!sfxPlaying(c->chan)) {
				char snd[28];
				snprintf(snd, sizeof(snd), "scp/079/broadcast%d", 1 + rand() % 3);
				c->chan = sfxPlay(snd, 1.0f);
				if (c->coffin == 2) {
					c->coffin = 3;
					c->scare = 0;
				}
			}
			c->overlay = "ai0";
		}
	}
	if (g_body.sanity < -1000 && g_body.vomitTimer < -10)
		return "\"What we know is that he died of cardiac arrest. My guess is that it was caused by SCP-895, although it has never been "
		       "observed affecting video equipment from this far before. Further testing is needed to determine whether SCP-895's "
		       "\"Red Zone\" is increasing.\"";
	return NULL;
}

const char* camsUpdate(World* w, const float eye[3], float dt)
{
	const char* death = NULL;
	int here = worldRoomIndexAt(w, g_player.pos);
	s_saveMonitor = s_spotted = false;
	s_lookedScreen = NULL;
	s_feedCam = -1;
	if (w->isolated) return NULL;
	for (int i = 0; i < s_ncams; i++) {
		Cam* c = &s_cams[i];
		const MapRoomPlacement* r = &w->map.rooms[c->room];
		c->near = c->room == here || (!r->offGrid && hypotf(g_player.pos[0] - r->gx * 8.0f, g_player.pos[2] + r->gy * 8.0f) < 6.0f);
		if (!c->near) {
			c->inSight = false;
			continue;
		}
		turn(w, c, eye, dt);
		float lens[3] = { c->pos[0], c->pos[1] - 0.1f, c->pos[2] };
		float toEye = atan2f(-(eye[0] - lens[0]), -(eye[2] - lens[2])) / DEG2RAD;
		if ((c->def->follow || fabsf(remainderf(toEye - c->yaw, 360)) < 60) && worldLineOfSight(w, lens, eye)) s_spotted = true;
		if (c->def->screen) {
			float yaw = (c->def->scrYaw + r->angle) * DEG2RAD;
			float front[3] = { c->scr[0] + sinf(yaw) * 0.06f, c->scr[1], c->scr[2] + cosf(yaw) * 0.06f };
			c->inSight = g_player.blinkTimer > -5 && onScreen(eye, c->scr) && worldLineOfSight(w, eye, front);
			const char* d = watch(c, eye, dt);
			if (d) death = d;
			c->timer += FRAMES(dt);
			if (c->inSight && s_feedCam < 0) s_feedCam = i;
			if (c->inSight && c->def->saving && dist3(eye, c->scr) < 1.0f) s_saveMonitor = true;
		}
		if (!c->inSight) sfxLoop3D(&c->chan, "general/camera", lens, 4.0f, 1.0f);
	}
	if (here < 0) return death;
	const char* name = w->tpl[w->map.rooms[here].tpl].info.name;
	for (int i = 0; i < s_nscreenDefs && !s_lookedScreen; i++) {
		if (strcmp(s_screenDefs[i].room, name)) continue;
		float at[3];
		worldRoomToWorld(w, here, s_screenDefs[i].pos, at);
		if (dist3(g_player.pos, at) < 1.2f && aimDistance(eye, at) < 0.15f) s_lookedScreen = s_screenDefs[i].key;
	}
	return death;
}

const char* camsScreen(void) { return s_lookedScreen; }
bool camsSaveMonitor(void) { return s_saveMonitor; }
bool camsSpotted(void) { return s_spotted; }
C3D_RenderTarget* camsTarget(void) { return s_feedTarget; }

bool camsFeed(CamFeed* out)
{
	if (s_feedCam < 0 || !s_feedTarget) return false;
	Cam* c = &s_cams[s_feedCam];
	bool instant = !strcmp(c->def->room, "room205");
	if (c->timer < (instant ? 0 : 12) && s_feedReady) return false;
	c->timer = 0;
	s_feedReady = true;
	const Cam* from = c;
	if (c->coffin == 3 && rand() % 5)
		for (int i = 0; i < s_ncams; i++)
			if (s_cams[i].def->coffin == 1 && s_cams[i].near) from = &s_cams[i];
	float yaw = from->yaw * DEG2RAD;
	out->pos[0] = from->pos[0] - sinf(yaw) * 0.1f;
	out->pos[1] = from->pos[1] - 0.083f;
	out->pos[2] = from->pos[2] - cosf(yaw) * 0.1f;
	out->yaw = -from->yaw;
	out->pitch = -from->pitch;
	out->zoom = instant ? 1.5f : 0.8f;
	return true;
}

void camsDraw(const World* w, const C3D_Mtx* view, int uLoc, C3D_Tex* white, const float cam[3], bool feed)
{
	static const uint8_t full[3] = { 255, 255, 255 };
	if (w->isolated) return;
	for (int i = 0; i < s_ncams; i++) {
		Cam* c = &s_cams[i];
		if (!c->near) continue;
		if (!feed || dist3(c->pos, cam) > 0.3f) {
			worldDrawModelEx(&s_base, c->pos[0], c->pos[1], c->pos[2], c->yaw, 0, 1, view, uLoc, white);
			worldDrawModelEx(&s_head, c->pos[0], c->pos[1] - 0.083f, c->pos[2], c->yaw, c->pitch, 1, view, uLoc, white);
		}
		if (c->def->screen && !c->def->monitorHidden)
			worldDrawModelEx(&s_monitor, c->scr[0], c->scr[1], c->scr[2], c->def->scrYaw + w->map.rooms[c->room].angle, 0, 1, view, uLoc, white);
	}
	for (int pass = 0; pass < 2; pass++) {
		for (int i = 0; i < s_ncams; i++) {
			Cam* c = &s_cams[i];
			if (!c->near || !c->def->screen) continue;
			bool wall = !strcmp(c->def->room, "room205");
			if (wall && !events205Screen()) continue;
			float yaw = c->def->scrYaw + w->map.rooms[c->room].angle, out = 0.002f + 0.003f * pass;
			float at[3] = { c->scr[0] + sinf(yaw * DEG2RAD) * out, c->scr[1], c->scr[2] + cosf(yaw * DEG2RAD) * out };
			float hw = wall ? 1.75f : MONITOR_W, hh = wall ? 1.75f : MONITOR_H;
			if (pass == 0 && !feed && s_feedReady && c->inSight) fxPlane(&s_feedTex, FX_ALPHA, at, 0, yaw, hw, hh, full, 1);
			if (pass == 1 && !wall) fxPlane(fxTexture(c->overlay), FX_ADD, at, 0, yaw, hw, hh, full, 1);
		}
		fxFlush(view, uLoc, true);
	}
}
