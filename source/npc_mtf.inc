static Npc* mtfLeader(void)
{
	for (int i = 0; i < MAX_NPCS; i++)
		if (s_npcs[i].active && s_npcs[i].type == NPC_MTF && !s_npcs[i].scripted && !s_npcs[i].dead) return &s_npcs[i];
	return NULL;
}

static void announce(const char* name)
{
	static int chan = -1;
	sfxStop(chan);
	chan = sfxPlay(name, 1.0f);
}

static void mtfSay(Npc* n, const char* line, int variants)
{
	char snd[48];
	if (variants) snprintf(snd, sizeof(snd), "character/mtf/%s%d", line, 1 + rand() % variants);
	else snprintf(snd, sizeof(snd), "character/mtf/%s", line);
	sfxStop(n->chan);
	n->chan = sfxPlay3D(snd, n->pos, 8.0f, 1.0f);
	useRadioVoice(snd);
}

static bool mtfClear(const World* w, const Npc* n, const float p[3], float h)
{
	float head[3], at[3] = { p[0], p[1] + h, p[2] };
	centre(n, 1.1f, head);
	return worldLineOfSight(w, head, at);
}

static bool mtfSpots(const World* w, const Npc* n, const float p[3])
{
	return n->blink > 0 && dist3(n->pos, p) < 6 && turnTo(n, p) < 60 && mtfClear(w, n, p, 0.7f);
}

static int mtfSeesPlayer(const World* w, const Npc* n, const PlayerView* pv)
{
	if (g_cheats.noTarget || pv->dead) return 0;
	float d = dist3(n->pos, pv->pos), reach = 8 - g_player.crouchState + g_playerNoise;
	if (s_mtf.detected) {
		if (d > reach) return 3;
		if (mtfClear(w, n, pv->eye, 0)) return 1;
		return g_playerNoise > 1 ? 2 : 3;
	}
	if (n->blink <= 0 || d > reach) return 0;
	bool clear = mtfClear(w, n, pv->eye, 0);
	if (g_playerNoise > 1) return clear ? 1 : 2;
	return turnTo(n, pv->pos) <= 60 && clear;
}

static void mtfWalk(World* w, Npc* n, const float to[3], float speed, float dt)
{
	n->currSpeed = curve(speed, n->currSpeed, 20, dt);
	npcAnimate(n, 488, 522, n->currSpeed * 26, true, dt);
	npcWalkTo(w, n, to, FRAMES(n->currSpeed), dt);
}

static void mtfStand(Npc* n, float dt)
{
	n->currSpeed = 0;
	if (n->frame < 488 || n->frame > 522) n->frame = 488;
	npcAnimate(n, 488, n->frame > 505 ? 522 : 505, 0.39f, false, dt);
	if (rand() % 35 == 0) n->want = frand(0, 360);
	n->yaw += remainderf(n->want - n->yaw, 360) * fminf(1, FRAMES(dt) / 20);
}

static void mtfBackOff(World* w, Npc* n, const float from[3], float dt)
{
	npcFace(n, from, 4, dt);
	n->currSpeed = curve(0.02f, n->currSpeed, 20, dt);
	npcAnimate(n, 522, 488, -n->currSpeed * 26, true, dt);
	float a = n->yaw * DEG2RAD, back[3] = { n->pos[0] + sinf(a), n->pos[1] + 0.6f, n->pos[2] + cosf(a) };
	float mid[3] = { n->pos[0], n->pos[1] + 0.6f, n->pos[2] };
	if (!worldLineOfSight(w, mid, back)) {
		n->state3 = -140;
		return;
	}
	n->pos[0] += sinf(a) * n->currSpeed * FRAMES(dt);
	n->pos[2] += cosf(a) * n->currSpeed * FRAMES(dt);
	npcSnapToFloor(w, n);
}

static bool mtfPickRoom(const World* w, Npc* n, const float* avoid)
{
	for (int i = 0; i < w->map.nrooms; i++) {
		float c[3] = { w->map.rooms[i].gx * 8.0f, 0, -w->map.rooms[i].gy * 8.0f };
		float dz = fabsf(c[2] - n->pos[2]);
		if (fabsf(c[0] - n->pos[0]) <= 12 && dz <= 12) continue;
		int odds = 4 - (int)(dz / 8);
		if (rand() % (odds > 2 ? odds : 2)) continue;
		if (avoid && distXZ(c, avoid) <= 6) continue;
		memcpy(n->dest, c, sizeof(c));
		return true;
	}
	return false;
}

static void mtfRoam(World* w, Npc* n, Npc* leader, float speed, const float* avoid, float dt)
{
	n->timer -= FRAMES(dt);
	if (n != leader) {
		if (distXZ(n->pos, leader->pos) > 1.0f) mtfWalk(w, n, leader->pos, speed, dt);
		else mtfStand(n, dt);
		return;
	}
	if (n->timer <= 0) {
		mtfPickRoom(w, n, avoid);
		n->timer = 70 * frand(6, 10);
	}
	if ((n->timer <= 70 * 2.5f && !avoid) || !memcmp(n->dest, s_mtfNone, sizeof(s_mtfNone))) mtfStand(n, dt);
	else mtfWalk(w, n, n->dest, speed, dt);
}

static void mtfEnter(Npc* n, int state, const float at[3], int target)
{
	n->state = state;
	n->state2 = 70 * 15;
	n->state3 = n->timer = 0;
	n->target = target;
	memcpy(n->enemy, at, sizeof(n->enemy));
}

static void mtfChase(Npc* n, const PlayerView* pv, float time)
{
	mtfEnter(n, 1, pv->pos, -1);
	n->state2 = time;
	n->lastSeen = 70 * frand(30, 40);
	n->reload = g_difficulty.aggressive ? 100 : 200;
}

void npcSoldier(World* w, Npc* n, const float at[3], bool aim, float dt)
{
	if (!aim) {
		mtfWalk(w, n, at, n->speed, dt);
		return;
	}
	n->currSpeed = 0;
	if (n->frame < 346 || n->frame > 351) n->frame = 346;
	npcAnimate(n, 346, 351, 0.2f, false, dt);
	npcFace(n, at, 30, dt);
}

void npcHunt(Npc* n, const float at[3])
{
	if (!n || n->type != NPC_MTF) return;
	n->scripted = false;
	mtfEnter(n, 1, at, -1);
	n->lastSeen = 70 * 30;
}

static bool mtfThreats(World* w, Npc* n, bool leads, bool searching)
{
	float at[3];
	npc173GetPos(at);
	float d173 = dist3(n->pos, at);
	if (npc173State() < 2 && (mtfSpots(w, n, at) || (npc173Moving() && d173 < 6))) {
		mtfEnter(n, 2, at, -1);
		mtfSay(n, searching ? "173/spotted3" : "173/spotted", searching ? 0 : 2);
		return true;
	}
	for (int i = 0; i < MAX_NPCS; i++) {
		const Npc* o = &s_npcs[i];
		if (!o->active || o->dead || o->hidden) continue;
		bool old = o->type == NPC_106 && o->state != S106_WAIT;
		if (!old && o->type != NPC_096 && o->type != NPC_049 && o->type != NPC_ZOMBIE && o->type != NPC_SURGEON) continue;
		if (!mtfSpots(w, n, o->pos) && !(old && dist3(n->pos, o->pos) < 3 && mtfClear(w, n, o->pos, 0.7f))) continue;
		if (old) {
			mtfEnter(n, 4, o->pos, i);
			if (!searching) mtfSay(n, "106/spotted", 3);
			else if (leads) mtfSay(n, "106/spotted4", 0);
		} else if (o->type == NPC_096) {
			mtfEnter(n, 8, o->pos, i);
			if (!searching || leads) mtfSay(n, "096/spotted", 2);
		} else if (o->type == NPC_049) {
			mtfEnter(n, 4, o->pos, i);
			mtfSay(n, "049/spotted", 5);
		} else {
			mtfEnter(n, 9, o->pos, i);
			n->reload = 70 * 5;
			if (o->type == NPC_ZOMBIE) mtfSay(n, "049/player0492_1", 0);
		}
		return true;
	}
	return false;
}

static void muzzle(const Npc* n, float out[3])
{
	float a = n->yaw * DEG2RAD;
	out[0] = n->pos[0] - sinf(a) * 0.45f + cosf(a) * 0.06f;
	out[1] = n->pos[1] + 0.72f;
	out[2] = n->pos[2] - cosf(a) * 0.45f - sinf(a) * 0.06f;
}

static const char* updateMTF(World* w, Npc* n, const PlayerView* pv, float dt)
{
	Npc* leader = mtfLeader();
	bool leads = n == leader;
	float gun[3];
	if (n->dead) {
		n->frame = 532;
		sfxStop(n->chan2);
		n->chan2 = -1;
		return NULL;
	}
	n->blink -= FRAMES(dt);
	if (n->blink <= -5) {
		float at[3];
		npc173GetPos(at);
		if (n->state == 2 && dist3(n->pos, at) < 6 && turnTo(n, at) < 60) mtfSay(n, "173/blinking", 0);
		n->blink = 70 * frand(10, 15);
	}
	n->reload -= FRAMES(dt);
	sfxLoop3D(&n->chan2, "character/mtf/breath", n->pos, 8.0f, 1.0f);
	int before = n->frame >= 505;
	if (g_cheats.noTarget && n->state == 1) n->state = 0;

	switch (n->state) {
	case 0: {
		int boxed = npc173State();
		if (leads && boxed == 2) {
			float cell[3], hall[3];
			npc173Follow(n->pos);
			if (worldRoomPoint(w, "start", 4736, 0, 1692, cell) && worldRoomPoint(w, "start", 3400, 0, 1692, hall)) {
				if (distXZ(n->pos, cell) > 1.6f) {
					mtfWalk(w, n, cell, 0.015f, dt);
				} else {
					npc173SetIdle(3);
					mtfSay(n, "173/cont", 4);
					announce("character/mtf/announc173contain");
				}
				break;
			}
		}
		mtfRoam(w, n, leader, 0.015f, NULL, dt);
		int seen = mtfSeesPlayer(w, n, pv);
		if (seen) {
			if (n->lastSeen > 0 && n->lastSeen < 70 * 15) {
				if (seen < 2) mtfSay(n, "thereheis", 6);
			} else if (seen == 1) {
				mtfSay(n, "stop", 6);
			} else if (seen == 2) {
				mtfSay(n, "classd", 4);
			}
			mtfChase(n, pv, 70 * 15 * seen);
		}
		mtfThreats(w, n, leads, false);
		break;
	}
	case 1: {
		n->state2 -= FRAMES(dt);
		if (mtfSeesPlayer(w, n, pv) == 1) {
			memcpy(n->enemy, pv->pos, sizeof(n->enemy));
			float d = dist3(n->pos, pv->pos);
			if (d < 4) {
				n->yaw += remainderf(atan2f(-(pv->pos[0] - n->pos[0]), -(pv->pos[2] - n->pos[2])) / DEG2RAD - n->yaw, 360) * fminf(1, FRAMES(dt) / 10);
				n->currSpeed = curve(0, n->currSpeed, 20, dt);
				if (n->frame < 346 || n->frame > 351) n->frame = 346;
				npcAnimate(n, 346, 351, 0.2f, false, dt);
				if (n->reload <= 0 && turnTo(n, pv->pos) < 5) {
					sfxPlay3D("general/gunshot", n->pos, 15.0f, 1.0f);
					muzzle(n, gun);
					n->reload = 7;
					if (bodyShoot(w, gun, 5 / d, false)) {
						mtfSay(n, "targetterminated", 4);
						return "Subject D-9341. Terminated by Nine-Tailed Fox.";
					}
					bodyDeathMessage("Subject D-9341. Died of blood loss after being shot by Nine-Tailed Fox.");
				}
				for (int i = 0; i < MAX_NPCS; i++) {
					Npc* o = &s_npcs[i];
					if (o != n && o->active && !o->dead && !o->scripted && o->type == NPC_MTF && o->state == 0 && dist3(n->pos, o->pos) < 6) mtfChase(o, pv, n->state2);
				}
			} else {
				mtfWalk(w, n, pv->pos, 0.015f, dt);
			}
			n->lastSeen = fmaxf(n->lastSeen, 70 * 31);
		} else {
			float was = n->lastSeen;
			n->lastSeen -= FRAMES(dt);
			n->reload = fmaxf(n->reload, 7);
			if (distXZ(n->pos, n->enemy) > 0.5f) {
				mtfWalk(w, n, n->enemy, 0.015f, dt);
			} else {
				mtfStand(n, dt);
				if (rand() % 100 < 3) {
					float a = frand(0, 2 * (float)M_PI), r = frand(1, 5);
					n->enemy[0] += cosf(a) * r;
					n->enemy[2] += sinf(a) * r;
				}
			}
			if (leads && n->lastSeen < 70 * 30 && was >= 70 * 30 && rand() % 2) mtfSay(n, "searching", 6);
		}
		if (n->state2 <= 0) {
			if (leads) {
				mtfSay(n, "targetlost", 3);
				if (s_mtf.cameraCheck == 0 && rand() % (g_difficulty.aggressive ? 8 : 15) == 0) {
					announce("character/mtf/announccameracheck");
					s_mtf.cameraCheck = 0.01f;
				}
			}
			n->state = 0;
		}
		mtfThreats(w, n, leads, true);
		break;
	}
	case 2: {
		if (npc173State() >= 2) {
			n->state = 0;
			break;
		}
		float at[3];
		npc173GetPos(at);
		for (int i = 0; i < MAX_NPCS; i++) {
			Npc* o = &s_npcs[i];
			if (o != n && o->active && !o->dead && !o->scripted && o->type == NPC_MTF && o->state != 2) mtfEnter(o, 2, at, -1);
		}
		float d = distXZ(n->pos, at);
		if (d < 5) {
			npc173Freeze(0.3f);
			n->state2 = 70 * 15;
			if (d >= (leads ? 1 : 2)) {
				mtfWalk(w, n, at, 0.015f, dt);
			} else {
				npcFace(n, at, 4, dt);
				n->want = n->yaw;
				n->currSpeed = 0;
				npcAnimate(n, 488, 505, 0.39f, false, dt);
				if (leads) n->state3 += FRAMES(dt);
				if (n->state3 >= 70 * 15) {
					npc173SetIdle(2);
					mtfSay(n, "173/box", 3);
				}
			}
		} else {
			n->state2 -= FRAMES(dt);
			mtfWalk(w, n, at, 0.015f, dt);
			if (n->state2 <= 0) n->state = 0;
		}
		break;
	}
	case 4: {
		Npc* o = npcGet(n->target);
		n->state2 -= FRAMES(dt);
		if (!o || o->dead || n->state2 <= 0) {
			n->state = 0;
			break;
		}
		float d = dist3(n->pos, o->pos);
		if (mtfSpots(w, n, o->pos)) n->state2 = 70 * 15;
		if (d > 15) n->state2 = fminf(n->state2, 70);
		if (d < 3 && n->state3 >= 0) n->state3 = 70 * 5;
		if (n->state3 > 0) {
			n->state3 = fmaxf(n->state3 - FRAMES(dt), 0);
			n->timer = 1;
			mtfBackOff(w, n, o->pos, dt);
		} else {
			n->state3 = fminf(n->state3 + FRAMES(dt), 0);
			mtfRoam(w, n, leader, 0.03f, o->pos, dt);
		}
		break;
	}
	case 6:
		n->currSpeed = 0;
		npcFace(n, pv->pos, 3.5f, dt);
		npcAnimate(n, 346, 351, 0.2f, false, dt);
		if (n->reload <= 0 && turnTo(n, pv->pos) < 50 && mtfClear(w, n, pv->eye, 0)) {
			sfxPlay3D("general/gunshot", n->pos, 15.0f, 1.0f);
			muzzle(n, gun);
			n->reload = 7;
			if (bodyShoot(w, gun, 0.9f, false)) {
				sfxPlay("character/mtf/049/player0492_2", 1.0f);
				return "Three (3) active instances of SCP-049-2 discovered in the tunnel outside SCP-049's containment chamber. "
				       "Terminated by Nine-Tailed Fox.";
			}
		}
		break;
	case 8: {
		Npc* o = npcGet(n->target);
		mtfRoam(w, n, leader, 0.015f, NULL, dt);
		if (!o || !mtfClear(w, n, o->pos, 0.7f) || dist3(n->pos, o->pos) > 6) n->state = 0;
		break;
	}
	case 9: {
		Npc* o = npcGet(n->target);
		if (!o || o->dead) {
			n->state = 0;
			break;
		}
		if (!mtfClear(w, n, o->pos, 0.7f)) {
			mtfWalk(w, n, o->pos, 0.015f, dt);
			break;
		}
		if (dist3(n->pos, o->pos) < 1.3f) n->state3 = 140;
		if (n->state3 > 0) {
			n->state3 = fmaxf(n->state3 - FRAMES(dt), 0);
			mtfBackOff(w, n, o->pos, dt);
		} else {
			n->state3 = 0;
			npcFace(n, o->pos, 8, dt);
			if (n->frame < 346 || n->frame > 351) n->frame = 346;
			npcAnimate(n, 346, 351, 0.2f, false, dt);
		}
		if (n->reload <= 0 && turnTo(n, o->pos) < 50) {
			sfxPlay3D("general/gunshot", n->pos, 15.0f, 1.0f);
			muzzle(n, gun);
			fxMuzzleFlash(gun);
			n->reload = 7;
			if (o->hp > 0) {
				o->hp -= 5 + rand() % 6;
			} else {
				if (o->type == NPC_ZOMBIE) mtfSay(n, "049/player0492_2", 0);
				o->dead = true;
				o->frame = 133;
				n->state = 0;
			}
		}
		break;
	}
	}

	if (n->currSpeed > 0.01f && n->frame >= 488 && n->frame <= 522 && before != (n->frame >= 505)) {
		char snd[24];
		snprintf(snd, sizeof(snd), "character/mtf/step%d", 1 + rand() % 3);
		sfxPlay3D(snd, n->pos, 8.0f, frand(0.5f, 0.7f));
	}
	for (int i = 0; i < MAX_NPCS; i++) {
		const Npc* o = &s_npcs[i];
		if (o == n || !o->active || o->dead || o->hidden || o->type != NPC_MTF) continue;
		float d = distXZ(n->pos, o->pos);
		if (d >= 0.7f || leads) continue;
		float away = FRAMES(dt) * 0.01f;
		n->pos[0] += d > 0.01f ? (n->pos[0] - o->pos[0]) / d * away : away;
		n->pos[2] += d > 0.01f ? (n->pos[2] - o->pos[2]) / d * away : 0;
	}
	return NULL;
}

static bool carriesScp(void)
{
	for (int i = 0; i < INV_SLOTS; i++) {
		if (g_items.inv[i] < 0) continue;
		const char* name = itemsName(i);
		if (!strncmp(name, "scp-", 4) && strncmp(name, "scp-035", 7) && strncmp(name, "scp-093", 7)) return true;
	}
	return false;
}

void npcsUpdateMTF(const World* w, const float pos[3], float dt)
{
	if (w->introActive || !strcmp(worldRoomAt(w, pos), "gateaentrance")) return;
	bool hear = reachable(w, pos);
	if (s_mtf.timer == 0) {
		int r = -1;
		for (int i = 0; i < w->map.nrooms && r < 0; i++)
			if (!strcmp(w->tpl[w->map.rooms[i].tpl].info.name, "gateaentrance")) r = i;
		if (r < 0 || w->isolated || rand() % 1000 > FRAMES(dt) * 1000 / 30) return;
		float z = -w->map.rooms[r].gy * 8.0f;
		if (fabsf(z - pos[2]) >= 30) return;
		if (hear) announce("character/mtf/announc");
		s_mtf.timer = FRAMES(dt);
		for (int k = 0; k < 3; k++) {
			float p[3] = { w->map.rooms[r].gx * 8.0f + 0.3f * (k - 1), 0, z - 8 };
			Npc* n = npcGet(npcSpawn(NPC_MTF, p, 0));
			if (n) npcSnapToFloor(w, n);
		}
		return;
	}
	static const struct {
		float from, wait;
		const char* line;
	} calls[4] = { { 0, 70 * 120, "character/mtf/announcafter1" }, { 10000, 70 * 120, "character/mtf/announcafter2" },
		           { 20000, 70 * 60, NULL }, { 25000, 70 * 60, "character/mtf/threatannouncfinal" } };
	for (int i = 0; i < 4; i++) {
		float next = i < 3 ? calls[i + 1].from : 30000;
		if (s_mtf.timer < calls[i].from || s_mtf.timer >= next) continue;
		s_mtf.timer += FRAMES(dt);
		if (s_mtf.timer <= calls[i].from + calls[i].wait) break;
		s_mtf.timer = next;
		char threat[40];
		snprintf(threat, sizeof(threat), "character/mtf/threatannounc%d", 1 + rand() % 3);
		if (hear) announce(calls[i].line ? calls[i].line : carriesScp() ? "character/mtf/threatannouncpossession" : threat);
		break;
	}

	if (s_mtf.cameraCheck <= 0) return;
	if (camsSpotted()) s_mtf.cameraFound = true;
	s_mtf.cameraCheck += FRAMES(dt);
	if (s_mtf.cameraCheck < 70 * 90) return;
	s_mtf.cameraCheck = 0;
	if (s_mtf.detected) {
		s_mtf.detected = false;
	} else if (s_mtf.cameraFound) {
		char snd[40];
		snprintf(snd, sizeof(snd), "character/mtf/announccamerafound%d", 1 + rand() % 2);
		announce(snd);
		s_mtf.detected = true;
		s_mtf.cameraCheck = 70 * 60;
	} else {
		announce("character/mtf/announccameranofound");
	}
	s_mtf.cameraFound = false;
}
