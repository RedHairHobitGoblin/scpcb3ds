static void giveHidden(const char* name, const char* tempname, int slot)
{
	int t = itemsFindTemplate(name, tempname);
	if (t < 0 || slot < 0 || slot >= INV_SLOTS) return;
	itemsSetSlot(slot, t, 0);
}

static const char* evRoom2storage(World* w, Event* e, EvPlayer* p, float dt)
{
	int door[6];
	for (int i = 0; i < 6; i++) door[i] = worldRoomDoor(w, e->room, i);
	Npc* corpse = npcGet(e->npc[0]);
	Npc* guard = npcGet(e->npc[1]);
	if (inRoom(w, e, p)) {
		if (e->state2 <= 0) {
			float s[3];
			npc173GetPos(s);
			Npc* o = npcFind(NPC_106);
			bool danger = dist3(p->pos, s) < 8.0f || (o && !o->hidden && dist3(p->pos, o->pos) < 8.0f);
			if (door[1] >= 0) w->doors[door[1]].locked = danger;
			if (door[4] >= 0) w->doors[door[4]].locked = danger;
			e->state2 = 70 * 5;
		} else {
			e->state2 -= FRAMES(dt);
		}
		float local[3];
		worldWorldToRoom(w, e->room, p->pos, local);
		int dir = local[0] > 730 * RSC ? -1 : local[0] < -730 * RSC ? 1 : 0;
		if (dir) {
			achvGive(ACHV_970);
			for (int i = 1; i <= 2; i++) {
				int from = dir < 0 ? door[i + 2] : door[i], to = dir < 0 ? door[i] : door[i + 2];
				if (from < 0 || to < 0) continue;
				w->doors[to].open = w->doors[from].open;
				w->doors[to].openstate = w->doors[from].openstate;
				w->doors[from].open = false;
				w->doors[from].openstate = 0;
			}
			local[0] += dir * 1024 * RSC;
			float wp[3];
			worldRoomToWorld(w, e->room, local, wp);
			p->pos[0] = wp[0];
			p->pos[2] = wp[2];

			for (int i = 0; i < g_items.nitems; i++) {
				WorldItem* it = &g_items.items[i];
				if (!it->active) continue;
				float il[3];
				worldWorldToRoom(w, e->room, it->pos, il);
				if (fabsf(il[2] - local[2]) > 5.0f) continue;
				if (dir < 0 && il[0] > 264 * RSC) il[0] -= 1024 * RSC;
				else if (dir > 0 && il[0] < -264 * RSC) il[0] += 1024 * RSC;
				else continue;
				worldRoomToWorld(w, e->room, il, it->pos);
			}
			e->state += 1;
			int lap = (int)e->state;
			float c[3];
			roomCentre(w, e->room, c);
			c[1] = w->map.rooms[e->room].y;
			if (lap == 2) {
				int s = rand() % INV_SLOTS;
				if (g_items.inv[s] >= 0) {
					itemsClearSlot(s);
				}
			} else if (lap == 5) {
				*p->injuries += 0.3f;
			} else if (lap == 14) {
				for (int s = 0; s < INV_SLOTS; s++)
					if (g_items.inv[s] >= 0 && !strcmp(g_items.tpl[g_items.inv[s]].tempname, "paper")) {
						int t = -1;
						for (int k = 0; k < g_items.ntpl && t < 0; k++)
							if (!strcmp(g_items.tpl[k].tempname, "paper") && rand() % 6 == 0) t = k;
						itemsSetSlot(s, t, 0);
						break;
					}
			} else if (lap == 18) {
				float l[3] = { -344 * RSC, 176 * RSC, -272 * RSC }, wp2[3];
				worldRoomToWorld(w, e->room, l, wp2);
				itemsSpawnAt("strange note", "paper", wp2);
			} else if (lap == 25 && !corpse) {
				float l[3] = { 0, 0, 760 * RSC }, wp2[3];
				worldRoomToWorld(w, e->room, l, wp2);
				e->npc[0] = spawnBody(w, NPC_CLASSD, wp2, (float)w->map.rooms[e->room].angle - 200, 80);
				npcSetLook(npcGet(e->npc[0]), LOOK_CORPSE);
			} else if (lap == 30) {
				giveHidden("strange note", "paper", rand() % INV_SLOTS);
			} else if (lap == 40) {
				sfxPlay("radio/franklin4", 1.0f);
			} else if (lap == 50 && !guard) {
				float l[3] = { 0, 0, -600 * RSC }, wp2[3];
				worldRoomToWorld(w, e->room, l, wp2);
				e->npc[1] = npcSpawn(NPC_GUARD, wp2, yawTo(wp2, p->pos));
				guard = npcGet(e->npc[1]);
				if (guard) {
					guard->scripted = true;
					guard->frame = 77;
					npcSnapToFloor(w, guard);
				}
			} else if (lap == 52 && guard) {
				npcRemove(e->npc[1]);
				e->npc[1] = -1;
				guard = NULL;
			} else if (lap == 60) {
				npc173Halloween(true);
			}
			if (rand() % 10 == 0) {
				char snd[40];
				snprintf(snd, sizeof(snd), "ambient/zone1/ambient%d", 1 + rand() % 8);
				sfxPlay(snd, 1.0f);
			}
		} else if (guard) {
			npcAnimate(guard, 77, 201, 0.2f, true, dt);
			npcFace(guard, p->pos, 35.0f / 70.0f * 10, dt);
		}
	}
	if (e->state > 26 && corpse && roomDist(w, e, p) < 8.0f) {
		sfxLoop3D(&e->chan, "scp/970/corpse", corpse->pos, 10.0f, 1.0f);
		if (e->state > 60) {
			corpse->frame = fmaxf(61, corpse->frame - 0.02f * FRAMES(dt));
			float base = w->map.rooms[e->room].y;
			float want = base + 1.5f + sinf(osGetTime() % 7200 / 20.0f * DEG2RAD) * 0.1f - 0.32f;
			corpse->pos[1] += (want - corpse->pos[1]) * fminf(1, FRAMES(dt) / 50);
			corpse->yaw += 0.1f * FRAMES(dt);
		}
	}
	return NULL;
}

static const char* evRoom2sl(World* w, Event* e, EvPlayer* p, float dt)
{
	static const int route[3] = { 16, 15, 17 };
	static const char* lines[3] = { "scp/049/room2sl1", NULL, "scp/049/room2sl2" };
	bool in = inRoom(w, e, p);
	Npc* s = npcGet(e->npc[0]);
	if (s && s->type != NPC_049) s = NULL;
	if (e->state == 0) {
		if (!in) return NULL;
		e->state = 1;
		if (npcFind(NPC_049)) {
			e->state2 = 7;
			return NULL;
		}
		float o7[3];
		if (!eventsRoomObject(w, e->room, 7, o7)) {
			e->removed = true;
			return NULL;
		}
		e->npc[0] = npcSpawn(NPC_049, o7, (float)w->map.rooms[e->room].angle + 180);
		s = npcGet(e->npc[0]);
		if (s) {
			s->scripted = true;
			s->hidden = true;
			s->placed = true;
		}
		e->state2 = -70 * 5;
		return NULL;
	}
	if (!s || e->state2 >= 7) return NULL;
	int d0 = worldRoomDoor(w, e->room, 0), d1 = worldRoomDoor(w, e->room, 1);
	if (e->state2 < 0) {
		if (in) e->state2 = fminf(e->state2 + FRAMES(dt), 0);
		return NULL;
	}
	if (e->state2 == 0) {
		float c[3];
		roomCentre(w, e->room, c);
		if (d0 >= 0) {
			s->pos[0] = w->doors[d0].x + (c[0] - w->doors[d0].x) * 0.2f;
			s->pos[2] = w->doors[d0].z + (c[2] - w->doors[d0].z) * 0.2f;
			s->pos[1] = w->doors[d0].y;
		}
		npcSnapToFloor(w, s);
		s->hidden = false;
		e->state2 = 1;
		e->state3 = 0;
		return NULL;
	}
	float head[3] = { s->pos[0], s->pos[1] + 1.4f, s->pos[2] };
	int sees = npcSeesPlayer(w, s, true);
	if (sees == 1) {
		sfxPlay("room/room2sl049spawn", 1.0f);
		s->scripted = false;
		s->state = 2;
		s->state2 = 70 * 2;
		s->state3 = 0;
		e->state2 = 7;
		return NULL;
	}
	if (sees == 2 && e->state3 > 0) {
		s->currSpeed = s->speed;
		npcAnimate(s, fmaxf(fminf(s->frame, 358), 346), 393, s->currSpeed * 38, true, dt);
		npcWalkTo(w, s, p->pos, FRAMES(s->currSpeed), dt);
		return NULL;
	}

	if (d0 >= 0) {
		float dp[3] = { w->doors[d0].x, w->doors[d0].y, w->doors[d0].z };
		if (dist3(s->pos, dp) < 5.0f && !w->doors[d0].open) {
			sfxPlay3D("door/dooropen079", dp, 10.0f, 1.0f);
			worldToggleDoor(w, d0);
			if (d1 >= 0 && !w->doors[d1].open) worldToggleDoor(w, d1);
		}
	}
	if (e->state2 == 4) {
		npcAnimate(s, 269, 345, 0.2f, true, dt);
		if (!sfxPlaying(e->chan)) e->state2 = 1;
		return NULL;
	}
	int k = (int)e->state3;
	if (k >= 3) {
		s->scripted = false;
		s->state = 2;
		e->state2 = 7;
		return NULL;
	}
	float wp[3];
	if (!eventsRoomObject(w, e->room, route[k], wp)) {
		e->state3 += 1;
		return NULL;
	}
	s->currSpeed = s->speed;
	npcAnimate(s, fmaxf(fminf(s->frame, 358), 346), 393, s->currSpeed * 38, true, dt);
	if (npcWalkTo(w, s, wp, FRAMES(s->currSpeed), dt) || distXZ(s->pos, wp) < 0.4f) {
		e->state3 += 1;
		if (lines[k]) {
			e->chan = sfxPlay3D(lines[k], head, 10.0f, 1.0f);
			e->state2 = 4;
		}
	}
	return NULL;
}

static int s_205Figures;
static bool s_205Screen = true;

static void figures205(World* w, Event* e, const float at[3], int shown)
{
	static const NpcType kind[4] = { NPC_205A, NPC_205B, NPC_205C, NPC_205D };
	float yaw = (float)w->map.rooms[e->room].angle - 90;
	for (int i = 0; i < 4; i++) {
		Npc* n = shown >> i & 1 ? figure(e, i, kind[i], at, yaw) : npcGet(e->npc[i]);
		if (n && n->type == kind[i]) n->hidden = !(shown >> i & 1);
	}
	s_205Figures = shown;
}

static void pose205(Event* e, int i, float from, float to, float speed, bool loop, float dt)
{
	Npc* n = npcGet(e->npc[i]);
	if (n) npcAnimate(n, from, to, speed, loop, dt);
}

static const char* evRoom205(World* w, Event* e, EvPlayer* p, float dt)
{
	float o0[3];
	if (!eventsRoomObject(w, e->room, 0, o0)) return NULL;
	if (!inRoom(w, e, p)) {
		if (e->state > 0) figures205(w, e, o0, 0);
		return NULL;
	}
	int d0 = worldRoomDoor(w, e->room, 0), d1 = worldRoomDoor(w, e->room, 1);
	s_205Screen = true;
	if (e->state == 0) {
		if (d1 >= 0 && w->doors[d1].open) {
			e->state = 1;
			achvGive(ACHV_205);
		}
		return NULL;
	}
	if (e->state < 65) {
		if (distXZ(p->pos, o0) < 2.0f) {
			sfxPlay("scp/205/enter", 1.0f);
			e->state = 65;
			e->state3 = 0;
			figures205(w, e, o0, 7);
			static const float start[3] = { 492, 434, 434 };
			for (int i = 0; i < 3; i++) {
				Npc* n = npcGet(e->npc[i]);
				if (n) n->frame = start[i];
			}
			if (d0 >= 0 && w->doors[d0].open) worldToggleDoor(w, d0);
		}
		if (e->state > 7 && rand() % 300 == 0 && d0 >= 0) worldToggleDoor(w, d0);
		e->state2 += FRAMES(dt);
	}
	sfxLoop3D(&e->chan, "music/205", o0, 12.0f, 0.8f);
	int s = (int)e->state;
	static const struct {
		uint8_t shown;
		uint8_t until;
		float volume;
	} scene[] = { [1] = { 8, 20, 0 }, [3] = { 8, 30, 0 }, [5] = { 8, 40, 0.3f }, [7] = { 12, 60, 0.5f }, [9] = { 14, 80, 1 }, [11] = { 15, 85, 0 } };
	if (s <= 13) figures205(w, e, o0, s == 13 ? 15 : s & 1 ? scene[s].shown : s_205Figures ? s_205Figures : scene[s - 1].shown);
	if (s <= 11 && (s & 1)) {
		if (s == 1) pose205(e, 3, 526, 530, 0.2f, true, dt);
		if (s == 3) pose205(e, 3, 377, 525, 0.2f, true, dt);
		if (s == 5) pose205(e, 3, 228, 376, 0.2f, true, dt);
		if (s == 7) pose205(e, 2, 500, 648, 0.2f, true, dt);
		if (s >= 9) {
			pose205(e, 1, 2, 200, 0.2f, true, dt);
			pose205(e, 2, 4, 125, 0.2f, true, dt);
		}
		if (s == 11) pose205(e, 0, 2, 226, 0.2f, true, dt);
		if (e->state2 > scene[s].until * 70) {
			e->state += 1;
			e->state3 = 0;
			if (scene[s].volume > 0) sfxPlay3D("scp/205/horror", o0, 10.0f, scene[s].volume);
		}
	} else if (s == 13) {
		Npc* woman = npcGet(e->npc[3]);
		if (woman) woman->frame = 227;
		pose205(e, 0, 2, 491, 0.05f, true, dt);
		pose205(e, 1, 197, 433, 0.05f, true, dt);
		pose205(e, 2, 2, 433, 0.05f, true, dt);
	} else if (s == 66) {
		pose205(e, 0, 492, 534, 0.1f, false, dt);
		pose205(e, 1, 434, 466, 0.1f, false, dt);
		pose205(e, 2, 434, 494, 0.1f, false, dt);
		Npc* n = npcGet(e->npc[0]);
		if (!n || n->frame > 533) {
			e->state = 67;
			e->state2 = e->state3 = 0;
		}
	} else if (s == 67) {
		s_205Screen = false;
		if (rand() % 150 == 0) {
			*p->injuries += frand(0.4f, 0.8f);
			bodyDamageSound(3, 4);
			g_body.shake = 0.5f;
			e->state2 = frand(-0.1f, 0.1f);
			e->state3 = frand(-0.1f, 0.1f);
			if (*p->injuries > 5.0f)
				return "The SCP-205 cycle seems to have resumed its normal course after the anomalies observed during "
				       "[REDACTED]. The body of subject D-9341 was discovered inside the chamber. The subject exhibits signs "
				       "of blunt force trauma typical for personnel who have entered the chamber when the lights are off.";
		}
		p->pos[0] += e->state2 * FRAMES(dt);
		p->pos[2] += e->state3 * FRAMES(dt);
		e->state2 = curveValue(0, e->state2, 10, dt);
		e->state3 = curveValue(0, e->state3, 10, dt);
	} else {
		s_205Screen = rand() % 3 != 0;
		e->state3 += FRAMES(dt);
		if (e->state3 > 50) {
			e->state += 1;
			e->state3 = 0;
		}
	}
	return NULL;
}

static Event* s_1123;

bool eventsTouch1123(const World* w, const float pos[3])
{
	for (int i = 0; i < s_nevents; i++) {
		Event* e = &s_events[i];
		if (e->removed || strcmp(defName(e), "room1123") != 0) continue;
		if (worldRoomIndexAt(w, pos) != e->room) return false;
		if (e->state == 0) sfxPlay("scp/1123/touch", 1.0f);
		if (e->state < 1) e->state = 1;
		s_lightBlink = 1.0f;
		return true;
	}
	return false;
}

static void put1123(World* w, EvPlayer* p, const float at[3])
{
	p->pos[0] = at[0];
	p->pos[1] = at[1] + 0.1f;
	p->pos[2] = at[2];
	worldStream(w, p->pos);
}

static const char* evRoom1123(World* w, Event* e, EvPlayer* p, float dt)
{
	s_1123 = e;
	if (!inRoom(w, e, p) && e->state < 2) return NULL;
	float o[14][3], local[3];
	for (int i = 4; i <= 13; i++)
		if (!eventsRoomObject(w, e->room, i, o[i])) return NULL;
	Npc* off = npcGet(e->npc[0]);
	float prev = e->state2;
	int d0 = worldRoomDoor(w, e->room, 0);
	worldWorldToRoom(w, e->room, p->pos, local);
	switch ((int)e->state) {
	case 0:
		s_1123Doors[0] = 10;
		s_1123Doors[1] = 90;
		s_1123Doors[2] = 0;
		break;
	case 1:
		e->state4 = *p->injuries;
		e->state3 = g_body.savedBloodloss;
		off = figure(e, 0, NPC_NAZI, o[6], 0);
		if (off) npcSnapToFloor(w, off);
		put1123(w, p, o[4]);
		*p->injuries = 1.0f;
		g_body.shake = 1.0f;
		g_body.blurTimer = 1200;
		e->state = 2;
		e->state2 = 0;
		break;
	case 2:
		e->state2 += FRAMES(dt);
		g_body.blurTimer = fmaxf(g_body.blurTimer, 100);
		if (off) npcFace(off, p->pos, 3.0f, dt);
		if (e->state2 > 200 && prev <= 200) e->chan = sfxPlay("music/1123", 1.0f);
		if (e->state2 <= 1000) {
			if (local[0] > -310 * RSC) {
				local[0] = -310 * RSC;
				worldRoomToWorld(w, e->room, local, p->pos);
			}
			break;
		}
		if (prev <= 1000) sfxPlay("door/1123dooropen", 1.0f);
		s_1123Doors[1] = curveValue(10, s_1123Doors[1], 40, dt);
		if (e->state2 >= 1040 && prev < 1040 && off) sfxPlay3D("scp/1123/officer1", off->pos, 10.0f, 1.0f);
		if (e->state2 >= 1400 && prev < 1400 && off) sfxPlay3D("scp/1123/officer2", off->pos, 10.0f, 1.0f);
		if (off) npcAnimate(off, 3, 26, 0.2f, true, dt);
		if (dist3(p->pos, o[4]) > 392 * RSC) {
			*p->blinkTimer = -10;
			g_body.blurTimer = 500;
			put1123(w, p, o[5]);
			*p->yaw = -(float)w->map.rooms[e->room].angle + 180;
			e->state = 3;
			e->state2 = 0;
		}
		break;
	case 3:
		if (d0 < 0 || w->doors[d0].openstate > 160) {
			e->chan = sfxPlay("music/1123", 1.0f);
			if (off) {
				memcpy(off->pos, o[7], sizeof(off->pos));
				npcSnapToFloor(w, off);
			}
			e->state = 4;
		}
		break;
	case 4:
		if (d0 >= 0 && w->doors[d0].open && local[0] < 256 * RSC && local[2] < 480 * RSC) worldToggleDoor(w, d0);
		if (s_1123Doors[2] == 0) {
			float at[3] = { o[12][0], o[12][1] + 1.0f, o[12][2] };
			if (distXZ(at, p->pos) < 1.0f) offerUse(e, p, at, 1.5f, 1);
			if (e->pressed == 1) {
				sfxPlay("scp/1123/horror", 1.0f);
				s_1123Doors[1] = 90;
				s_1123Doors[2] = 1;
			}
			break;
		}
		s_1123Doors[2] = curveValue(90, s_1123Doors[2], 40, dt);
		if (s_1123Doors[2] <= 30 || !off) break;
		npcFace(off, p->pos, 3.0f, dt);
		npcAnimate(off, 27, 54, 0.5f, false, dt);
		if (off->frame >= 54) {
			float c[3];
			roomCentre(w, e->room, c);
			c[1] = w->map.rooms[e->room].y + 0.3f;
			put1123(w, p, c);
			*p->blinkTimer = -10;
			g_body.blurTimer = 500;
			*p->injuries = 1.5f;
			e->state = 5;
			e->state2 = 0;
		}
		break;
	case 5:
		e->state2 += FRAMES(dt);
		if (e->state2 > 500) {
			float at[3] = { (o[8][0] + o[12][0]) / 2, o[5][1], (o[8][2] + o[12][2]) / 2 };
			s_1123Doors[0] = 90;
			s_1123Doors[2] = 0;
			put1123(w, p, at);
			fxFloorDecal(w, DECAL_BLOOD_POOL, at, 0.5f);
			if (off) {
				off->pos[0] = (at[0] + o[12][0]) / 2;
				off->pos[1] = at[1];
				off->pos[2] = (at[2] + o[12][2]) / 2;
				npcSnapToFloor(w, off);
				off->chan = sfxPlay3D("scp/1123/officer3", off->pos, 7.0f, 1.0f);
			}
			*p->injuries = 1.5f;
			*p->blinkTimer = -10;
			e->state = 6;
		}
		break;
	case 6:
		if (off) {
			npcFace(off, p->pos, 3.0f, dt);
			npcAnimate(off, 75, 128, 0.04f, true, dt);
		}
		if (!off || !sfxPlaying(off->chan)) {
			sfxPlay("scp/1123/gunshot", 1.0f);
			e->state = 7;
		}
		break;
	case 7: {
		float c[3];
		roomCentre(w, e->room, c);
		c[1] = w->map.rooms[e->room].y + 0.3f;
		put1123(w, p, c);
		g_body.lightFlash = 6;
		g_body.blurTimer = 500;
		s_1123Doors[0] = 0;
		*p->injuries = e->state4;
		g_player.crouch = false;
		for (int s = 0; s < INV_SLOTS; s++)
			if (g_items.inv[s] >= 0 && !strcmp(g_items.tpl[g_items.inv[s]].name, "leaflet")) {
				itemsClearSlot(s);
				break;
			}
		npcRemove(e->npc[0]);
		e->npc[0] = -1;
		achvGive(ACHV_1123);
		e->state = 8;
		break;
	}
	}
	e->pressed = 0;
	return NULL;
}

bool events1123Playing(void) { return s_1123 && s_1123->state >= 1 && s_1123->state < 8; }
bool events205Screen(void) { return s_205Screen; }

static const char* evRoom1lifts(World* w, Event* e, EvPlayer* p, float dt)
{
	(void)dt;
	if (!inRoom(w, e, p)) return NULL;
	for (int i = 0; i < 2; i++) {
		float l[3] = { (i ? -96 : 96) * RSC, 160 * RSC, -64 * RSC }, b[3];
		worldRoomToWorld(w, e->room, l, b);
		offerUse(e, p, b, 1.0f, i + 1);
		if (e->pressed == i + 1) {
			sfxPlay3D("interact/button2", b, 5.0f, 1.0f);
			hudMessage("The elevator appears to be broken.", 5);
		}
	}
	e->pressed = 0;
	return NULL;
}

static const char* evRoom3pit1048(World* w, Event* e, EvPlayer* p, float dt)
{
	float o0[3];
	if (!inRoom(w, e, p) || e->state >= 3 || !eventsRoomObject(w, e->room, 0, o0)) return NULL;
	if (e->state3 < 1) e->state3 = irand(1, 20);
	Npc* n = figure(e, 0, NPC_1048PP, o0, 0);
	if (!n) return NULL;
	npcBearDrawing((int)e->state3);
	n->yaw = yawTo(o0, p->pos);
	if (e->state == 0) {
		n->frame = 317;
		if (dist3(p->pos, o0) < 3.0f && inView(p, o0)) {
			e->state = 1;
			achvGive(ACHV_1048);
		}
	} else {
		npcAnimate(n, 205, 353, 1.0f, true, dt);
		if (dist3(p->pos, o0) < 1.5f) offerUse(e, p, o0, 1.5f, 1);
		if (e->pressed == 1) {
			int slot = -1;
			for (int s = 0; s < INV_SLOTS && slot < 0; s++)
				if (g_items.inv[s] < 0) slot = s;
			if (slot < 0) {
				hudMessage("You cannot carry any more items.", 5);
			} else {
				giveHidden("drawing", "paper", slot);
				g_items.invState[slot] = e->state3;
				npcRemove(e->npc[0]);
				hudMessage("Picked up Drawing.", 3);
				e->state = 3;
			}
		}
	}
	e->pressed = 0;
	return NULL;
}

static Room s_desk, s_drawer;

void eventsStartBodies(int guard)
{
	for (int i = 0; i < s_nevents; i++)
		if (!strcmp(defName(&s_events[i]), "alarm")) {
			s_events[i].npc[0] = guard;
			s_events[i].state4 = 1;
		}
}

static void startPoint(const World* w, const Event* e, float x, float y, float z, float out[3])
{
	float l[3] = { x * RSC, y * RSC, -z * RSC };
	worldRoomToWorld(w, e->room, l, out);
}

static const char* evAlarm(World* w, Event* e, EvPlayer* p, float dt)
{
	float f = FRAMES(dt), at[3], ra = (float)w->map.rooms[e->room].angle;
	startPoint(w, e, 0, 0, -1024, at);
	int exit = nearestDoorTo(w, at);
	if (e->state == 0) {
		if (!inRoom(w, e, p)) return NULL;
		if (exit >= 0) {
			w->doors[exit].open = true;
			w->doors[exit].openstate = 180;
		}
		worldSetDoor(w, worldRoomDoor(w, e->room, 2), true, false);
		if (g_difficulty.saveType == SAVE_ANYWHERE) hudMessage("Press START to open the menu and save.", 4);
		else if (g_difficulty.saveType == SAVE_ON_SCREENS)
			hudMessage("Saving is only permitted on clickable monitors scattered throughout the facility.", 8);
		startPoint(w, e, 0, 77, -256, at);
		e->npc[1] = npcSpawn(NPC_CLASSD, at, ra);
		Npc* sci = npcGet(e->npc[1]);
		npcSetLook(sci, LOOK_SCIENTIST2);
		startPoint(w, e, 0, 77, 528, at);
		e->npc[2] = npcSpawn(NPC_GUARD, at, ra + 180);
		Npc* ulgrin = npcGet(e->npc[2]);
		if (sci) {
			sci->scripted = true;
			sci->frame = 210;
			npcSnapToFloor(w, sci);
		}
		if (ulgrin) {
			ulgrin->scripted = true;
			npcSnapToFloor(w, ulgrin);
		}
		if (e->state4 == 0) {
			startPoint(w, e, 3712 + 40, 384 + 460 + 20, 1312 + 1072 + 256, at);
			spawnBody(w, NPC_GUARD, at, ra + 90, 286);
			startPoint(w, e, 3712 - 80 + 678, 384 + 77, 1312 + 526, at);
			spawnBody(w, NPC_CLASSD, at, ra + 270, 19);
			startPoint(w, e, 3712 - 128 + 768, 384 + 77, 1312 + 320 - 64, at);
			npcSetLook(npcGet(spawnBody(w, NPC_CLASSD, at, ra, 19)), LOOK_CLASSD2);
		}
		npc173SetIdle(1);
		e->state = 1;
		return NULL;
	}

	Npc *fallen = npcGet(e->npc[0]), *sci = npcGet(e->npc[1]), *ulgrin = npcGet(e->npc[2]);
	if (e->state4 != 0 && fallen && fallen->type == NPC_GUARD) {
		fallen->dead = false;
		npcAnimate(fallen, 249, 286, 0.4f, false, dt);
	}
	const char* trig = inRoom(w, e, p) ? worldTrigger(w, p->pos) : "";
	float before = e->state;
	if (!strcmp(trig, "173scene_timer")) e->state += f;
	else if (!strcmp(trig, "173scene_activated")) e->state = fmaxf(e->state, 500);
	if (e->state < 500) {
		float away[3] = { 0, -100, 0 };
		npc173Place(away, 0);
		if (sci) npcAnimate(sci, 210, 235, 0.1f, true, dt);
		if (ulgrin) npcAnimate(ulgrin, 77, 201, 0.2f, true, dt);
	} else {
		e->state += f;
		float t = e->state;
		if (e->state2 == 0) {
			startPoint(w, e, 32, 0, 1072, at);
			if (t < 900 + 280) npc173Place(at, ra + 190);
			bool open = exit >= 0 && w->doors[exit].open;
			if (t > 900 && open) {
				bool firing = ulgrin && ulgrin->state == 1;
				if (before <= 900 && sci) sci->chan = sfxPlay3D("room/intro/whatthe", sci->pos, 10, 1);
				if (sci) {
					sci->currSpeed += (0.008f - sci->currSpeed) * fminf(1, f / 5);
					npcAnimate(sci, 260, 236, -sci->currSpeed * 18, true, dt);
					sci->yaw = ra;
					sci->pos[0] += sinf(sci->yaw * DEG2RAD) * sci->currSpeed * f;
					sci->pos[2] += cosf(sci->yaw * DEG2RAD) * sci->currSpeed * f;
				}
				if (ulgrin && !firing && t > 900 + 175) {
					ulgrin->currSpeed += (0.012f - ulgrin->currSpeed) * fminf(1, f / 5);
					npcAnimate(ulgrin, 76, 39, -ulgrin->currSpeed * 40, true, dt);
					ulgrin->yaw += remainderf(ra - ulgrin->yaw, 360) * fminf(1, f / 15);
					ulgrin->pos[0] += sinf(ra * DEG2RAD) * ulgrin->currSpeed * f;
					ulgrin->pos[2] += cosf(ra * DEG2RAD) * ulgrin->currSpeed * f;
				} else if (ulgrin && !firing) {
					npcAnimate(ulgrin, 77, 201, 0.2f, true, dt);
					if (t > 970) ulgrin->yaw += remainderf(yawTo(ulgrin->pos, at) - ulgrin->yaw, 360) * fminf(1, f / 15);
				}
				if (t >= 900 + 280) {
					startPoint(w, e, -96, 0, 592, at);
					if (before < 900 + 280) {
						sfxPlay("room/intro/light2", 1);
						s_lightBlink = 3;
						playAt("scp/173/stonedrag", at, 10);
						if (p->pos[1] < w->map.rooms[e->room].y + 320 * RSC) *p->blinkTimer = -10;
					}
					npc173Place(at, ra + 190);
					float l[3] = { 0, 0, 0 };
					if (ulgrin) worldWorldToRoom(w, e->room, ulgrin->pos, l);
					if (ulgrin && !firing && l[2] > 1150 * RSC) {
						worldSetDoor(w, exit, false, true);
						s_lightBlink = 3;
						sfxPlay("room/intro/light2", 1);
						*p->blinkTimer = -10;
						playAt("scp/173/stonedrag", at, 10);
						npc173SetIdle(0);
						if (dist3(at, p->pos) < 2.5f && fabsf(p->pos[1] - at[1]) < 1) npc173Place(p->pos, 0);
						else npc173Spawn(w, p->pos);
						hudMessage("Hold Y to run.", 8);
					}
				}
				if (ulgrin) {
					float head[3] = { ulgrin->pos[0], ulgrin->pos[1] + 1, ulgrin->pos[2] }, from[3];
					bool sees = !g_cheats.noTarget && worldLineOfSight(w, head, p->eye);
					if (!sees) ulgrin->state = 0;
					else if (!strcmp(trig, "173scene_end")) ulgrin->state = 1;
					if (ulgrin->state == 1) w->doors[exit].open = true;
					if (ulgrin->state == 1 && dist3(ulgrin->pos, p->pos) < 11 && npcGuardAim(w, ulgrin, p->eye, true, from, dt) &&
					    rand() % 10 < (g_difficulty.aggressive ? 9 : 4) && (bodyShoot(w, from, 1, false) || !g_cheats.god))
						return "Subject D-9341. Cause of death: Gunshot wound to the head. The surveillance tapes confirm that the subject was "
						       "terminated by Agent Ulgrin shortly after the site lockdown was initiated.";
				}
			} else {
				float l[3];
				worldWorldToRoom(w, e->room, p->pos, l);
				if (l[0] < 1384 * RSC) e->state = fmaxf(e->state, 900);
				if (exit >= 0 && w->doors[exit].openstate <= 0) {
					if (sci && sci->type == NPC_CLASSD) npcRemove(e->npc[1]);
					if (ulgrin && ulgrin->type == NPC_GUARD) npcRemove(e->npc[2]);
					e->npc[1] = e->npc[2] = -1;
					e->state2 = 1;
					npc173SetIdle(0);
				}
			}
		}
		if (e->state >= 500 && eventsRoomObject(w, e->room, 0, at) && dist3(at, p->pos) < 2.5f && rand() % 300 == 0) {
			char snd[24];
			snprintf(snd, sizeof(snd), "scp/106/decay%d", 1 + rand() % 3);
			playAt(snd, at, 3);
		}
	}
	if (e->state < 2000 && !sfxPlaying(e->chan)) e->chan = sfxPlay("alarm/alarm", 0.6f);
	if (e->state3 < 11) {
		if (!sfxPlaying(e->chan2)) {
			char snd[24];
			snprintf(snd, sizeof(snd), "alarm/alarm2_%d", (int)++e->state3);
			e->chan2 = sfxPlay(snd, 1.0f);
		} else if ((int)e->state3 == 8) {
			g_body.shake = fmaxf(g_body.shake, 1);
		}
	}
	if (fmodf(e->state, 600) > 300 && fmodf(e->state + f, 600) < 300) {
		int i = (int)floorf((e->state - 5000) / 600) + 1;
		char snd[48];
		if (i == 0) sfxPlay("room/intro/pa/scripted/scripted6", 1.0f);
		if (i > 0 && i < 26) {
			snprintf(snd, sizeof(snd), "room/intro/commotion/commotion%d", i);
			sfxPlay(snd, 1.0f);
		}
		if (i > 26) e->removed = true;
	}
	return NULL;
}

static void alarmDraw(const World* w, const Event* e, const C3D_Mtx* view, int uLoc, C3D_Tex* white)
{
	float o[3], ra = (float)w->map.rooms[e->room].angle, a = fmaxf(e->state - 1300, 0), b = fmaxf(e->state - 1800, 0);
	if (eventsRoomObject(w, e->room, 0, o)) {
		o[1] -= a / 4500;
		worldDrawModelRot(useModel(&s_desk, "romfs:/models/introdesk.scr"), o, ra, fmaxf(e->state - 1320, 0) / 130, -a / 40, 1, view, uLoc, white);
	}
	if (eventsRoomObject(w, e->room, 1, o)) {
		o[1] -= b / 5000;
		float r = fmaxf(e->state - 2040, 0);
		worldDrawModelRot(useModel(&s_drawer, "romfs:/models/introdrawer.scr"), o, ra, r / 135, -r / 43, 1, view, uLoc, white);
	}
}
