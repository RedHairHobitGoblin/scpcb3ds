#include "npc173.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "audio.h"
#include "body.h"
#include "console.h"
#include "npc.h"

#define DEG2RAD ((float)M_PI / 180.0f)
#define SPEED (38.0f / 100.0f * 70.0f)
#define KILL_DIST 0.65f
#define SEE_DIST 10.0f
#define STEP 0.2f
#define HIDE_DISTANCE 15.0f
#define HEIGHT 1.16f

static Room s_mesh, s_box;
static bool s_meshOk, s_boxOk, s_pumpkin;
static C3D_Tex* s_faces[2];

static struct {
	bool active;
	float pos[3];
	float yaw;
	float lastSeenTime;
	float lastDist;
	float soundVol;
	int dragChan;
	bool seen;
	float dist;
	float waitDoor;
	float time;
	int idle;
	float freeze;
	float enemy[2];
	bool hunting;
} s;

void npc173Load(void)
{
	s_meshOk = roomLoad(&s_mesh, "romfs:/models/npc173.scr");
	s_boxOk = roomLoad(&s_box, "romfs:/models/173box.scr");
	s.dragChan = -1;
	s_faces[0] = roomAcquireTexture("173texture", false);
	s_faces[1] = roomAcquireTexture("173h", false);
	time_t now = time(NULL);
	const struct tm* d = localtime(&now);
	npc173Halloween(d && d->tm_mon == 9 && d->tm_mday == 31);
}

void npc173Halloween(bool on)
{
	for (int i = 0; s_faces[0] && s_faces[1] && i < s_mesh.ntex; i++)
		if (s_mesh.tex[i] == s_faces[!on]) s_mesh.tex[i] = s_faces[on];
	s_pumpkin = on;
}

bool npc173Pumpkin(void) { return s_pumpkin; }

static float cellX(int gx) { return gx * 8.0f; }
static float cellZ(int gy) { return -gy * 8.0f; }

void npc173Spawn(const World* w, const float playerPos[3])
{
	int pgx, pgy;
	worldCell(playerPos, &pgx, &pgy);
	int best = -1, bestScore = 1 << 30;
	for (int i = 0; i < w->map.nrooms; i++) {
		const MapRoomPlacement* r = &w->map.rooms[i];
		int d = abs(r->gx - pgx) + abs(r->gy - pgy);
		int score = abs(d - 4) * 10 + (r->zone != 1) * 100 + rand() % 5;
		if (score < bestScore) {
			bestScore = score;
			best = i;
		}
	}
	memset(&s, 0, sizeof(s));
	s.dragChan = -1;
	s.lastSeenTime = 1000;
	if (best < 0) return;
	s.active = true;
	s.pos[0] = cellX(w->map.rooms[best].gx);
	s.pos[2] = cellZ(w->map.rooms[best].gy);
	s.pos[1] = 0;
}

static bool canOpen(const Door* d) { return !d->locked && d->keycard == 0 && d->code[0] == 0; }

static bool inView(const PlayerView* pv, const float p[3])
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
	const float margin = 0.45f;
	return fabsf(x) < z * 1.15f + margin && fabsf(y) < z * 0.70f + margin;
}

static bool visibleFrom(const World* w, const float eye[3], const float p[3])
{
	float top[3] = { p[0], p[1] + HEIGHT * 0.85f, p[2] };
	float mid[3] = { p[0], p[1] + HEIGHT * 0.5f, p[2] };
	return worldLineOfSight(w, eye, top) || worldLineOfSight(w, eye, mid);
}

static void openNearDoor(World* w)
{
	for (int i = 0; i < w->ndoors; i++) {
		Door* d = &w->doors[i];
		if (d->open || d->openstate > 0 || !canOpen(d) || fabsf(d->y - s.pos[1]) > 1.5f) continue;
		for (int k = 0; k < 2; k++) {
			if (!d->hasButton[k] || hypotf(d->button[k][0] - s.pos[0], d->button[k][2] - s.pos[2]) >= 0.8f) continue;
			sfxPlay("door/dooropen173", 1.0f);
			worldToggleDoor(w, i);
			return;
		}
	}
}

static void advance(World* w, float dist)
{
	float dx = -sinf(s.yaw * DEG2RAD), dz = -cosf(s.yaw * DEG2RAD);
	for (int i = 0; i < 8 && dist > 0.001f; i++, dist -= STEP) {
		float step = fminf(dist, STEP), c[3] = { s.pos[0] + dx * step, s.pos[1] + 0.5f, s.pos[2] + dz * step };
		worldCollide(w, c);
		float moved = hypotf(c[0] - s.pos[0], c[2] - s.pos[2]);
		s.pos[0] = c[0];
		s.pos[2] = c[2];
		if (moved < step * 0.2f) return;
	}
}

static const char* deathMessage(const char* room)
{
	if (!strcmp(room, "173"))
		return "Subject D-9341. Cause of death: Fatal cervical fracture. According to Security Chief Franklin who was present at SCP-173's containment "
		       "chamber during the breach, the subject was killed by SCP-173 as soon as the disruptions in the electrical network started.";
	if (!strcmp(room, "lockroom") || !strcmp(room, "room2closets") || !strcmp(room, "coffin"))
		return "Subject D-9341. Cause of death: Fatal cervical fracture. The surveillance tapes confirm that the subject was killed by SCP-173.";
	if (!strcmp(room, "room2doors"))
		return "\"If I'm not mistaken, one of the main purposes of these rooms was to stop SCP-173 from moving further in the event of a containment breach. So, who's brilliant idea was it to put A GODDAMN MAN-SIZED VENTILATION DUCT in there?\"";
	return "Subject D-9341. Cause of death: Fatal cervical fracture. Assumed to be attacked by SCP-173.";
}

const char* npc173Update(World* w, const PlayerView* pv, float dt)
{
	if (!s.active || pv->dead || s.idle) {
		if (s.dragChan >= 0) sfxStop(s.dragChan);
		s.dragChan = -1;

		float c[3] = { s.pos[0], s.pos[1] + HEIGHT * 0.5f, s.pos[2] };
		if (s.active && s.idle < 2 && !pv->dead && (pv->eyesClosed || !inView(pv, c)))
			s.yaw = atan2f(-(pv->pos[0] - s.pos[0]), -(pv->pos[2] - s.pos[2])) / DEG2RAD;
		return NULL;
	}
	s.time += dt;
	s.lastSeenTime += dt;
	float dx = pv->pos[0] - s.pos[0], dz = pv->pos[2] - s.pos[2];
	float dist = sqrtf(dx * dx + dz * dz + (pv->pos[1] - s.pos[1]) * (pv->pos[1] - s.pos[1]));
	s.dist = dist;

	float centre[3] = { s.pos[0], s.pos[1] + HEIGHT * 0.5f, s.pos[2] };
	bool sees = dist < SEE_DIST && visibleFrom(w, pv->eye, s.pos);
	s.freeze -= dt;
	bool watched = !g_cheats.noTarget && ((dist < HIDE_DISTANCE && !pv->eyesClosed && inView(pv, centre)) || s.freeze > 0);
	s.seen = watched;
	float oldPos[2] = { s.pos[0], s.pos[2] };

	if (watched) {
		char snd[32];
		g_body.blur = fmaxf(fmaxf(fminf((4 - dist) / 6, 0.9f), 0.1f), g_body.blur);
		g_body.zoom = fmaxf(g_body.zoom, (sinf((float)(osGetTime() % 7200) / 20 * DEG2RAD) + 1) * 15 * fmaxf((3.5f - dist) / 3.5f, 0));
		if (dist < 3.5f && s.lastSeenTime > 60.0f && sees) {
			snprintf(snd, sizeof(snd), "horror/horror%d", 3 + rand() % 2);
			sfxPlay(snd, 1.0f);
			s.lastSeenTime = 0;
		}
		if (dist < 1.5f && rand() % 700 == 0) {
			snprintf(snd, sizeof(snd), "scp/173/rattle%d", 1 + rand() % 3);
			sfxPlay3D(snd, centre, 10.0f, 1.0f);
		}
		if (dist < 1.5f && s.lastDist > 2.0f && sees) {
			static const int stings[5] = { 1, 2, 9, 10, 14 };
			snprintf(snd, sizeof(snd), "horror/horror%d", stings[rand() % 5]);
			sfxPlay(snd, 1.0f);
			g_body.zoom = 40;
			g_body.heartRate = fmaxf(g_body.heartRate, 140);
			g_body.heartVolume = 0.5f;
		}
		s.lastDist = dist;
		s.soundVol = fmaxf(0.0f, s.soundVol - dt * 3.5f);
	} else if (dist > 50) {
		const char* room = worldRoomAt(w, pv->pos);
		if (rand() % 70 == 0 && !w->isolated && strcmp(room, "exit1") && strcmp(room, "gatea")) {
			int found = 0;
			for (int i = 0; i < w->map.nrooms; i++) {
				const MapRoomPlacement* r = &w->map.rooms[i];
				float ax = fabsf(pv->pos[0] - cellX(r->gx)), az = fabsf(pv->pos[2] - cellZ(r->gy));
				if (r->offGrid || ax <= 15 || ax >= 25 || az <= 15 || az >= 25 || rand() % ++found) continue;
				s.pos[0] = cellX(r->gx);
				s.pos[1] = 0;
				s.pos[2] = cellZ(r->gy);
			}
		}
	} else if (dist > HIDE_DISTANCE * 0.8f) {
		if (rand() % 70 == 0 && !w->isolated) npcHopCloser(w, s.pos, pv->pos);
	} else {
		if (rand() % 20 == 0) openNearDoor(w);
		if (g_cheats.noTarget) sees = s.hunting = false;
		if (sees) {
			s.hunting = true;
			s.enemy[0] = pv->pos[0];
			s.enemy[1] = pv->pos[2];
			if (dist < KILL_DIST && !g_cheats.god) {
				char snd[32];
				snprintf(snd, sizeof(snd), "scp/173/necksnap%d", 1 + rand() % 3);
				sfxPlay(snd, 1.0f);
				if (s.dragChan >= 0) sfxStop(s.dragChan);
				s.dragChan = -1;
				return deathMessage(worldRoomAt(w, pv->pos));
			}
		}
		if (s.hunting) {
			float ex = s.enemy[0] - s.pos[0], ez = s.enemy[1] - s.pos[2], left = sqrtf(ex * ex + ez * ez);
			s.yaw = atan2f(-ex, -ez) / DEG2RAD;
			if (sees || left > 0.5f) advance(w, fminf(SPEED * dt, left));
			else s.hunting = false;
			if (!sees && rand() % 500 == 0) s.hunting = false;
		} else {
			if (rand() % 400 == 0) s.yaw = (float)(rand() % 360);
			advance(w, SPEED * dt);
		}
	}

	float probe[3] = { s.pos[0], s.pos[1] + 0.35f, s.pos[2] };
	float fy = worldRayDown(w, probe, 3.0f);
	if (isfinite(fy)) s.pos[1] = fy;

	float moved = sqrtf((s.pos[0] - oldPos[0]) * (s.pos[0] - oldPos[0]) + (s.pos[2] - oldPos[1]) * (s.pos[2] - oldPos[1]));
	float target = fminf(1.0f, moved / fmaxf(dt, 1e-3f) * 2.5f / 70.0f);
	s.soundVol += (target - s.soundVol) * fminf(1.0f, dt * 20.0f);
	if (dist < HIDE_DISTANCE && s.soundVol > 0.02f) sfxLoop3D(&s.dragChan, "scp/173/stonedrag", centre, 10.0f, s.soundVol);
	else if (s.dragChan >= 0) {
		sfxStop(s.dragChan);
		s.dragChan = -1;
	}
	return NULL;
}

void npc173Draw(const C3D_Mtx* view, int uLoc, C3D_Tex* white)
{
	if (!s.active || !s_meshOk) return;

	worldDrawModel(&s_mesh, s.pos[0], s.pos[1], s.pos[2], s.yaw + 180, view, uLoc, white);
	if (s.idle >= 2 && s_boxOk) worldDrawModel(&s_box, s.pos[0], s.pos[1], s.pos[2], s.yaw + 180, view, uLoc, white);
}

bool npc173Seen(void) { return s.seen; }
float npc173Distance(void) { return s.active ? s.dist : 1e9f; }

void npc173Place(const float pos[3], float yaw)
{
	s.active = true;
	memcpy(s.pos, pos, sizeof(s.pos));
	s.yaw = yaw;
	s.hunting = false;
}

void npc173SetIdle(int idle) { s.idle = idle; }

int npc173State(void) { return s.active ? s.idle : 3; }

bool npc173Moving(void) { return s.active && s.soundVol > 0.02f; }

void npc173Freeze(float seconds) { s.freeze = seconds; }

void npc173Follow(const float target[3])
{
	float dx = target[0] - s.pos[0], dz = target[2] - s.pos[2], d = sqrtf(dx * dx + dz * dz);
	if (d < 0.9f) return;
	s.yaw = atan2f(-dx, -dz) / DEG2RAD;
	float step = d > 6 ? d - 0.9f : fminf(d - 0.9f, 0.05f);
	s.pos[0] += dx / d * step;
	s.pos[2] += dz / d * step;
	s.pos[1] = target[1];
}

void npc173GetPos(float out[3]) { memcpy(out, s.pos, sizeof(s.pos)); }

bool npc173IsIdle(void) { return s.idle; }

void npc173Save(FILE* f)
{
	fwrite(&s.active, sizeof(s.active), 1, f);
	fwrite(s.pos, sizeof(s.pos), 1, f);
	fwrite(&s.yaw, sizeof(s.yaw), 1, f);
	fwrite(&s.idle, sizeof(s.idle), 1, f);
}

void npc173Restore(FILE* f)
{
	fread(&s.active, sizeof(s.active), 1, f);
	fread(s.pos, sizeof(s.pos), 1, f);
	fread(&s.yaw, sizeof(s.yaw), 1, f);
	fread(&s.idle, sizeof(s.idle), 1, f);
	s.hunting = false;
	s.dragChan = -1;
}
