// Port of SCP - Containment Breach by Regalis and contributors (CC BY-SA 3.0).

#include "npc.h"
#include "events.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achv.h"
#include "audio.h"
#include "body.h"
#include "cams.h"
#include "console.h"
#include "difficulty.h"
#include "fx.h"
#include "hud.h"
#include "items.h"
#include "lights.h"
#include "nav.h"
#include "pd.h"
#include "player.h"
#include "use.h"
#include "wear.h"

#define DEG2RAD ((float)M_PI / 180.0f)
#define FRAMES(dt) ((dt) * 70.0f)
#define HIDE_DISTANCE 15.0f

static const char* s_modelNames[NPC_TYPES] = { "106", "049", "096", "guard", "classd", "mtf", "939", "966",
                                                "zombie", "surgeon", "066", "372", "5131", "1048a", "035", "860", "1499",
                                                "tentacle", "clerk", "1048", "nazi", "205a", "205b", "205c", "205d", NULL, "1048pp" };

static const float s_yawOffset[NPC_TYPES] = { 0, 0, 0, 180, 180, 0, 0, 0, 0, 180, 0, 0, 0, 0, 180, 0, 180, 180, 180, 0, 180 };

static const float s_speed[NPC_TYPES] = { 1.2f / 100, 1.5f / 100, 9.0f / 100, 2.0f / 100, 2.0f / 100,
                                          2.0f / 100, 4.0f / 100, 1.0f / 100, 0.8f / 100, 2.0f / 100,
                                          2.0f / 100, 4.0f / 100, 0, 1.5f / 100, 2.0f / 100, 8.0f / 100, 1.5f / 100, 0, 2.0f / 100 };

static SkinModel s_models[NPC_TYPES];
static bool s_modelTried[NPC_TYPES];
static Npc s_npcs[MAX_NPCS];
static const float s_mtfNone[3];
static struct {
	float timer, cameraCheck;
	bool cameraFound, detected;
} s_mtf;

bool npcsMtfCalled(void) { return s_mtf.timer > 0; }

void npcsDebugMtf(float timer, float cameraCheck)
{
	if (timer > 0) s_mtf.timer = timer;
	if (cameraCheck > 0) s_mtf.cameraCheck = cameraCheck;
}

static NavGrid s_nav[MAX_TEMPLATES][2];
static const char* s_musicOverride;
static float s_106Reload;
static bool s_106Grab;

bool npc106TakeGrab(void)
{
	bool g = s_106Grab;
	s_106Grab = false;
	return g;
}

static float frand(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }
static float dist3(const float a[3], const float b[3])
{
	float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
	return sqrtf(dx * dx + dy * dy + dz * dz);
}
static float distXZ(const float a[3], const float b[3])
{
	float dx = a[0] - b[0], dz = a[2] - b[2];
	return sqrtf(dx * dx + dz * dz);
}

static float curve(float target, float old, float smooth, float dt)
{
	return old + (target - old) * fminf(1.0f, FRAMES(dt) / smooth);
}


const char* npcGogglesName(const Npc* n)
{
	static const char* names[NPC_TYPES] = { "SCP-106", "SCP-049", "SCP-096", "Human", "Human", "Human", "SCP-939", "SCP-966", "Human", "Human",
	                                         "SCP-066", "", "SCP-513-1", "SCP-1048-A", "Human", "Unidentified", "Unidentified", "Unidentified", "Human", "SCP-1048", "Human", [NPC_1048PP] = "SCP-1048" };
	return n->hidden || !names[n->type] ? "" : names[n->type];
}

void npcsLoad(void) { memset(s_npcs, 0, sizeof(s_npcs)); }

static SkinModel* modelFor(NpcType t)
{
	if (!s_modelTried[t] && s_modelNames[t]) {
		s_modelTried[t] = true;
		skinLoad(&s_models[t], s_modelNames[t]);
	}
	return s_models[t].ok ? &s_models[t] : NULL;
}

void npcsReset(void)
{
	for (int i = 0; i < MAX_NPCS; i++) npcRemove(i);
	s_musicOverride = NULL;
	s_106Reload = 0;
	memset(&s_mtf, 0, sizeof(s_mtf));
}

void npcSetLook(Npc* n, int look)
{
	static const char* names[] = { NULL, "gonzales", "corpse", "scientist", "scientist2", "janitor", "106victim", "classd2", "035victim", "body1", "body2", "classd3" };
	if (!n || look < 1 || look > LOOK_CLASSD3) return;
	char key[32];
	snprintf(key, sizeof(key), "skin_%s", names[look]);
	n->look = look;
	skinSetTexture(&n->skin, key);
}

void npcBearDrawing(int picture)
{
	static int shown;
	SkinModel* m = &s_models[NPC_1048PP];
	if (picture == shown || !m->ok || m->ntex < 3) return;
	char key[16];
	snprintf(key, sizeof(key), "draw1048_%d", picture);
	roomReleaseTexture(m->tex[2]);
	m->tex[2] = roomAcquireTexture(key, false);
	shown = picture;
}

static int spawnAt(int i, NpcType type, const float pos[3], float yaw)
{
	Npc* n = &s_npcs[i];
	memset(n, 0, sizeof(*n));
	n->active = true;
	n->type = type;
	memcpy(n->pos, pos, sizeof(n->pos));
	n->yaw = yaw;
	n->speed = s_speed[type];
	n->hp = 100;
	n->blink = 70 * 12;
	n->target = -1;
	n->chan = n->chan2 = -1;
	n->pathRoom = -1;
	SkinModel* m = modelFor(type);
	if (m) skinInstanceInit(&n->skin, m);
	return i;
}

int npcSpawn(NpcType type, const float pos[3], float yaw)
{
	for (int i = 0; i < MAX_NPCS; i++)
		if (!s_npcs[i].active) return spawnAt(i, type, pos, yaw);
	return -1;
}

Npc* npcGet(int i) { return i >= 0 && i < MAX_NPCS && s_npcs[i].active ? &s_npcs[i] : NULL; }

Npc* npcFind(NpcType type)
{
	for (int i = 0; i < MAX_NPCS; i++)
		if (s_npcs[i].active && s_npcs[i].type == type) return &s_npcs[i];
	return NULL;
}

void npcRemove(int i)
{
	Npc* n = npcGet(i);
	if (!n) return;
	eventsForgetNpc(i);
	sfxStop(n->chan);
	sfxStop(n->chan2);
	skinInstanceFree(&n->skin);
	memset(n, 0, sizeof(*n));
}

void npcAnimate(Npc* n, float start, float end, float speed, bool loop, float dt)
{

	n->prevFrame = n->frame;
	float t;
	if (speed > 0) {
		t = fmaxf(fminf(n->frame + speed * FRAMES(dt), end), start);
		if (loop && t >= end) t = start;
	} else {
		if (start < end) {
			float tmp = start;
			start = end;
			end = tmp;
		}
		if (loop) {
			t = n->frame + speed * FRAMES(dt);
			if (t < end) t = start;
			else if (t > start) t = end;
		} else {
			t = fmaxf(fminf(n->frame + speed * FRAMES(dt), start), end);
		}
	}
	n->frame = t;
}

static bool crossed(const Npc* n, float f) { return n->prevFrame < f && n->frame >= f; }

void npcFace(Npc* n, const float target[3], float rate, float dt)
{
	float want = atan2f(-(target[0] - n->pos[0]), -(target[2] - n->pos[2])) / DEG2RAD;
	float d = fmodf(want - n->yaw + 540.0f, 360.0f) - 180.0f;
	n->yaw += d * fminf(1.0f, rate * dt);
}

void npcSnapToFloor(const World* w, Npc* n)
{
	float probe[3] = { n->pos[0], n->pos[1] + 0.8f, n->pos[2] };
	float fy = worldRayDown(w, probe, 2.0f);
	if (isfinite(fy)) n->pos[1] = fy;
}

static int roomOf(const World* w, const float p[3])
{
	if (w->introActive) return w->introRoom;
	return worldRoomIndexAt(w, p);
}

static NavGrid* navFor(const World* w, int room, float y)
{
	if (room < 0) return NULL;
	int t = w->map.rooms[room].tpl;
	if (!w->tpl[t].loaded) return NULL;
	y -= w->map.rooms[room].y;
	NavGrid* g = &s_nav[t][y < -3];
	if (!g->built) navBuild(g, &w->tpl[t].room, y < -3 ? y + 1 : 1);
	return g->built ? g : NULL;
}

static int doorPolicy(NpcType t) { return t == NPC_106 ? 2 : t == NPC_096 ? 1 : t == NPC_MTF ? 3 : 0; }

static int s_blockedDoor = -1;
static bool s_noRoute;

static bool handleDoors(World* w, Npc* n, const float next[3])
{
	int policy = doorPolicy(n->type);
	if (policy == 2) return false;
	for (int i = 0; i < w->ndoors; i++) {
		Door* d = &w->doors[i];
		if (d->openstate >= 179.0f) continue;
		float dp[3] = { d->x, d->y, d->z };
		if (distXZ(dp, n->pos) > 1.6f || fabsf(d->y - n->pos[1]) > 1.5f) continue;

		float c = cosf(d->angle * DEG2RAD), sn = sinf(d->angle * DEG2RAD);
		float ax = n->pos[0] - d->x, az = n->pos[2] - d->z;
		float bx = next[0] - d->x, bz = next[2] - d->z;
		float alx = ax * c - az * sn, alz = ax * sn + az * c;
		float blx = bx * c - bz * sn, blz = bx * sn + bz * c;
		float halfWidth = d->type == DOOR_BIG ? 1.6f : 0.5f;
		if ((alz > 0) == (blz > 0) && fabsf(alz) > 0.35f) continue;
		float t = fabsf(alz - blz) > 1e-4f ? alz / (alz - blz) : 0.0f;
		float cx = alx + (blx - alx) * fminf(fmaxf(t, 0.0f), 1.0f);
		if (fabsf(cx) > halfWidth) continue;
		if (!d->open && (policy == 1 || (policy == 3 && !d->locked) || worldDoorOpenable(d))) {
			worldToggleDoor(w, i);
			if (policy == 3) {
				sfxPlay3D("character/mtf/beep", n->pos, 8.0f, 1.0f);
				if (d->mtfClose) d->timerstate = 70 * 5;
			}
			if (policy == 1) {
				d->openstate = fmaxf(d->openstate, 60.0f);
				sfxPlay3D("door/dooropenfast", dp, 10.0f, 1.0f);
			}
		}
		if (d->openstate >= 150.0f) return false;
		s_blockedDoor = i;
		return true;
	}
	return false;
}

int npcBlockedDoor(void) { return s_blockedDoor; }

bool npcWalkTo(World* w, Npc* n, const float target[3], float speed, float dt)
{
	s_blockedDoor = -1;
	s_noRoute = false;
	if (distXZ(n->pos, target) < 0.3f && fabsf(n->pos[1] - target[1]) < 1.0f) return true;

	float goal[3] = { target[0], target[1], target[2] };
	int room = roomOf(w, n->pos);
	if (!w->introActive && room != roomOf(w, target)) {
		int sx, sy, tx, ty, nx, ny;
		worldCell(n->pos, &sx, &sy);
		worldCell(target, &tx, &ty);
		if ((sx != tx || sy != ty) && worldNextCell(w, sx, sy, tx, ty, doorPolicy(n->type), &nx, &ny)) {
			goal[0] = (sx + nx) * 4.0f;
			goal[2] = -(sy + ny) * 4.0f;
			goal[1] = n->pos[1];
		} else if ((sx != tx || sy != ty) && (n->type == NPC_049 || n->type == NPC_096 || n->type == NPC_ZOMBIE || n->type == NPC_SURGEON)) {
			s_noRoute = true;
			return false;
		}
	}

	float next[3] = { goal[0], goal[1], goal[2] };
	NavGrid* nav = navFor(w, room, n->pos[1]);
	if (nav) {
		n->repath -= dt;
		if (n->repath <= 0 || n->pathRoom != room || distXZ(goal, n->goal) > 0.75f || n->pathi >= n->npath) {
			float ls[3], lg[3];
			worldWorldToRoom(w, room, n->pos, ls);
			worldWorldToRoom(w, room, goal, lg);
			n->npath = navPath(nav, ls, lg, n->path, 24);
			n->pathi = 0;
			n->pathRoom = room;
			n->repath = 1.0f;
			memcpy(n->goal, goal, sizeof(goal));
			for (int i = 0; i < n->npath; i++) {
				float wp[3];
				worldRoomToWorld(w, room, n->path[i], wp);
				memcpy(n->path[i], wp, sizeof(wp));
			}
		}
		while (n->pathi < n->npath && distXZ(n->pos, n->path[n->pathi]) < 0.35f) n->pathi++;
		if (n->pathi < n->npath) memcpy(next, n->path[n->pathi], sizeof(next));
	}

	if (handleDoors(w, n, next)) return false;

	float dx = next[0] - n->pos[0], dz = next[2] - n->pos[2];
	float d = sqrtf(dx * dx + dz * dz);
	float step = speed * dt;
	if (d > 1e-3f) {
		if (step > d) step = d;
		n->pos[0] += dx / d * step;
		n->pos[2] += dz / d * step;
		npcFace(n, next, 8.0f, dt);
	}
	if (nav && n->pathi < n->npath) n->pos[1] += (next[1] - n->pos[1]) * fminf(1.0f, dt * 8.0f);
	else npcSnapToFloor(w, n);
	return distXZ(n->pos, target) < 0.3f;
}

static bool playerSees(const World* w, const PlayerView* pv, const float p[3])
{
	float yr = pv->yaw * DEG2RAD, pr = pv->pitch * DEG2RAD;
	float f[3] = { sinf(yr) * cosf(pr), sinf(pr), -cosf(yr) * cosf(pr) };
	float r[3] = { cosf(yr), 0, sinf(yr) };
	float u[3] = { r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0] };
	float d[3] = { p[0] - pv->eye[0], p[1] - pv->eye[1], p[2] - pv->eye[2] };
	float z = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
	if (z < 0.05f) return false;
	float x = d[0] * r[0] + d[1] * r[1] + d[2] * r[2];
	float y = d[0] * u[0] + d[1] * u[1] + d[2] * u[2];
	if (fabsf(x) > z * 1.15f + 0.4f || fabsf(y) > z * 0.7f + 0.4f) return false;

	for (int k = 0; k < 3; k++) {
		float q[3] = { p[0], p[1] - 0.35f * k, p[2] };
		if (worldLineOfSight(w, pv->eye, q)) return true;
	}
	return false;
}

static void centre(const Npc* n, float h, float out[3])
{
	out[0] = n->pos[0];
	out[1] = n->pos[1] + h;
	out[2] = n->pos[2];
}

static void playRand3D(const char* fmt, int lo, int hi, const float p[3], float range)
{
	char snd[48];
	snprintf(snd, sizeof(snd), fmt, lo + rand() % (hi - lo + 1));
	sfxPlay3D(snd, p, range, 1.0f);
}

extern float g_playerNoise, g_playerInjuries, g_staminaDrain;
extern const char* g_hurtBy;

static void hurt(float amount, const char* text)
{
	g_playerInjuries += amount;
	g_hurtBy = text;
}

static float wobble(void) { return sinf((float)(osGetTime() % 7200) / 20 * DEG2RAD) + 1; }

static float turnTo(const Npc* n, const float p[3])
{
	return fabsf(remainderf(atan2f(-(p[0] - n->pos[0]), -(p[2] - n->pos[2])) / DEG2RAD - n->yaw, 360));
}

static void npcSlide(World* w, Npc* n, float dx, float dz)
{
	float c[3] = { n->pos[0] + dx, n->pos[1] + 0.5f, n->pos[2] + dz };
	worldCollide(w, c);
	n->pos[0] = c[0];
	n->pos[2] = c[2];
	npcSnapToFloor(w, n);
}

static void npcForward(World* w, Npc* n, float dt)
{
	float a = n->yaw * DEG2RAD, step = FRAMES(n->currSpeed) * dt;
	npcSlide(w, n, -sinf(a) * step, -cosf(a) * step);
}

int npcSeesPlayer(const World* w, const Npc* n, bool quiet)
{
	if (g_cheats.noTarget || g_player.dead) return 0;
	if (dist3(n->pos, g_player.pos) > 8 - g_player.crouchState + g_playerNoise) return 0;
	float head[3], eye[3] = { g_player.pos[0], playerEyeHeight(), g_player.pos[2] };
	centre(n, 0.9f, head);
	bool clear = worldLineOfSight(w, head, eye);
	if (g_playerNoise > 1) return clear ? 1 : quiet && g_player.crouch ? 0 : 2;
	return clear && turnTo(n, g_player.pos) <= 60;
}

bool npcHopCloser(const World* w, float pos[3], const float to[3])
{
	float best = 1e9f, at[3] = { 0 };
	for (int r = 0; r < w->map.nrooms; r++) {
		if (w->map.rooms[r].offGrid) continue;
		float c[3] = { w->map.rooms[r].gx * 8.0f, 0, -w->map.rooms[r].gy * 8.0f };
		float dx = fabsf(c[0] - pos[0]), dz = fabsf(c[2] - pos[2]), d = dist3(c, to);
		if (dx >= 10 || dz >= 10 || (dx < 1 && dz < 1) || d <= 16 - 8 * g_difficulty.aggressive || d >= best) continue;
		best = d;
		memcpy(at, c, sizeof(at));
	}
	if (best == 1e9f) return false;
	memcpy(pos, at, sizeof(at));
	return true;
}

static void teleportCloser(const World* w, Npc* n, const float to[3])
{
	if (!npcHopCloser(w, n->pos, to)) return;
	n->npath = 0;
	n->pathRoom = -1;
	n->placed = false;
}

static bool reachable(const World* w, const float pos[3])
{
	const char* room = worldRoomAt(w, pos);
	if (w->isolated || w->introActive || pdActive() || eventsInForest()) return false;
	if (!strcmp(room, "gatea") || !strcmp(room, "dimension1499") || !strcmp(room, "173")) return false;
	if (!strcmp(room, "exit1") && pos[1] > 4) return false;
	return g_difficulty.aggressive || strcmp(room, "room049") || pos[1] > -11;
}

static bool roomTwoAway(const World* w, const float from[3], float out[3])
{
	static const int dir[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
	int px, py, found = 0;
	worldCell(from, &px, &py);
	for (int i = 0; i < 16; i++) {
		int x = px + dir[i / 4][0], y = py + dir[i / 4][1], u = x + dir[i % 4][0], v = y + dir[i % 4][1];
		if (x < 0 || y < 0 || x > MAP_SIZE || y > MAP_SIZE || u < 0 || v < 0 || u > MAP_SIZE || v > MAP_SIZE) continue;
		if (!w->map.grid[x][y] || !w->map.grid[u][v] || (u == px && v == py) || rand() % ++found) continue;
		out[0] = u * 8.0f;
		out[1] = 0;
		out[2] = -v * 8.0f;
	}
	return found;
}

enum { S106_WAIT, S106_RISE, S106_CHASE };

static bool roomNamed(const char* list, const char* room)
{
	char key[40];
	snprintf(key, sizeof(key), " %s ", room);
	return strstr(list, key) != NULL;
}

static const char* update106(World* w, Npc* n, const PlayerView* pv, float dt)
{
	static const char* unmarked = " 173 start room1123 room2storage room012 room2closets roompj 008 room049 room106 coffin testroom room2pipes room2pit room3pit "
	                              "room2shaft room2tunnel room2cpit room2pipes2 room079 room2cafeteria room2offices2 room3servers room3servers2 dimension1499 ";
	const char* room = worldRoomAt(w, pv->pos);
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	float mid[3];
	centre(n, 0.8f, mid);
	bool gate = !strcmp(room, "gatea"), allowed = strcmp(room, "dimension1499") && !eventsInForest() && (strcmp(room, "room049") || pv->pos[1] > -11);
	if (!allowed && (n->state != S106_WAIT || n->timer <= 0)) {
		n->state = S106_WAIT;
		n->timer = frand(22000, 27000);
	}
	if (n->state == S106_WAIT) {
		n->hidden = true;
		sfxStop(n->chan);
		n->chan = -1;
		if (eventsContained106()) return NULL;
		if (!gate && !roomNamed(unmarked, room)) n->timer -= f * (1 + g_difficulty.aggressive);
		if (n->timer > 0 || w->introActive || worldRoomIndexAt(w, pv->pos) < 0) return NULL;
		memcpy(n->pos, pv->pos, sizeof(n->pos));
		npcSnapToFloor(w, n);
		Decal* d = roomNamed(unmarked, room) ? NULL : fxFloorDecal(w, DECAL_CORROSION, n->pos, 0.05f);
		if (d) {
			d->sizeChange = 0.001f;
			d->alpha = 0.8f;
		}
		n->frame = 110;
		n->state = S106_RISE;
		n->hidden = false;
		sfxPlay("scp/106/decay0", 1.0f);
		return NULL;
	}

	if (rand() % 500 == 0) playRand3D("scp/106/corrosion%d", 1, 3, mid, 10.0f);
	sfxLoop3D(&n->chan, "scp/106/breathing", mid, 8.0f, 0.8f);
	if (n->state == S106_RISE) {
		s_musicOverride = "";
		npcFace(n, pv->pos, 0.7f, dt);
		npcAnimate(n, 110, 259, 0.15f, false, dt);
		if (n->frame >= 258.9f) {
			n->state = S106_CHASE;
			n->state2 = 0;
		}
		return NULL;
	}

	if (!gate) s_musicOverride = "music/106";
	bool seen = playerSees(w, pv, mid);
	n->lastSeen -= dt;
	if (dist < 8.0f && !g_cheats.noTarget && worldLineOfSight(w, pv->eye, mid)) {
		if (seen) {
			achvGive(ACHV_106);
			g_body.blur = fmaxf(fmaxf(fminf((4 - dist) / 6, 0.9f), 0.1f), g_body.blur);
			g_body.zoom = fmaxf(g_body.zoom, wobble() * 20 * fmaxf((4 - dist) / 4, 0));
			if (n->lastSeen <= 0) {
				g_body.zoom = 40;
				sfxPlay("horror/horror6", 1.0f);
				n->lastSeen = 60.0f;
			}
		}
	} else {
		n->state2 -= f;
	}

	if (dist > 0.8f) {
		n->currSpeed = curve(n->speed, n->currSpeed, 10.0f, dt);
		npcAnimate(n, 284, 333, n->currSpeed * 43.0f, true, dt);
		if (crossed(n, 286) || crossed(n, 311)) playRand3D("step/steppd%d", 1, 3, n->pos, 6.0f);
		npcWalkTo(w, n, pv->pos, FRAMES(n->currSpeed), dt);
	} else if (g_cheats.noTarget || gate) {
		npcAnimate(n, 334, 494, 0.3f, true, dt);
	} else {
		n->currSpeed = dist > 0.5f ? curve(n->speed * 2.5f, n->currSpeed, 10.0f, dt) : 0;
		npcAnimate(n, 105, 110, 0.15f, false, dt);
		npcFace(n, pv->pos, 7.0f, dt);
		npcForward(w, n, dt);
		if (n->frame >= 109.99f && !g_cheats.god && g_body.fallTimer >= 0) {
			bodyDamageSound(2, 2);
			sfxPlay("horror/horror5", 1.0f);
			if (w->isolated)
				return "Subject D-9341. Body partially decomposed by what is assumed to be SCP-106's \"corrosion\" effect. "
				       "Body disposed of via incineration.";
			sfxPlay("scp/106/laugh", 1.0f);
			s_106Grab = true;
		}
	}

	if (n->state2 <= -frand(3000, 3500) && !seen && dist > 5.0f) {
		n->state = S106_WAIT;
		n->timer = frand(22000, 27000);
		return NULL;
	}
	s_106Reload -= f;
	if (s_106Reload <= 0 && dist > 10.0f && n->state2 < -5 && !seen && !gate) {
		float yr = pv->yaw * DEG2RAD;
		n->pos[0] = pv->pos[0] - sinf(yr) * 3.0f;
		n->pos[2] = pv->pos[2] + cosf(yr) * 3.0f;
		n->pos[1] = pv->pos[1];
		npcSnapToFloor(w, n);
		sfxPlay3D("scp/106/laugh", n->pos, 10.0f, 1.0f);
		playRand3D("scp/106/walldecay%d", 1, 3, n->pos, 10.0f);
		n->npath = 0;
		s_106Reload = 700.0f / (g_difficulty.factors + 1);
	}
	return NULL;
}

static bool notices096(const World* w, const Npc* n, const PlayerView* pv, const float head[3], float cone)
{
	return !g_cheats.noTarget && !pv->eyesClosed && turnTo(n, pv->pos) < cone && playerSees(w, pv, head);
}

static void trigger096(Npc* n)
{
	sfxPlay("scp/096/triggered", 1.0f);
	sfxStop(n->chan);
	n->chan = -1;
	n->state3 = 0;
	g_body.zoom = 10;
}

static void walk096(World* w, Npc* n, const float to[3], float speed, float smooth, float dt)
{
	if (n->frame > 847) n->currSpeed = curve(speed, n->currSpeed, smooth, dt);
	npcWalkTo(w, n, to, FRAMES(n->currSpeed), dt);
	if (s_noRoute) npcAnimate(n, 737, 822, 0.2f, true, dt);
	else if (n->frame < 906) npcAnimate(n, 737, 906, n->speed * 8, false, dt);
	else npcAnimate(n, 907, 935, n->currSpeed * 8, true, dt);
}

static const char* update096(World* w, Npc* n, const PlayerView* pv, float dt)
{
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	float head[3];
	centre(n, 0.9f, head);
	switch (n->state) {
	case 0:
		if (dist >= 8.0f) {
			sfxStop(n->chan);
			n->chan = -1;
			break;
		}
		achvGive(ACHV_096);
		sfxLoop3D(&n->chan, "music/096", head, 8.0f, 1.0f);
		npcAnimate(n, 936, 1263, 0.1f, n->state3 != -1, dt);
		if (n->state3 == -1) {
			if (n->frame >= 1262.9f) {
				n->state = 5;
				n->state2 = n->state3 = 0;
				n->timer = n->yaw;
				n->frame = 312;
			}
		} else if (n->state3 < 70 * 6) {
			n->state3 += f;
		} else {
			n->state3 = rand() % 5 ? 70 * (rand() % 4) : -1;
		}
		if (n->state == 0 && notices096(w, n, pv, head, 90)) {
			trigger096(n);
			n->frame = 194;
			n->state = 1;
		}
		break;
	case 1:
	case 2:
	case 3:
		sfxLoop3D(&n->chan, "music/096angered", head, 10.0f, 1.0f);
		if (n->state == 1) {
			if (n->frame < 312) {
				npcAnimate(n, 193, 311, 0.3f, false, dt);
				if (n->frame > 310.9f) n->frame = 737;
			} else if (n->frame <= 422) {
				npcAnimate(n, 312, 422, 0.3f, false, dt);
				if (n->frame > 421.9f) n->frame = 677;
			} else {
				npcAnimate(n, 677, 736, 0.3f, false, dt);
				if (n->frame > 735.9f) n->frame = 737;
			}
			if (n->frame == 737) n->state = 2;
		} else if (n->state == 2) {
			npcAnimate(n, 737, 822, 0.3f, false, dt);
			if (n->frame >= 822) {
				n->state = 3;
				n->state2 = 0;
			}
		} else {
			n->state2 += f;
			if (n->state2 <= 70 * 18) {
				npcAnimate(n, 737, 822, 0.3f, true, dt);
				break;
			}
			npcAnimate(n, 823, 847, n->speed * 8, false, dt);
			if (n->frame > 846.9f) {
				n->state = 4;
				n->state3 = 0;
				sfxStop(n->chan);
				n->chan = -1;
			}
		}
		break;
	case 4:
		if (g_cheats.noTarget) {
			n->state = 5;
			n->state2 = n->state3 = 0;
			n->timer = n->yaw;
			sfxStop(n->chan);
			n->chan = -1;
			break;
		}
		g_body.zoom = curve(fmaxf(g_body.zoom, wobble() * 10), g_body.zoom, 8, dt);
		s_musicOverride = "music/096chase";
		sfxLoop3D(&n->chan, "scp/096/scream", head, 7.5f, 1.0f);
		if ((n->state3 -= f) <= 0) {
			n->lastSeen = worldLineOfSight(w, pv->eye, head);
			n->state3 = 70 * 3;
		}
		if (!n->lastSeen) {
			walk096(w, n, pv->pos, n->speed * 1.5f, 15, dt);
		} else if (dist >= 2.8f && n->frame >= 150) {
			walk096(w, n, pv->pos, n->speed, 20, dt);
		} else {
			if (n->frame > 193) n->frame = 2;
			npcAnimate(n, 2, 193, 0.7f, true, dt);
			npcFace(n, pv->pos, 70, dt);
			n->currSpeed = dist > 1.0f ? curve(n->speed * 2, n->currSpeed, 15, dt) : 0;
			npcForward(w, n, dt);
			if (dist <= 1.0f && !g_cheats.god) {
				bodyDamageSound(5, 5);
				g_body.shake = 30;
				g_body.blurTimer = 2000;
				for (int i = 0; i < 7; i++) {
					float at[3] = { pv->pos[0] + frand(-0.1f, 0.1f), pv->pos[1], pv->pos[2] + frand(-0.1f, 0.1f) };
					fxFloorDecal(w, DECAL_DRIP + rand() % 2, at, frand(0.2f, 0.6f));
				}
				return "A large amount of blood found in [DATA REDACTED]. DNA indentified as Subject D-9341. Most likely "
				       "[DATA REDACTED] by SCP-096.";
			}
		}
		if ((dist > 32 || n->pos[1] < -50) && rand() % 50 == 0) teleportCloser(w, n, pv->pos);
		break;
	case 5:
		if (dist >= 16.0f) break;
		if (dist < 4) achvGive(ACHV_096);
		sfxLoop3D(&n->chan, "music/096", head, 14.0f, 1.0f);
		if (n->frame < 422) {
			npcAnimate(n, 312, 422, 0.3f, false, dt);
		} else {
			n->state2 += f;
			if (n->state2 > 1000) {
				if (n->state2 > 1600) n->state2 = (float)(rand() % 500);
				n->currSpeed = curve(n->speed * 0.1f, n->currSpeed, 5.0f, dt);
				if (n->frame < 1382) npcAnimate(n, 1369, 1382, n->currSpeed * 45, false, dt);
				else npcAnimate(n, 1383, 1456, n->currSpeed * 45, true, dt);
				if ((n->state3 -= f) <= 0) {
					float a = n->yaw * DEG2RAD, ahead[3] = { head[0] - sinf(a) * 1.5f, head[1], head[2] - cosf(a) * 1.5f };
					n->lastSeen = worldLineOfSight(w, pv->eye, head);
					if (!n->lastSeen && !worldLineOfSight(w, head, ahead)) n->timer = n->yaw + frand(80, 110);
					n->state3 = 70 * 3;
				}
				if (n->lastSeen) {
					npcFace(n, pv->pos, 70 / 130.0f, dt);
					if (dist < 1.5f) n->state2 = 0;
				} else {
					n->yaw += remainderf(n->timer - n->yaw, 360) * fminf(1, f / 50);
				}
			} else if (n->frame > 472) {
				n->currSpeed = curve(n->speed * 0.05f, n->currSpeed, 8.0f, dt);
				npcAnimate(n, 1383, 1469, n->currSpeed * 45, false, dt);
				if (n->frame >= 1468.9f) n->frame = 423;
			} else {
				n->currSpeed = curve(0, n->currSpeed, 4.0f, dt);
				npcAnimate(n, 423, 471, 0.2f, true, dt);
			}
			npcForward(w, n, dt);
		}
		if (notices096(w, n, pv, head, 55)) {
			trigger096(n);
			if (n->frame >= 422) n->frame = 677;
			n->state = 2;
		}
		break;
	}
	return NULL;
}

static void say049(Npc* n, const char* fmt, int which)
{
	char snd[40];
	snprintf(snd, sizeof(snd), fmt, which);
	n->chan2 = sfxPlay3D(snd, n->pos, 10.0f, 1.0f);
}

static void closeBehind(World* w, Npc* n)
{
	for (int i = 0; i < w->ndoors; i++) {
		const Door* d = &w->doors[i];
		float at[3] = { d->x, d->y, d->z }, away = distXZ(n->pos, at);
		if (fabsf(d->y - n->pos[1]) > 1) continue;
		if (away < 0.4f) {
			n->target = i;
		} else if (i == n->target && away > 0.8f) {
			if (d->open && d->mtfClose && !d->elevator && (d->hasButton[0] || d->hasButton[1])) worldToggleDoor(w, i);
			n->target = -1;
		}
	}
}

static void carry049(Npc* n, const PlayerView* pv, float dt)
{
	npcAnimate(n, 537, 660, 0.7f, false, dt);
	n->pos[0] = curve(pv->pos[0], n->pos[0], 20, dt);
	n->pos[2] = curve(pv->pos[2], n->pos[2], 20, dt);
	n->yaw += remainderf(180 - pv->yaw - n->yaw, 360) * fminf(1, FRAMES(dt) / 40);
}

static const char* grab049(Npc* n, const PlayerView* pv, const char* room, float dt)
{
	if (g_wear.hazmat || g_wear.ring714) {
		float before = g_body.blurTimer;
		g_body.blurTimer += FRAMES(dt) * 2.5f;
		if (g_body.blurTimer > 250 && before <= 250 && n->state3 != 3) {
			sfxStop(n->chan2);
			n->chan2 = sfxPlay(g_wear.hazmat ? "scp/049/takeoffhazmat" : "scp/049/714equipped", 1.0f);
			n->state3 = 3;
		} else if (g_body.blurTimer >= 500 && !g_wear.hazmat) {
			wearSet(W_714, -1, 0);
		} else if (g_body.blurTimer >= 500 && g_wear.hazmat < 3) {
			if (n->want < 3) {
				n->want++;
				g_body.blurTimer = 260;
				g_body.shake = 2;
			} else {
				int slot = g_wear.slot[W_HAZMAT];
				n->want = 0;
				wearSet(W_HAZMAT, -1, 0);
				if (slot >= 0) itemsClearSlot(slot);
			}
		}
		return NULL;
	}
	g_body.zoom = 20;
	g_body.blurTimer = 500;
	if (g_cheats.god) return NULL;
	sfxPlay("horror/horror13", 1.0f);
	sfxStop(n->chan2);
	say049(n, "scp/049/kidnap%d", 1 + rand() % 2);
	n->state = 3;
	if (!strcmp(room, "room049") && eventsTurnPlayer()) return NULL;
	return "An active instance of SCP-049-2 was discovered in [REDACTED]. Terminated by Nine-Tailed Fox.";
}

static const char* update049(World* w, Npc* n, const PlayerView* pv, float dt)
{
	const char* room = worldRoomAt(w, pv->pos);
	float dist = dist3(n->pos, pv->pos), f = FRAMES(dt);
	bool near049 = reachable(w, pv->pos) || (!strcmp(room, "room049") && !w->isolated);
	n->state2 = fmaxf(n->state2 - f, 0);
	if (n->timer > 0) {
		if (strcmp(room, "room049")) n->timer = fmaxf(n->timer - f * (1 + g_difficulty.aggressive), 0.1f);
		sfxStop(n->chan);
		sfxStop(n->chan2);
		n->chan = n->chan2 = -1;
		n->hidden = n->placed = true;
		n->pos[0] = n->pos[2] = 0;
		n->pos[1] = -500;
		if (n->timer > 0.1f || !reachable(w, pv->pos) || !roomTwoAway(w, pv->pos, n->pos)) return NULL;
		n->timer = 0;
		n->npath = 0;
		n->pathRoom = -1;
		n->hidden = n->placed = false;
		return NULL;
	}
	switch (n->state) {
	case 1:
		if (dist >= HIDE_DISTANCE) break;
		if (n->frame >= 538) {
			npcAnimate(n, 659, 538, -0.45f, false, dt);
			if (n->frame <= 538) n->frame = 37;
		} else {
			npcAnimate(n, 37, 269, 0.7f, false, dt);
			if (n->frame > 268.9f) n->state = 2;
		}
		break;
	case 2: {
		if (dist >= HIDE_DISTANCE * 2 || !near049) {
			sfxStop(n->chan);
			n->chan = -1;
			if (!near049 || fabsf(pv->pos[1]) > 7) break;
			if (rand() % (3 - g_difficulty.factors) == 0) teleportCloser(w, n, pv->pos);
			else n->timer = 60 * 70;
			break;
		}
		sfxLoop3D(&n->chan, "horror/horror12", n->pos, 10.0f, 1.0f);
		if (npcSeesPlayer(w, n, false) == 1) n->state2 = 70 * 2;
		if (n->state2 > 0) {
			achvGive(ACHV_049);
			if (n->state3 <= 1 && !sfxPlaying(n->chan2)) {
				say049(n, "scp/049/spotted%d", 1 + rand() % 7);
				n->state3 = 2;
			}
			if (dist < 0.5f) {
				npcFace(n, pv->pos, 7, dt);
				return grab049(n, pv, room, dt);
			}
			if (n->state3 == 3) n->state3 = 2;
			n->currSpeed = curve(n->speed, n->currSpeed, 20.0f, dt);
			npcWalkTo(w, n, pv->pos, FRAMES(n->currSpeed), dt);
			if (dist < 3.0f) {
				npcAnimate(n, fmaxf(fminf(n->frame, 428), 387), 463, n->currSpeed * 38, true, dt);
			} else if (n->frame > 428) {
				npcAnimate(n, fminf(n->frame, 463), 498, n->currSpeed * 38, false, dt);
				if (n->frame > 497.9f) n->frame = 358;
			} else {
				npcAnimate(n, fmaxf(fminf(n->frame, 358), 346), 393, n->currSpeed * 38, true, dt);
			}
		} else {
			n->currSpeed = curve(n->speed, n->currSpeed, 20.0f, dt);
			if (npcWalkTo(w, n, pv->pos, FRAMES(n->currSpeed), dt) || s_noRoute) {
				n->currSpeed = 0;
				npcAnimate(n, 269, 345, 0.2f, true, dt);
				break;
			}
			closeBehind(w, n);
			npcAnimate(n, fmaxf(fminf(n->frame, 358), 346), 393, n->currSpeed * 38, true, dt);
			if (n->state3 == 0 && !sfxPlaying(n->chan2)) {
				say049(n, "scp/049/searching%d", rand() % 30 ? 1 + rand() % 6 : 7);
				n->state3 = 1;
			}
			if (rand() % 600 == 0 && !sfxPlaying(n->chan2)) n->state3 = 0;
			if (n->state3 > 1) n->state3 = 1;
		}
		if (n->currSpeed > 0.005f && (crossed(n, 361) || crossed(n, 377) || crossed(n, 431) || crossed(n, 447)))
			playRand3D("scp/049/step%d", 1, 3, n->pos, 8.0f);
		break;
	}
	case 3: carry049(n, pv, dt); break;
	case 4:
		if (dist < 8.0f) {
			npcAnimate(n, 18, 19, 0.05f, true, dt);
			npcFace(n, pv->pos, 70 / 45.0f, dt);
			n->lastSeen = 1;
		} else if (dist > HIDE_DISTANCE * 0.8f && n->lastSeen > 0) {
			int gx, gy;
			worldCell(n->pos, &gx, &gy);
			n->pos[0] = gx * 8.0f;
			n->pos[1] = 0;
			n->pos[2] = -gy * 8.0f;
			n->state = 2;
			n->lastSeen = 0;
			n->placed = false;
		}
		break;
	}
	return NULL;
}

#include "npc_more.inc"
#include "npc_mtf.inc"

void npcGuardLook(Npc* n, const float at[3], bool aim, float dt)
{
	enum { CHEST = 22, NECK = 42 };
	float dx = at[0] - n->pos[0], dy = at[1] - n->pos[1] - 0.85f, dz = at[2] - n->pos[2];
	float yaw = aim ? 0 : fmaxf(-60, fminf(60, remainderf(atan2f(-dx, -dz) / DEG2RAD - n->yaw, 360)));
	n->skin.turn = aim ? CHEST : NECK;
	n->skin.turnYaw = curve(yaw, n->skin.turnYaw, 10, dt);
	n->skin.turnPitch = fmaxf(-60, fminf(60, atan2f(dy, hypotf(dx, dz)) / DEG2RAD));
}

bool npcGuardAim(World* w, Npc* n, const float at[3], bool always, float out[3], float dt)
{
	float f = n->frame;
	if (f < 39 || (f > 76 && f < 245) || (f > 248 && f < 302) || f > 344) {
		if (f < 345) n->frame = 345;
		npcAnimate(n, 345, 357, 0.2f, false, dt);
		if (n->frame >= 356) n->frame = 302;
		return false;
	}
	npcGuardLook(n, at, true, dt);
	float dx = at[0] - n->pos[0], dz = at[2] - n->pos[2], yaw = n->yaw * DEG2RAD;
	n->yaw += remainderf(atan2f(-dx, -dz) / DEG2RAD - n->yaw, 360) * fminf(1, FRAMES(dt) / 10);
	out[0] = n->pos[0] + cosf(yaw) * 0.063f - sinf(yaw) * 0.545f;
	out[1] = n->pos[1] + 0.849f;
	out[2] = n->pos[2] - sinf(yaw) * 0.063f - cosf(yaw) * 0.545f;
	n->reload = fmaxf(n->reload - FRAMES(dt), 0);
	bool fire = n->reload <= 0 && (always || worldLineOfSight(w, out, at));
	if (fire) {
		sfxPlay3D("general/gunshot", n->pos, 35, 1);
		n->reload = 7;
	}
	if (n->reload > 0) npcAnimate(n, 245, 248, 0.35f, true, dt);
	else npcAnimate(n, 302, 344, 0.35f, true, dt);
	return fire;
}

static void updateHuman(World* w, Npc* n, float dt)
{
	if (n->dead) {
		n->frame = n->type == NPC_CLASSD ? 19 : n->type == NPC_CLERK ? 60 : 286;
		return;
	}
	if (n->scripted) return;
	(void)w;
	if (n->type == NPC_GUARD) npcAnimate(n, 77, 201, 0.2f, true, dt);
	else npcAnimate(n, 210, 235, 0.1f, true, dt);
}

static void afterDeath(World* w, Npc* n, const PlayerView* pv, float dt)
{
	if (n->type == NPC_049 && n->state == 3) carry049(n, pv, dt);
	else if (n->type == NPC_096 && n->state == 4) npcAnimate(n, fminf(27, n->frame), 193, 0.5f, true, dt);
	else if (n->type == NPC_106 && n->state == S106_CHASE) npcAnimate(n, 334, 494, 0.3f, true, dt);
	else if (n->type == NPC_939 && n->state == 3) npcAnimate(n, n->frame < 68 ? 18 : 464, n->frame < 68 ? 68 : 473, 0.5f, false, dt);
	else if (n->type == NPC_ZOMBIE && n->state == 3 && n->frame < 132) npcAnimate(n, n->frame < 66 ? 2 : 66, 132, 0.7f, false, dt);
	else if (n->type == NPC_ZOMBIE && n->state >= 2) npcAnimate(n, 778, 926, 0.1f, true, dt);
	else if (n->type == NPC_SURGEON && n->state == 3 && n->frame < 164) npcAnimate(n, 126, 165, 0.4f, false, dt);
	else if (n->type == NPC_SURGEON && n->state >= 2) npcAnimate(n, 323, 344, 0.2f, true, dt);
	else if (n->type == NPC_GUARD || n->type == NPC_CLASSD || n->type == NPC_CLERK) updateHuman(w, n, dt);
}

void npcsSpawnFacility(const World* w, const float playerPos[3])
{
	int pgx, pgy;
	worldCell(playerPos, &pgx, &pgy);

	int i = npcSpawn(NPC_106, (float[3]){ 0, -30, 0 }, 0);
	if (npcGet(i)) {
		npcGet(i)->state = S106_WAIT;
		npcGet(i)->timer = 70 * 60 * (12 + rand() % 6);
		npcGet(i)->hidden = true;
	}

	int r049 = -1, r096 = -1, best096 = -1;
	for (int r = 0; r < w->map.nrooms; r++) {
		const MapRoomPlacement* mr = &w->map.rooms[r];
		if (mr->offGrid) continue;
		if (strcmp(w->tpl[mr->tpl].info.name, "room049") == 0) r049 = r;
		int d = abs(mr->gx - pgx) + abs(mr->gy - pgy);
		if (mr->zone == 2 && w->tpl[mr->tpl].info.shape == ROOM2 && d > best096 && r != r049) {
			best096 = d;
			r096 = r;
		}
	}

	bool chamber = r049 >= 0;
	if (r049 < 0) {
		for (int r = 0; r < w->map.nrooms && r049 < 0; r++)
			if (w->map.rooms[r].zone == 2 && r != r096 && !w->map.rooms[r].offGrid) r049 = r;
	}
	if (r049 >= 0 && !chamber) {
		float p[3] = { w->map.rooms[r049].gx * 8.0f, 0, -w->map.rooms[r049].gy * 8.0f };
		int k = npcSpawn(NPC_049, p, 0);
		if (npcGet(k)) {
			npcGet(k)->state = 1;
			npcGet(k)->frame = 37;
		}
	}

	for (int r = 0; r < w->map.nrooms; r++) {
		const char* name = w->tpl[w->map.rooms[r].tpl].info.name;
		if (strcmp(name, "room3storage") == 0)
			for (int k = 0; k < 3; k++) {
				float at[3];
				if (!eventsRoomObject(w, r, k == 0 ? 4 : k == 1 ? 9 : 13, at)) continue;
				Npc* dog = npcGet(npcSpawn(NPC_939, at, 0));
				if (!dog) continue;
				dog->target = k;
				dog->state = 66;
				npcSnapToFloor(w, dog);
			}
		if (strcmp(name, "room966") == 0)
			for (int k = 0; k < 2; k++) {
				float l[3] = { k ? 0.0f : 0.25f, 0, k ? 2.0f : -2.5f }, wp[3];
				worldRoomToWorld(w, r, l, wp);
				Npc* m = npcGet(npcSpawn(NPC_966, wp, 0));
				if (m) m->state = 0;
			}
	}

	bool pj = false;
	for (int r = 0; r < w->map.nrooms; r++)
		if (strcmp(w->tpl[w->map.rooms[r].tpl].info.name, "roompj") == 0) pj = true;
	Npc* moth = pj ? NULL : npcGet(npcSpawn(NPC_372, playerPos, 0));
	if (moth) {
		moth->hidden = true;
		moth->timer = 70 * 60;
	}

	bool servers = false;
	for (int r = 0; r < w->map.nrooms; r++)
		if (strcmp(w->tpl[w->map.rooms[r].tpl].info.name, "room2servers") == 0) servers = true;
	if (r096 >= 0 && !servers) {
		float p[3] = { w->map.rooms[r096].gx * 8.0f, 0, -w->map.rooms[r096].gy * 8.0f };
		int k = npcSpawn(NPC_096, p, (float)(rand() % 360));
		if (npcGet(k)) npcGet(k)->frame = 936;
	}
}

const char* npcsUpdate(World* w, const PlayerView* pv, float dt)
{
	s_musicOverride = NULL;
	const char* death = NULL;
	for (int i = 0; i < MAX_NPCS; i++) {
		Npc* n = &s_npcs[i];
		if (!n->active) continue;
		n->skin.turn = 0;
		const char* d = NULL;
		if (!n->placed && !n->scripted && (n->type == NPC_049 || n->type == NPC_096 || n->type == NPC_SURGEON)) {
			int room = roomOf(w, n->pos);
			NavGrid* nav = navFor(w, room, n->pos[1]);
			if (nav) {
				float l[3], out[3];
				worldWorldToRoom(w, room, n->pos, l);
				if (navNearest(nav, l, out)) worldRoomToWorld(w, room, out, n->pos);
				n->placed = true;
			}
		}
		if (pv->dead) {
			if (!n->scripted) afterDeath(w, n, pv, dt);
			continue;
		}
		switch (n->type) {
		case NPC_106: d = n->scripted ? NULL : update106(w, n, pv, dt); break;
		case NPC_096: d = n->scripted ? NULL : update096(w, n, pv, dt); break;
		case NPC_049: d = n->scripted ? NULL : update049(w, n, pv, dt); break;
		case NPC_939: d = n->scripted ? NULL : update939(w, n, pv, dt); break;
		case NPC_966: d = n->scripted ? NULL : update966(w, n, pv, dt); break;
		case NPC_ZOMBIE: d = n->scripted ? NULL : updateZombie(w, n, pv, dt); break;
		case NPC_SURGEON: d = n->scripted ? NULL : update008(w, n, pv, dt); break;
		case NPC_MTF: d = n->scripted ? NULL : updateMTF(w, n, pv, dt); break;
		case NPC_066: d = update066(w, n, pv, dt); break;
		case NPC_APACHE: d = updateApache(w, n, pv, dt); break;
		case NPC_372: d = update372(w, n, pv, dt); break;
		case NPC_5131: d = update5131(w, n, pv, dt); break;
		case NPC_1048A: d = n->scripted ? NULL : update1048a(w, n, pv, dt); break;
		case NPC_TENTACLE: d = updateTentacle(w, n, pv, dt); break;
		case NPC_860:
		case NPC_1499: break;
		default: updateHuman(w, n, dt); break;
		}
		if (d && !death) death = d;
	}
	return death;
}

const char* npcsMusicOverride(void) { return s_musicOverride; }

void npcsDraw(const World* w, const C3D_Mtx* view, int uLoc, C3D_Tex* white, const float cam[3], float viewDist)
{
	for (int i = 0; i < MAX_NPCS; i++) {
		Npc* n = &s_npcs[i];
		if (n->active && n->type == NPC_APACHE) {
			lightsTint(w, n->pos);
			drawApache(n, view, uLoc, white);
			continue;
		}
		if (!n->active || n->hidden || !n->skin.model) continue;
		if (distXZ(n->pos, cam) > viewDist + 1.5f || fabsf(n->pos[1] - cam[1]) > 5.0f) continue;
		skinPose(&n->skin, n->frame);
		lightsTint(w, n->pos);
		skinDraw(&n->skin, n->pos[0], n->pos[1], n->pos[2], n->yaw + s_yawOffset[n->type], view, uLoc, white);
		if (n->type != NPC_5131) continue;
		float shake = frand(-1, 1);
		C3D_BlendingColor(0x99000000);
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_ALPHA, GPU_ONE_MINUS_CONSTANT_ALPHA, GPU_ONE, GPU_ZERO);
		skinDraw(&n->skin, n->pos[0] + n->enemy[0] * shake, n->pos[1], n->pos[2] + n->enemy[2] * shake, n->yaw + s_yawOffset[n->type], view, uLoc, white);
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	}
	roomSetTint(NULL);
}

int npcDebugNext(const World* w, float pos[3], float* yaw, bool first)
{

	static const NpcType order[] = { NPC_939, NPC_966, NPC_066, NPC_106, NPC_096, NPC_049, NPC_MTF, NPC_GUARD, NPC_CLASSD, NPC_5131 };
	const int norder = (int)(sizeof(order) / sizeof(order[0]));
	static int step = -1;
	if (first) step = -1;
	for (int k = 0; k < norder; k++) {
		step = (step + 1) % norder;
		for (int i = 0; i < MAX_NPCS; i++) {
			Npc* n = &s_npcs[i];
			if (!n->active || n->dead || n->type != order[step]) continue;
			if (n->type == NPC_106 && n->state == S106_WAIT) {
				n->timer = 0;
				return NPC_106;
			}

			float head[3] = { n->pos[0], n->pos[1] + 1.0f, n->pos[2] };
			bool found = false;
			for (int dir = 0; dir < 8 && !found; dir++) {
				float f = (n->yaw + dir * 45.0f * (dir % 2 ? 1 : -1) * ((dir + 1) / 2) / (dir ? (float)((dir + 1) / 2) : 1)) * DEG2RAD;
				float c[3] = { n->pos[0] - sinf(f) * 2.5f, n->pos[1] + 0.35f, n->pos[2] - cosf(f) * 2.5f };
				float probe[3] = { c[0], c[1] + 0.5f, c[2] };
				float fy = worldRayDown(w, probe, 2.0f);
				float eye[3] = { c[0], c[1] + 0.6f, c[2] };
				if (isfinite(fy) && worldLineOfSight(w, eye, head)) {
					memcpy(pos, c, sizeof(c));
					found = true;
				}
			}
			if (!found) {
				float f = n->yaw * DEG2RAD;
				pos[0] = n->pos[0] - sinf(f) * 2.5f;
				pos[2] = n->pos[2] - cosf(f) * 2.5f;
				pos[1] = n->pos[1] + 0.35f;
			}
			*yaw = atan2f(n->pos[0] - pos[0], -(n->pos[2] - pos[2])) / DEG2RAD;
			return n->type;
		}
	}
	return -1;
}

void npcDebugInfo(const float pos[3], char* out, int size)
{
	static const char* names[NPC_TYPES] = { "106", "049", "096", "grd", "cD", "mtf", "939", "966",
	                                         "zmb", "008", "066", "372", "513", "1048", "035", "860", "1499", "tent", "clrk", "bear", "nazi", "205a", "205b", "205c", "205d", "apch", "bear" };
	int best = -1;
	float bd = 1e9f;
	for (int i = 0; i < MAX_NPCS; i++) {
		Npc* n = &s_npcs[i];
		if (!n->active || n->dead) continue;
		float d = dist3(n->pos, pos);
		if (d < bd) {
			bd = d;
			best = i;
		}
	}
	if (best < 0) {
		snprintf(out, size, "no npc");
		return;
	}
	Npc* n = &s_npcs[best];
	snprintf(out, size, "%s s%d f%.0f d%.1f%s", names[n->type], n->state, n->frame, bd, n->hidden ? " hid" : "");
}

typedef struct {
	int type;
	float pos[3], yaw, frame, speed, currSpeed;
	int state;
	float state2, state3, timer, lastSeen;
	bool hidden, scripted, dead;
	int slot, look, target;
} NpcSave;

void npcsSave(FILE* f)
{
	int n = 0;
	for (int i = 0; i < MAX_NPCS; i++) n += s_npcs[i].active;
	fwrite(&n, sizeof(n), 1, f);
	for (int i = 0; i < MAX_NPCS; i++) {
		const Npc* p = &s_npcs[i];
		if (!p->active) continue;
		NpcSave v = { p->type, { p->pos[0], p->pos[1], p->pos[2] }, p->yaw, p->frame, p->speed, p->currSpeed, p->state,
		              p->state2, p->state3, p->timer, p->lastSeen, p->hidden, p->scripted, p->dead, i, p->look, p->target };
		fwrite(&v, sizeof(v), 1, f);
	}
	fwrite(&s_106Reload, sizeof(s_106Reload), 1, f);
	fwrite(&s_mtf, sizeof(s_mtf), 1, f);
}

bool npcsRestore(FILE* f)
{
	int n;
	if (fread(&n, sizeof(n), 1, f) != 1 || n < 0 || n > MAX_NPCS) return false;
	for (int k = 0; k < n; k++) {
		NpcSave v;
		if (fread(&v, sizeof(v), 1, f) != 1) return false;
		if (v.slot < 0 || v.slot >= MAX_NPCS || v.type < 0 || v.type >= NPC_TYPES) return false;
		Npc* p = &s_npcs[spawnAt(v.slot, (NpcType)v.type, v.pos, v.yaw)];
		npcSetLook(p, v.look);
		p->target = v.target;
		p->frame = v.frame;
		p->speed = v.speed;
		p->currSpeed = v.currSpeed;
		p->state = v.state;
		p->state2 = v.state2;
		p->state3 = v.state3;
		p->timer = v.timer;
		p->lastSeen = v.lastSeen;
		p->hidden = v.hidden;
		p->scripted = v.scripted;
		p->dead = v.dead;
		p->placed = true;
	}
	fread(&s_106Reload, sizeof(s_106Reload), 1, f);
	return fread(&s_mtf, sizeof(s_mtf), 1, f) == 1;
}

void npcsSpawn5131(const float playerPos[3])
{
	if (npcFind(NPC_5131)) return;
	Npc* n = npcGet(npcSpawn(NPC_5131, playerPos, 0));
	if (n) {
		n->hidden = true;
		n->timer = 70 * 10;
	}
}
