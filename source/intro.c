#include "intro.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "body.h"
#include "difficulty.h"
#include "events.h"
#include "fx.h"
#include "hud.h"
#include "items.h"
#include "npc.h"
#include "npc173.h"

#define RS (8.0f / 2048.0f)
#define DEG2RAD ((float)M_PI / 180.0f)

enum { BALCONY, SUBJECT1, SUBJECT2, ULGRIN, SECOND, RADIO, FRANKLIN, DESK, ESCORT1, ESCORTED, ESCORT2, CAST };

static struct {
	bool running;
	float t3, t;
	int npc[CAST], voice[CAST];
	int phase[CAST];
	float stray;
	int warned;
	bool lost, shooting, asked, opened, gas, see173, alerted, deskTalk, byTheWay, offer;
	char pa[8][32];
	int npa, paAt, paChan, paDone;
	int chan, amb, music;
} I;

static bool s_debugFollow;

bool introRunning(void) { return I.running; }
bool introHover(void) { return I.running && I.offer; }
const char* introMusic(void) { return I.t3 > 0 ? "music/intro" : "music/the dread"; }

static float clamp01(float v) { return fmaxf(fminf(v, 1), 0); }
static float curve(float to, float now, float smooth, float f) { return now + (to - now) * fminf(1, f / smooth); }

static void at(const World* w, float x, float y, float z, float out[3])
{
	float local[3] = { x * RS, y * RS, -z * RS };
	worldRoomToWorld(w, w->introRoom, local, out);
}

static void localOf(const World* w, const float p[3], float out[3])
{
	worldWorldToRoom(w, w->introRoom, p, out);
	out[0] /= RS;
	out[1] /= RS;
	out[2] /= -RS;
}

static float distXZ(const float a[3], const float b[3]) { return hypotf(a[0] - b[0], a[2] - b[2]); }
static float yawTo(const float from[3], const float to[3]) { return atan2f(-(to[0] - from[0]), -(to[2] - from[2])) / DEG2RAD; }
static Npc* cast(int k) { return npcGet(I.npc[k]); }

static float apart(int k, const float p[3])
{
	Npc* n = cast(k);
	return n ? distXZ(n->pos, p) : 1e9f;
}

static void turn(Npc* n, const float to[3], float smooth, float f)
{
	n->yaw += remainderf(yawTo(n->pos, to) - n->yaw, 360) * fminf(1, f / smooth);
}

static void say(int k, const char* snd, float range)
{
	Npc* n = cast(k);
	sfxStop(I.voice[k]);
	I.voice[k] = -1;
	if (!n) return;
	float p[3] = { n->pos[0], n->pos[1] + 1, n->pos[2] };
	I.voice[k] = sfxPlay3D(snd, p, range, 1);
}

static void sayOne(int k, const char* fmt, int variants, float range)
{
	char s[64];
	snprintf(s, sizeof(s), fmt, 1 + rand() % variants);
	say(k, s, range);
}

static void franklin(const char* line)
{
	char s[64];
	snprintf(s, sizeof(s), "room/intro/scientist/franklin/%s", line);
	sfxStop(I.voice[FRANKLIN]);
	I.voice[FRANKLIN] = sfxPlay(s, 1);
}

static void place(World* w, int k, NpcType type, float x, float y, float z, float yaw)
{
	float p[3];
	at(w, x, y, z, p);
	I.npc[k] = npcSpawn(type, p, yaw);
	Npc* n = cast(k);
	if (!n) return;
	n->scripted = true;
	n->frame = type == NPC_GUARD ? 77 : 210;
	if (k != FRANKLIN && k != DESK && k != BALCONY) npcSnapToFloor(w, n);
}

static void idle(Npc* n, float dt)
{
	if (!n || n->dead) return;
	n->currSpeed = curve(0, n->currSpeed, 5, dt * 70);
	if (n->type == NPC_GUARD) npcAnimate(n, 77, 201, 0.2f, true, dt);
	else npcAnimate(n, 210, 235, 0.1f, true, dt);
}

static void stride(Npc* n, float dt)
{
	if (n->type == NPC_GUARD) npcAnimate(n, 1, 38, n->currSpeed * 40, true, dt);
	else npcAnimate(n, 236, 260, n->currSpeed * 18, true, dt);
}

static void march(World* w, Npc* n, float speed, float dt)
{
	n->currSpeed = curve(speed, n->currSpeed, 20, dt * 70);
	stride(n, dt);
	n->pos[0] -= sinf(n->yaw * DEG2RAD) * n->currSpeed * dt * 70;
	n->pos[2] -= cosf(n->yaw * DEG2RAD) * n->currSpeed * dt * 70;
	npcSnapToFloor(w, n);
}

static bool walk(World* w, int k, const float to[3], float speed, float dt)
{
	Npc* n = cast(k);
	if (!n || n->dead) return true;
	n->currSpeed = curve(speed, n->currSpeed, 20, dt * 70);
	bool there = npcWalkTo(w, n, to, n->currSpeed * 70, dt);
	int d = npcBlockedDoor();
	if (d >= 0) {
		if (w->doors[d].roomDoor != 1) worldSetDoor(w, d, true, true);
		idle(n, dt);
		return false;
	}
	if (there) idle(n, dt);
	else stride(n, dt);
	return there;
}

static void door(World* w, int k, bool open) { worldSetDoor(w, worldRoomDoor(w, w->introRoom, k), open, true); }

void introStart(World* w, IntroPlayer* p)
{
	memset(&I, 0, sizeof(I));
	for (int k = 0; k < CAST; k++) I.npc[k] = I.voice[k] = -1;
	I.paChan = I.chan = I.amb = I.music = -1;
	if (w->introRoom < 0) return;
	I.running = true;
	I.t3 = 1;
	npcsReset();

	at(w, -4248, 0, 8, p->pos);
	p->pos[1] = 0.302f;
	*p->yaw = 0;
	*p->pitch = 70;
	*p->frozen = true;
	*p->blinkTimer = 455;

	place(w, ULGRIN, NPC_GUARD, -4096 + (rand() % 154 - 77), 77, 860 + rand() % 37, 180);
	place(w, SECOND, NPC_GUARD, -3840, 77, 768, 135);
	place(w, RADIO, NPC_GUARD, -8288, 77, 1096, 180);
	place(w, FRANKLIN, NPC_CLASSD, -3712, -385, -2208, 0);
	place(w, DESK, NPC_CLASSD, -3361, -397, -2165, 180);
	place(w, ESCORT1, NPC_GUARD, -3800, 256, -3900, 90);
	place(w, ESCORTED, NPC_CLASSD, -4000, 281, -3900, 90);
	place(w, ESCORT2, NPC_GUARD, -4200, 256, -3900, 90);
	npcSetLook(cast(FRANKLIN), LOOK_SCIENTIST2);
	npcSetLook(cast(DESK), LOOK_SCIENTIST);
	npcSetLook(cast(ESCORTED), LOOK_CLASSD3);
	if (cast(DESK)) cast(DESK)->frame = 182;

	float pos[3];
	at(w, 1472, 0, 912, pos);
	npc173Place(pos, 0);
	npc173SetIdle(true);
	sfxPlay("room/intro/light2", 1);
	g_body.blurTimer = 500;
}

static void wake(World* w, IntroPlayer* p, float f)
{
	float before = I.t3;
	if (I.t3 < 3) I.t3 += f / 100;
	else if (I.t3 < 15 || I.t3 >= 50) I.t3 += f / 30;
	float t = I.t3;
	if (before < 15) {
		if (t >= 14) {
			I.t3 = 15;
			g_body.eyeUp = g_body.eyeRoll = 0;
			*p->pitch = 0;
			*p->frozen = false;
			hudMessage("Pick up the paper on the desk.", 7);
			return;
		}
		if (before < 12 && t >= 12) sfxPlay("step/step1", 0.3f);
		g_body.lightFlash = fmaxf(0.9f - t / 2, 0);
		float sit = clamp01((t - 3) / 5), stand = clamp01((t - 10) / 4);
		at(w, -4248 + 176 * stand, 0, 8 + 96 * sit, p->pos);
		p->pos[1] = 0.302f;
		float lying = 136 * RS + 0.2f * sit, up = p->eye[1];
		g_body.eyeUp = lying + (up - lying) * stand - up;
		g_body.eyeRoll = sinf(t * 25.7f * DEG2RAD) * 8;
		*p->pitch = 70 - 70 * sit - sinf(t * 12.857f * DEG2RAD) * 5;
		*p->yaw = 60 * stand;
	} else if (t < 40 && g_items.inv[0] >= 0) {
		hudMessage("Tap the paper on the touch screen to hold it, tap it twice to read it.", 7);
		I.t3 = 40;
	}
	if (I.t3 >= 15 && p->holding) I.t3 += f / 5;
}

static void cell(World* w, IntroPlayer* p, float f)
{
	if (!I.opened) {
		if (!I.asked) {
			say(ULGRIN, "room/intro/guard/ulgrin/beforedooropen", 10);
			I.asked = true;
		} else if (!sfxPlaying(I.voice[ULGRIN])) {
			say(ULGRIN, "room/intro/guard/ulgrin/exitcell", 10);
			door(w, 6, true);
			I.opened = true;
		}
		return;
	}
	float before = I.t3, start[3], l[3];
	I.t3 = fminf(I.t3 + f / 4, 699);
	at(w, -4096, 0, 192, start);
	if (distXZ(p->pos, start) > 1.5f) {
		if (I.t3 > 250) {
			sayOne(ULGRIN, "room/intro/guard/ulgrin/escort%d", 2, 10);
			I.t3 = 710;
		}
		return;
	}
	if (before < 350 && I.t3 >= 350) sayOne(ULGRIN, "room/intro/guard/ulgrin/exitcellrefuse%d", 2, 10);
	else if (before < 550 && I.t3 >= 550) sayOne(ULGRIN, "room/intro/guard/ulgrin/cellgas%d", 2, 10);
	else if (I.t3 > 630) {
		localOf(w, p->pos, l);
		if (l[2] > 490) at(w, l[0], l[1], 490, p->pos);
		if (!I.gas) {
			I.gas = true;
			door(w, 6, false);
			for (int k = 0; k < 2; k++) {
				float vent[3];
				at(w, -4000 - 192 * k, 373, 204, vent);
				fxGas(vent, GAS_CELL);
			}
		}
		g_body.eyeIrritation = fmaxf(g_body.eyeIrritation + f * 4, 1);
	}
}

static void paAdd(const char* fmt, const char* who, int n)
{
	if (who) snprintf(I.pa[I.npa++], sizeof(I.pa[0]), fmt, who, n);
	else snprintf(I.pa[I.npa++], sizeof(I.pa[0]), fmt, n);
}

static void paWrite(void)
{
	static const char* who[3] = { "crew", "scientist", "security" };
	static const int subjects[3] = { 6, 20, 6 }, orders[3] = { 7, 8, 6 };
	paAdd("on", NULL, 0);
	if (rand() % 3 == 0) {
		paAdd("scripted/scripted%d", NULL, 1 + rand() % 5);
	} else {
		int k = rand() % 3;
		paAdd("1/attention%d", NULL, 1 + rand() % 2);
		paAdd("2/%s%d", who[k], rand() % subjects[k]);
		if (k == 1 && rand() % 2) {
			paAdd("3/callonline", NULL, 0);
			paAdd("numbers/%d", NULL, 1 + rand() % 9);
			if (rand() % 2) paAdd("numbers/%d", NULL, 1 + rand() % 9);
		} else {
			paAdd("3/report%d", NULL, rand() % 2);
			paAdd("4/%s%d", who[k], rand() % orders[k]);
			if (rand() % 2) paAdd("5/%s%d", who[k], k == 0 ? rand() % 7 : k == 1 ? 0 : 1 + rand() % 2);
		}
	}
	paAdd("off", NULL, 0);
}

static void announcements(void)
{
	if (!I.npa || I.paDone || sfxPlaying(I.paChan)) return;
	char s[64];
	snprintf(s, sizeof(s), "room/intro/pa/%s", I.pa[I.paAt++]);
	I.paChan = sfxPlay(s, 1);
	if (I.paAt < I.npa) return;
	I.paDone = true;
	int c = 1 + rand() % 5;
	snprintf(s, sizeof(s), "room/intro/guard/conversation%da", c);
	say(ULGRIN, s, 10);
	snprintf(s, sizeof(s), "room/intro/guard/conversation%db", c);
	say(SECOND, s, 10);
}

static void bystanders(World* w, IntroPlayer* p, float dt)
{
	float spot[3], l[3], f = dt * 70;
	Npc* s = cast(FRANKLIN);
	if (s) {
		int office = worldRoomDoor(w, w->introRoom, 7);
		localOf(w, s->pos, l);
		at(w, -3328, 0, -1232, spot);
		if (!I.phase[FRANKLIN]) {
			idle(s, dt);
			if (office >= 0 && w->doors[office].open && distXZ(p->pos, spot) < 5) {
				I.phase[FRANKLIN] = 1;
				if (I.paDone) {
					char line[56];
					snprintf(line, sizeof(line), "room/intro/pa/scripted/announcement%d", 1 + rand() % 7);
					sfxPlay(line, 1);
				}
			}
		} else {
			march(w, s, 0.015f, dt);
			if (l[2] > -64) {
				s->yaw += remainderf(90 - s->yaw, 360) * fminf(1, f / 15);
				door(w, 7, false);
				if (office >= 0 && w->doors[office].openstate < 1) I.phase[FRANKLIN] = 0;
			}
		}
	}
	s = cast(DESK);
	if (s) {
		s->yaw = 180 + sinf(p->pos[0] + I.stray) * 3;
		s->frame = 182;
		if (I.phase[FRANKLIN] && !I.deskTalk) {
			I.deskTalk = true;
			say(DESK, "room/intro/scientist/conversation", 7);
		}
	}
	at(w, -6688, 0, -1252, spot);
	if (!I.phase[ESCORT1] && distXZ(p->pos, spot) < 2.5f) I.phase[ESCORT1] = 1;
	for (int k = ESCORT1; k <= ESCORT2; k++) {
		if (!(s = cast(k))) continue;
		localOf(w, s->pos, l);
		if (k == ESCORT1 && l[0] < -7100) I.phase[ESCORT1] = 2;
		if (I.phase[ESCORT1] == 1) march(w, s, s->speed * 0.7f, dt);
		else idle(s, dt);
	}
}

static const char* chase(World* w, IntroPlayer* p, int k, float dt)
{
	Npc* n = cast(k);
	if (!n) return NULL;
	float head[3] = { n->pos[0], n->pos[1] + 0.8f, n->pos[2] }, from[3];
	if (distXZ(n->pos, p->pos) < 11 && worldLineOfSight(w, head, p->eye)) {
		if (npcGuardAim(w, n, p->eye, true, from, dt) && bodyShoot(w, from, 1, false)) {
			sfxPlay("room/intro/guard/ulgrin/escortterminated", 1);
			return "";
		}
		return NULL;
	}
	n->currSpeed = curve(n->speed * 0.7f, n->currSpeed, 20, dt * 70);
	npcAnimate(n, 39, 76, n->currSpeed * 40, true, dt);
	npcWalkTo(w, n, p->pos, n->currSpeed * 70, dt);
	return NULL;
}

static void follow(World* w, int k, const float target[3], float dt)
{
	Npc* n = cast(k);
	if (!n) return;
	float d = distXZ(n->pos, target);
	if (d > 2 || d < 1) {
		if (d > 2) walk(w, k, target, n->speed * 0.75f, dt);
		else idle(n, dt);
	} else {
		idle(n, dt);
	}
	turn(n, target, 20, dt * 70);
}

static const char* escort(World* w, IntroPlayer* p, float dt)
{
	float f = dt * 70, l[3], goal[3], hall[3];
	Npc *u = cast(ULGRIN), *s = cast(SECOND), *g = cast(RADIO);
	if (!u || !s) return NULL;
	if (s_debugFollow) {
		p->pos[0] = u->pos[0] + sinf(u->yaw * DEG2RAD) * 2;
		p->pos[1] = u->pos[1] + 0.3f;
		p->pos[2] = u->pos[2] + cosf(u->yaw * DEG2RAD) * 2;
		*p->yaw = -u->yaw;
	}
	localOf(w, p->pos, l);
	if (l[0] < -5376 && !I.npa) paWrite();
	announcements();
	bystanders(w, p, dt);

	float d = distXZ(u->pos, p->pos);
	if (g && !I.shooting) {
		if (distXZ(u->pos, g->pos) > 5 && distXZ(s->pos, g->pos) > 5 && distXZ(g->pos, p->pos) < 3.5f) {
			say(RADIO, "room/intro/guard/playerescape", 10);
			g->reload = 210;
			I.phase[RADIO] = 1;
		}
		if (I.phase[RADIO]) {
			const char* death = chase(w, p, RADIO, dt);
			if (death) return death;
		} else {
			idle(g, dt);
		}
	}
	if (I.shooting) {
		for (int k = ULGRIN; k <= RADIO; k++) {
			const char* death = chase(w, p, k, dt);
			if (death) return death;
		}
		return NULL;
	}

	bool facing = false;
	if (d < fmaxf(fminf(4 - I.stray * 0.05f, 4), 1.5f)) {
		I.lost = false;
		at(w, -320, 0, -704, goal);
		walk(w, ULGRIN, goal, u->speed * 0.7f, dt);
	} else {
		if (d > 5.5f) {
			I.lost = true;
			if (!I.warned) {
				say(ULGRIN, "room/intro/guard/ulgrin/escortrun", 10);
				I.warned = 1;
			}
			walk(w, ULGRIN, p->pos, u->speed * 0.75f, dt);
		} else {
			facing = true;
			idle(u, dt);
			turn(u, p->pos, 20, f);
		}
	}
	if (d < 3) {
		I.stray = fminf(fmaxf(I.stray - f, 0), 50);
	} else {
		float before = I.stray;
		I.stray = fmaxf(I.stray + f, 50);
		if (I.stray >= 560 && before < 560 && !facing) I.stray = before;
		else if (I.stray >= 560 && before < 560) {
			sfxStop(I.voice[SECOND]);
			I.stray = 50;
			if (I.warned < 2) {
				sayOne(ULGRIN, "room/intro/guard/ulgrin/escortrefuse%d", 2, 10);
				I.warned = 3;
			} else if (I.warned == 3) {
				sayOne(ULGRIN, "room/intro/guard/ulgrin/escortpissedoff%d", 2, 10);
				I.warned = 4;
			} else if (I.warned == 4) {
				sayOne(ULGRIN, "room/intro/guard/ulgrin/escortkill%d", 2, 10);
				I.stray = 225;
				I.warned = 5;
			} else {
				I.shooting = true;
			}
		}
	}

	if (distXZ(s->pos, p->pos) > 1.5f && d < distXZ(u->pos, s->pos)) {
		at(w, -320, 0, -704, goal);
		walk(w, SECOND, goal, s->speed * 0.7f, dt);
	} else {
		follow(w, SECOND, p->pos, dt);
	}

	at(w, -1008, 0, -688, hall);
	if (distXZ(u->pos, hall) < 4.5f && distXZ(p->pos, hall) < 5) {
		place(w, BALCONY, NPC_GUARD, 40, 460, 1072, 180);
		place(w, SUBJECT1, NPC_CLASSD, -80, 128, 526, 0);
		place(w, SUBJECT2, NPC_CLASSD, -128, 128, 320, 0);
		npcSetLook(cast(SUBJECT2), LOOK_CLASSD2);
		at(w, 1472, 0, 912, goal);
		for (int k = SUBJECT1; k <= SUBJECT2; k++)
			if (cast(k)) cast(k)->yaw = yawTo(cast(k)->pos, goal);
		static const int gone[] = { RADIO, DESK, ESCORT1, ESCORTED, ESCORT2 };
		for (int i = 0; i < 5; i++) {
			sfxStop(I.voice[gone[i]]);
			if (cast(gone[i])) npcRemove(I.npc[gone[i]]);
			I.npc[gone[i]] = -1;
		}
		sfxStop(I.music);
		sayOne(ULGRIN, "room/intro/guard/ulgrin/escortdone%d", 5, 10);
		Npc* fr = cast(FRANKLIN);
		if (fr) {
			at(w, -1190, 450, 456, fr->pos);
			at(w, 0, 0, 0, goal);
			fr->yaw = yawTo(fr->pos, goal);
			fr->currSpeed = 0;
			fr->frame = 320;
		}
		door(w, 3, false);
		I.t3 = 905;
	}
	return NULL;
}

bool introInteract(World* w)
{
	Npc* u = cast(ULGRIN);
	if (!introHover() || !u) return false;
	itemsGive("document scp-173", "paper", 0);
	door(w, 2, true);
	u->frame = 608;
	I.offer = false;
	I.t3 = 910;
	return true;
}

static void handover(World* w, IntroPlayer* p, float dt)
{
	Npc* u = cast(ULGRIN);
	idle(cast(SECOND), dt);
	I.offer = false;
	if (!u) return;
	if (I.t3 <= 905) {
		if (!I.byTheWay) {
			idle(u, dt);
			if (!sfxPlaying(I.voice[ULGRIN])) {
				I.byTheWay = true;
				say(ULGRIN, "room/intro/guard/ulgrin/ohandbytheway", 10);
				u->frame = 358;
			}
			return;
		}
		turn(u, p->pos, 5, dt * 70);
		if (u->frame <= 481.5f) {
			npcAnimate(u, 358, 482, 0.4f, false, dt);
		} else {
			npcAnimate(u, 483, 607, 0.2f, true, dt);
			float dx = u->pos[0] - p->pos[0], dz = u->pos[2] - p->pos[2], y = *p->yaw * DEG2RAD, d = hypotf(dx, dz);
			I.offer = d < 1.5f && dx * sinf(y) - dz * cosf(y) > d * 0.6f;
		}
		return;
	}
	if (u->frame >= 608 && u->frame <= 620.5f) {
		npcAnimate(u, 608, 621, 0.4f, false, dt);
		return;
	}
	idle(u, dt);
	float mid[3];
	at(w, 0, 0, 0, mid);
	if (distXZ(p->pos, mid) < 4) {
		door(w, 2, false);
		door(w, 1, true);
		I.t3 = 0;
		I.t = 1;
	}
}

static bool passed(float from, float at) { return from < at && I.t >= at; }

static void keepBeyond(World* w, IntroPlayer* p, float x, bool east)
{
	float l[3];
	localOf(w, p->pos, l);
	if (east ? l[0] < x : l[0] > x) at(w, x, l[1], l[2], p->pos);
}

static void gestures(Npc* n, bool talking, float dt)
{
	if (!talking) npcAnimate(n, 328, 320, -0.02f, false, dt);
	else if (n->frame >= 325) npcAnimate(n, 326, 328, 0.02f, false, dt);
	else npcAnimate(n, 320, 328, 0.05f, false, dt);
}

static const char* waiting(World* w, IntroPlayer* p, float dt)
{
	float f = dt * 70, before = I.t, l[3], spot173[3];
	at(w, 1472, 0, 912, spot173);
	I.t = fminf(I.t + f / 3, 5000);
	npc173Place(spot173, 0);
	Npc* fr = cast(FRANKLIN);
	if (fr) {
		gestures(fr, sfxPlaying(I.voice[FRANKLIN]), dt);
		turn(fr, p->pos, 20, f);
	}
	if (I.shooting) {
		Npc* b = cast(BALCONY);
		float from[3];
		if (b && npcGuardAim(w, b, p->eye, true, from, dt) && bodyShoot(w, from, g_difficulty.aggressive ? 0.9f : 0.4f, false)) return "";
		return chase(w, p, ULGRIN, dt);
	}
	if (passed(before, 130)) franklin("enterchamber");
	bool ready = I.t > 230;
	for (int k = SUBJECT1; k <= SUBJECT2 && I.t > 230; k++) {
		Npc* n = cast(k);
		float to[3];
		if (k == SUBJECT1) at(w, 660, 0, 526, to);
		else at(w, 700, 0, 320, to);
		if (!n) continue;
		if (distXZ(n->pos, to) > 0.3f) {
			ready = false;
			turn(n, to, 15, f);
			if (I.t > 200 + k * 30) march(w, n, 0.015f, dt);
			else idle(n, dt);
		} else {
			idle(n, dt);
			turn(n, spot173, 15, f);
		}
	}
	if (I.t <= 230)
		for (int k = SUBJECT1; k <= SUBJECT2; k++) idle(cast(k), dt);
	localOf(w, p->pos, l);
	if (l[0] < 408) {
		if (passed(before, 450)) franklin("refuse1");
		else if (passed(before, 650)) franklin("refuse2");
		else if (passed(before, 850)) {
			door(w, 1, false);
			franklin("refuse3");
		} else if (I.t > 1000) {
			door(w, 2, true);
			I.shooting = true;
		}
		if (I.t > 850) keepBeyond(w, p, 352, false);
	} else if (ready) {
		I.t = 10000;
		door(w, 1, false);
	}
	return NULL;
}

static void inside(World* w, IntroPlayer* p, float dt)
{
	float f = dt * 70, before = I.t, spot173[3], l[3];
	at(w, 1472, 0, 912, spot173);
	I.t = fminf(I.t + f, 13000);
	npc173Place(spot173, 0);
	Npc *fr = cast(FRANKLIN), *a = cast(SUBJECT1), *b = cast(SUBJECT2), *g = cast(BALCONY);
	if (I.t < 10300) keepBeyond(w, p, 352, true);
	if (fr) {
		turn(fr, spot173, 50, f);
		if (I.t > 10300) gestures(fr, true, dt);
	}
	if (passed(before, 10300)) franklin("approach173");
	if (passed(before, 10440)) {
		door(w, 1, true);
		sfxPlay("room/intro/bang1", 1);
	}
	if (passed(before, 10740)) franklin("problem");
	if (passed(before, 11145)) {
		sfxPlay("room/intro/light1", 1);
		say(SUBJECT1, "room/intro/classd/dontlikethis", 10);
	}
	if (passed(before, 11561)) {
		I.t = 14000;
		sfxPlay("room/intro/horror", 1);
		say(SUBJECT2, "room/intro/classd/breen", 10);
	}
	localOf(w, p->pos, l);
	if (I.t >= 10440 && l[0] < 288 && !I.alerted) {
		I.alerted = true;
		sayOne(BALCONY, "room/intro/guard/balcony/alert%d", 2, 20);
	}
	if (g && I.alerted) {
		float from[3];
		g->reload = 60;
		npcGuardAim(w, g, p->eye, false, from, dt);
	}
	idle(b, dt);
	if (a && I.t > 10560 && I.t < 10750) march(w, a, 0.005f, dt);
	else idle(a, dt);
}

static void blackout(IntroPlayer* p, float shake)
{
	*p->blinkTimer = -10;
	eventsBlinkLights(1);
	g_body.shake = fmaxf(g_body.shake, shake);
}

static void massacre(World* w, IntroPlayer* p, float dt)
{
	float f = dt * 70, before = I.t, at173[3], l[3];
	Npc *fr = cast(FRANKLIN), *a = cast(SUBJECT1), *b = cast(SUBJECT2), *g = cast(BALCONY);
	I.t = fminf(I.t + f, 19000);
	float t = I.t;
	npc173GetPos(at173);
	if (t < 14200) {
		float dx = at173[0] - p->eye[0], dz = at173[2] - p->eye[2];
		float want = atan2f(dx, -dz) / DEG2RAD;
		*p->yaw += remainderf(want - *p->yaw, 360) * fminf(1, f / 40);
		*p->pitch -= *p->pitch * fminf(1, f / 40);
	}
	if (fr) {
		turn(fr, at173, 20, f);
		npcAnimate(fr, 357, 381, 0.05f, true, dt);
	}
	if (!a || !b) {
		I.t = 20000;
		return;
	}
	if (t < 14100) {
		if (t < 14060) {
			*p->blinkTimer = fmaxf((14000 - t) / 2 - rand() % 2, -10);
			if (*p->blinkTimer <= -10) {
				float yaw = yawTo(at173, a->pos), step = 38 / 100.0f * 0.6f * f;
				step = fminf(step, distXZ(at173, a->pos) * 0.5f);
				at173[0] -= sinf(yaw * DEG2RAD) * step;
				at173[2] -= cosf(yaw * DEG2RAD) * step;
				npc173Place(at173, yaw);
				sfxLoop3D(&I.chan, "scp/173/stonedrag", at173, 10, 1);
			}
			idle(a, dt);
			idle(b, dt);
		} else if (!a->dead) {
			sfxStop(I.chan);
			*p->blinkTimer = -10;
			char snap[24];
			snprintf(snap, sizeof(snap), "scp/173/necksnap%d", 1 + rand() % 3);
			sfxPlay3D(snap, at173, 10, 1);
			npc173Place(a->pos, yawTo(a->pos, b->pos));
			a->dead = true;
			a->frame = 0;
			b->frame = 406;
			sayOne(BALCONY, "room/intro/guard/balcony/wtf%d", 2, 20);
			say(SUBJECT2, "room/intro/classd/gasp", 8);
		} else {
			npcAnimate(b, 406, 382, -0.15f, true, dt);
			b->pos[0] += sinf(b->yaw * DEG2RAD) * 0.01f * f;
			b->pos[2] += cosf(b->yaw * DEG2RAD) * 0.01f * f;
		}
		if (passed(before, 14080)) sfxPlay("room/intro/light3", 1);
		g_body.shake = fmaxf(g_body.shake, 3);
	} else if (t < 14200) {
		if (passed(before, 14100)) sfxPlay("room/intro/bang2", 1);
		if (t > 14105 && !b->dead) {
			sfxPlay3D("scp/173/necksnap2", b->pos, 8, 1);
			npc173Place(b->pos, yawTo(b->pos, p->pos));
			b->dead = true;
			b->frame = 50;
		}
		if (t < 14130) blackout(p, 5);
		else npc173SetIdle(false);
		if (t < 14150) g_body.shake = fmaxf(g_body.shake, 5);
	} else if (t > 14300) {
		if (t > 14600 && t < 14700) blackout(p, 0);
		localOf(w, p->pos, l);
		if (l[0] < 448) I.t = 20000;
	}
	if (a->dead) npcAnimate(a, 0, 19, 0.2f, false, dt);
	if (b->dead && t >= 14130) npcAnimate(b, 45, 60, 0.2f, false, dt);
	if (g && t < 14060) idle(g, dt);
	else if (g) {
		float from[3];
		g->reload = 60;
		npcGuardAim(w, g, at173, false, from, dt);
	}
}

static void leave(World* w, IntroPlayer* p)
{
	int start = -1;
	for (int i = 0; i < w->map.nrooms; i++)
		if (strcmp(w->tpl[w->map.rooms[i].tpl].info.name, "start") == 0) start = i;
	static const int keep[4] = { BALCONY, SUBJECT1, SUBJECT2, FRANKLIN };
	float l[5][3], frame[4];
	bool there[4];
	worldWorldToRoom(w, w->introRoom, p->pos, l[4]);
	for (int k = 0; k < 4; k++) {
		Npc* n = cast(keep[k]);
		there[k] = n != NULL;
		if (!n) continue;
		worldWorldToRoom(w, w->introRoom, n->pos, l[k]);
		frame[k] = n->frame;
	}
	for (int k = 0; k < CAST; k++) sfxStop(I.voice[k]);
	sfxStop(I.amb);
	w->introActive = false;
	I.running = false;
	npcsReset();
	if (start < 0) {
		worldSpawnPoint(w, p->pos, p->yaw);
	} else {
		int body[3] = { -1, -1, -1 };
		for (int k = 0; k < 5; k++) {
			if (k == 3 || (k < 3 && !there[k])) continue;
			float to[3] = { l[k][0] + 3712 * RS, l[k][1] + 384 * RS, l[k][2] - 1312 * RS };
			float wp[3];
			worldRoomToWorld(w, start, to, wp);
			if (k == 4) {
				memcpy(p->pos, wp, sizeof(wp));
				p->pos[1] += 0.1f;
				*p->yaw -= w->map.rooms[start].angle;
				continue;
			}
			body[k] = npcSpawn(k ? NPC_CLASSD : NPC_GUARD, wp, k ? 90 : 0);
			Npc* n = npcGet(body[k]);
			if (!n) continue;
			n->scripted = n->dead = true;
			n->frame = k ? frame[k] : 249;
			if (k == 2) npcSetLook(n, LOOK_CLASSD2);
		}
		eventsStartBodies(body[0]);
	}
	worldStream(w, p->pos);
	npcsSpawnFacility(w, p->pos);
	*p->blinkTimer = -10;
}

static void escape(World* w, IntroPlayer* p, float dt)
{
	float f = dt * 70, before = I.t;
	I.t = fminf(I.t + f, 30000);
	Npc* g = cast(BALCONY);
	if (I.t < 20100) {
		g_body.shake = fmaxf(g_body.shake, 2);
		return;
	}
	float at173[3];
	at(w, -608, 480, 1312, at173);
	if (passed(before, 20105)) {
		sfxPlay("room/intro/bang3", 1);
		if (g) {
			at(w, -160, 460, 1280, g->pos);
			say(BALCONY, "room/intro/guard/balcony/ohsh", 20);
		}
	}
	if (I.t > 20105) {
		npc173SetIdle(true);
		npc173Place(at173, g ? yawTo(at173, g->pos) : 0);
	}
	if (I.t < 20200) {
		if (g) g->yaw = yawTo(g->pos, at173);
		blackout(p, 3);
	} else if (I.t < 20300) {
		if (g) {
			float aim[3] = { at173[0], at173[1] + 0.8f, at173[2] }, from[3];
			if (g->frame < 245 || g->frame > 344) g->frame = 302;
			if (npcGuardAim(w, g, aim, true, from, dt)) fxMuzzleFlash(from);
			g->pos[0] += sinf(g->yaw * DEG2RAD) * 0.002f;
			g->pos[2] += cosf(g->yaw * DEG2RAD) * 0.002f;
		}
		if (passed(before, 20260)) sfxPlay("room/intro/light3", 1);
	} else {
		blackout(p, 3);
		sfxPlay("room/intro/light2", 1);
		sfxPlay("scp/173/necksnap2", 0.8f);
		sfxPlay("room/intro/173vent", 1);
		leave(w, p);
	}
}

const char* introUpdate(World* w, IntroPlayer* p, float dt)
{
	if (!I.running) return NULL;
	float f = dt * 70;
	if (I.t3 > 0 && I.t3 < 905) {
		Npc* g = cast(RADIO);
		if (g) {
			static char tune[40];
			if (I.music < 0) snprintf(tune, sizeof(tune), "room/intro/guard/music%d", 1 + rand() % 5);
			float ear[3] = { g->pos[0], g->pos[1] + 1, g->pos[2] };
			sfxLoop3D(&I.music, tune, ear, 2, 0.5f);
		}
		if (I.t3 < 800)
			for (int k = ULGRIN; k <= ESCORT2; k++)
				if (k != DESK) idle(cast(k), dt);
	}
	for (int k = 0; k < CAST; k++) {
		Npc* n = cast(k);
		if (!n || (k == FRANKLIN && I.t3 <= 0) || I.voice[k] < 0) continue;
		float mouth[3] = { n->pos[0], n->pos[1] + 1, n->pos[2] };
		sfxMove(I.voice[k], mouth, k == BALCONY ? 20 : k == DESK ? 7 : 10, 1);
	}
	for (int k = ULGRIN; k <= RADIO && I.t3 > 0 && I.opened; k++) {
		Npc* n = cast(k);
		if (n && n->frame >= 77 && n->frame <= 201) npcGuardLook(n, p->eye, false, dt);
	}
	if (I.t3 > 0) {
		if (I.t3 < 170) wake(w, p, f);
		else if (I.t3 < 700) cell(w, p, f);
		else if (I.t3 < 800) I.t3 += f / 4;
		else if (I.t3 < 900) return escort(w, p, dt);
		else handover(w, p, dt);
		return NULL;
	}
	float chamber[3], at173[3];
	at(w, 700, 100, 320, chamber);
	sfxLoop3D(&I.amb, "room/intro/173chamber", chamber, 6, 1);
	if (!I.see173) {
		npc173GetPos(at173);
		at173[1] += 0.6f;
		float dx = at173[0] - p->eye[0], dz = at173[2] - p->eye[2], y = *p->yaw * DEG2RAD;
		if (dx * sinf(y) - dz * cosf(y) > hypotf(dx, dz) * 0.75f && worldLineOfSight(w, p->eye, at173)) {
			I.see173 = true;
			hudMessage("Press R to blink.", 4);
			sfxPlay("room/intro/see173", 1);
		}
	}
	if (I.t < 13500) {
		idle(cast(SECOND), dt);
		if (!I.shooting) idle(cast(ULGRIN), dt);
		if (!I.shooting && !I.alerted) idle(cast(BALCONY), dt);
	}
	if (I.t < 10000) return waiting(w, p, dt);
	if (I.t < 14000) inside(w, p, dt);
	else if (I.t < 20000) massacre(w, p, dt);
	else escape(w, p, dt);
	return NULL;
}

float introPace(const float pos[3])
{
	return I.running && I.t3 > 0 && cast(ULGRIN) ? 0.05f / (0.05f + 0.008f / fmaxf(apart(ULGRIN, pos), 0.3f)) : 1;
}

void introDebugSkip(World* w, IntroPlayer* p, int part)
{
	if (!I.running) return;
	*p->frozen = false;
	g_body.eyeUp = g_body.eyeRoll = 0;
	Npc *u = cast(ULGRIN), *s = cast(SECOND);
	if (part == 0) {
		I.t3 = 170;
	} else if (part == 1 && u && s) {
		I.t3 = 800;
		at(w, -2700, 77, -1240, u->pos);
		at(w, -3000, 77, -1240, s->pos);
		at(w, -2900, 77, -1240, p->pos);
	} else if (part == 2) {
		I.t3 = 0;
		I.t = 10000;
		at(w, 500, 77, 400, p->pos);
		if (!cast(SUBJECT1)) {
			place(w, BALCONY, NPC_GUARD, 40, 460, 1072, 180);
			place(w, SUBJECT1, NPC_CLASSD, 660, 128, 526, 270);
			place(w, SUBJECT2, NPC_CLASSD, 700, 128, 320, 270);
			npcSetLook(cast(SUBJECT2), LOOK_CLASSD2);
			if (cast(FRANKLIN)) at(w, -1190, 450, 456, cast(FRANKLIN)->pos);
		}
	} else if (part == 3) {
		I.t = 20000;
	} else if (part == 4) {
		s_debugFollow = true;
	}
	worldStream(w, p->pos);
}
