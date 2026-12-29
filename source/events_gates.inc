static const char* s_ending;
static bool s_nukeOn;
static Room s_exit1Terrain, s_gateaTunnel;
static bool s_gateMeshes;

const char* eventsTakeEnding(void)
{
	const char* e = s_ending;
	s_ending = NULL;
	return e;
}

void eventsSetNuke(bool on) { s_nukeOn = on; }
bool eventsNuke(void) { return s_nukeOn; }

static Room s_wall[2], s_soldier, s_gun, s_gunBase, s_arm;
static int s_ground, s_wallExtra[2];
static float s_gunYaw, s_gunPitch, s_armYaw, s_armRoll;

static void paint(Room* m, float k)
{
	for (int i = 0; i < m->nsurf; i++) {
		RoomSurface* f = &m->surf[i];
		for (uint32_t v = 0; f->verts && v < f->nverts; v++)
			for (int c = 0; c < 3; c++) f->verts[v].color[c] *= k;
		if (f->verts) GSPGPU_FlushDataCache(f->verts, sizeof(RoomVertex) * f->nverts);
	}
}

static void loadGateMeshes(void)
{
	if (s_gateMeshes) return;
	s_gateMeshes = true;
	roomLoad(&s_exit1Terrain, "romfs:/models/exit1_terrain.scr");
	roomLoad(&s_gateaTunnel, "romfs:/models/gatea_tunnel.scr");
	roomLoad(&s_wall[0], "romfs:/models/gateawall1.scr");
	roomLoad(&s_wall[1], "romfs:/models/gateawall2.scr");
	roomLoad(&s_soldier, "romfs:/models/s2.scr");
	paint(&s_wall[0], 0.1f);
	paint(&s_wall[1], 0.1f);
	paint(&s_soldier, 0);
}

#define CAB_HALF (280.0f * RSC)

static bool inCab(const float pos[3], const float cab[3])
{
	return fabsf(pos[0] - cab[0]) < CAB_HALF && fabsf(pos[2] - cab[2]) < CAB_HALF && fabsf(pos[1] - cab[1]) < CAB_HALF + 0.4f;
}

static float cabClamp(float v) { return fmaxf(fminf(v, CAB_HALF - 0.22f), -CAB_HALF + 0.22f); }

static void ride(float pos[3], const float from[3], const float to[3], float turn)
{
	float dx = pos[0] - from[0], dz = pos[2] - from[2], c = cosf(turn * DEG2RAD), s = sinf(turn * DEG2RAD);
	pos[0] = to[0] + cabClamp(dx * c + dz * s);
	pos[2] = to[2] + cabClamp(dz * c - dx * s);
	pos[1] += to[1] - from[1] + 0.05f;
}

static void elevatorTurn(World* w, Event* e, int d1, int d2, const float cab1[3], const float cab2[3], float turn, float* state,
                         EvPlayer* p, float dt)
{
	if (d1 < 0 || d2 < 0) return;
	Door *a = &w->doors[d1], *b = &w->doors[d2];
	const float* cab[2] = { cab1, cab2 };
	Door* door[2] = { a, b };
	int id[2] = { d1, d2 };

	if (a->open && !b->open && a->openstate >= 180) *state = -1;
	else if (b->open && !a->open && b->openstate >= 180) *state = 1;
	for (int i = 0; i < 2; i++) {
		bool here = door[i]->open && inCab(p->pos, cab[i]);
		if (door[i]->openstate >= 180 && ((door[i]->pressed && here) || door[!i]->pressed)) worldSetDoor(w, id[i], false, true);
		door[i]->elevator = door[i]->open ? (here ? 1 : 3) : a->open || b->open ? 1 : 2;
		door[i]->locked = !here;
	}
	a->pressed = b->pressed = false;
	if (a->open || b->open || a->openstate > 0 || b->openstate > 0) return;

	if (*state == 0) *state = -1;
	int from = *state > 0, to = !from;
	*state += (from ? 1 : -1) * FRAMES(dt);
	bool inside = inCab(p->pos, cab[from]);
	if (inside) {
		if (!sfxPlaying(e->chan2)) e->chan2 = sfxPlay("general/elevator/moving", 1.0f);
		g_body.shake = fmaxf(g_body.shake, sinf(fabsf(*state) / 3 * DEG2RAD) * 0.3f);
	}
	if (fabsf(*state) <= 500) return;

	*state = 0;
	float angle = from ? -turn : turn;
	for (int i = 0; i < MAX_NPCS; i++) {
		Npc* n = npcGet(i);
		if (!n || !inCab(n->pos, cab[from])) continue;
		ride(n->pos, cab[from], cab[to], angle);
		n->yaw += angle;
	}
	float s173[3];
	npc173GetPos(s173);
	if (inCab(s173, cab[from])) {
		ride(s173, cab[from], cab[to], angle);
		npc173Place(s173, 0);
	}
	for (int i = 0; i < g_items.nitems; i++)
		if (g_items.items[i].active && inCab(g_items.items[i].pos, cab[from])) ride(g_items.items[i].pos, cab[from], cab[to], angle);
	if (inside) {
		ride(p->pos, cab[from], cab[to], angle);
		*p->yaw -= angle;
		worldStream(w, p->pos);
	}
	worldSetDoor(w, id[to], true, inside);
	sfxPlay3D("general/elevator/beep", cab[from], 4.0f, 1.0f);
}

static void elevator(World* w, Event* e, int d1, int d2, const float cab1[3], const float cab2[3], float* state, EvPlayer* p, float dt)
{
	elevatorTurn(w, e, d1, d2, cab1, cab2, 0, state, p, dt);
}

static bool elevator096(World* w, Event* e, int door, const float cab[3], float* state, EvPlayer* p, float dt)
{
	Npc* n = npcFind(NPC_096);
	if (!n || n->state == 0 || n->state == 5 || door < 0) return false;
	Door* d = &w->doors[door];
	float t = fmaxf(*state, 0), f = FRAMES(dt) * 1.4f;
	if (t == 0 && !d->open && d->openstate <= 0 && inCab(p->pos, cab)) {
		d->locked = true;
		float yaw = atan2f(-(cab[0] - d->x), -(cab[2] - d->z));
		n->pos[0] = d->x + sinf(yaw) * 0.5f;
		n->pos[1] = d->y;
		n->pos[2] = d->z + cosf(yaw) * 0.5f;
		n->yaw = yaw / DEG2RAD;
		n->state = 6;
		n->frame = 0;
		sfxPlay("scp/096/elevatorslam", 1);
		t = 0.01f;
	}
	if (t > 0) {
		static const float hit[5][3] = { { 1.9f, 2, 7 }, { 4.2f, 4.25f, 1 }, { 5.9f, 5.95f, 1 }, { 7.25f, 7.3f, 1 }, { 8.1f, 8.15f, 1 } };
		for (int i = 0; i < 5; i++)
			if (t + f > hit[i][0] * 70 && t < hit[i][1] * 70) g_body.shake = hit[i][2];
		if (t < 7.25f * 70 && t + f >= 7.25f * 70) {
			d->fast = d->open = true;
			n->state = 4;
			n->lastSeen = 1;
		}
		if (t <= 8.1f * 70) d->openstate = fminf(d->openstate, 20);
		t += f;
	}
	*state = t;
	return true;
}

static int findRoom(const World* w, const char* name)
{
	for (int i = 0; i < w->map.nrooms; i++)
		if (strcmp(roomName(w, i), name) == 0) return i;
	return -1;
}

static void clearNPCs(void)
{
	npcsReset();
	npc173SetIdle(true);
	float far[3] = { 0, -100, 0 };
	npc173Place(far, 0);
}

static void outdoors(World* w, float yaw, int red, int green, float far)
{
	float a = fmaxf(sinf(yaw * DEG2RAD), 0);
	w->fogColor = (200 + (int)(a * red)) << 16 | (200 + (int)(a * green)) << 8 | 200;
	w->fogNear = 5.0f;
	w->fogFar = far;
	w->outdoors = true;
}

static void indoors(World* w)
{
	w->fogColor = 0;
	w->fogNear = w->fogFar = 0;
	w->outdoors = false;
}

static void aimHeli(int npc, const float at[3], float dx, float dy, float dz)
{
	Npc* n = npcGet(npc);
	if (!n || n->type != NPC_APACHE) return;
	n->enemy[0] = at[0] + dx;
	n->enemy[1] = at[1] + dy;
	n->enemy[2] = at[2] - dz;
}

static void setHeli(int npc, int state)
{
	Npc* n = npcGet(npc);
	if (n && n->type == NPC_APACHE) n->state = state;
}

static void circleHeli(int npc, const float mid[3], float y, float angle)
{
	Npc* n = npcGet(npc);
	if (!n) return;
	n->pos[0] = mid[0] + cosf(angle * DEG2RAD) * 6000 * RSC;
	n->pos[1] = y;
	n->pos[2] = mid[2] - sinf(angle * DEG2RAD) * 6000 * RSC;
	n->yaw = angle;
	n->want = 7;
	n->state3 = 20;
}

static void blownDust(const float eye[3], float yaw)
{
	if (rand() % 3) return;
	float at[3] = { eye[0] + frand(-2, 2), eye[1] + frand(0.9f, 2), eye[2] + frand(-2, 2) };
	Particle* q = fxParticle(at, PART_DUST, 0.006f, 0, 300);
	q->speed = frand(0.002f, 0.003f);
	q->sizeChange = -0.00001f;
	fxAim(q, frand(-20, 20), yaw + frand(-15, 15));
}

static int soldier(World* w, NpcType type, const float at[3], const float face[3])
{
	int i = npcSpawn(type, at, yawTo(at, face));
	Npc* n = npcGet(i);
	if (!n) return -1;
	n->scripted = true;
	n->frame = type == NPC_MTF ? 346 : 77;
	npcSnapToFloor(w, n);
	return i;
}

static const char* gateGuard(World* w, Event* e, EvPlayer* p, float dt)
{
	Npc *g = npcGet(e->npc[1]), *heli = npcGet(e->npc[0]);
	float at[3], from[3];
	if (!g || g->type != NPC_GUARD) return NULL;
	if (e->state4 == 0) {
		npcAnimate(g, 77, 201, 0.2f, true, dt);
		if (!g_cheats.noTarget && (dist3(g->pos, p->pos) < 15 || (heli && worldLineOfSight(w, heli->pos, p->eye)))) e->state4 = 1;
		return NULL;
	}
	bool covered = dist3(g->pos, p->pos) < 8.9f || (eventsRoomObject(w, e->room, 5, at) && dist3(at, p->pos) < 16.9f);
	if (dist3(g->pos, p->pos) > 21) g->reload = 8;
	float chance = 0.5f - g_player.speed / 70 * 20 + (rand() % (g_difficulty.aggressive ? 4 : 8) == 0 ? 0.03f : 0);
	if (npcGuardAim(w, g, p->eye, !covered, from, dt) && bodyShoot(w, from, chance, false))
		return "\"Agent G. to control. Eliminated a Class D escapee in Gate B's courtyard.\"";
	return NULL;
}

static float battleShake(float t)
{
	static const float at[][3] = { { 0.6f, 0.7f, 0.5f }, { 3.2f, 3.3f, 0.5f }, { 6.1f, 6.2f, 0.5f }, { 10.8f, 10.9f, 0.5f }, { 12.1f, 12.3f, 1 }, { 13.3f, 13.5f, 1.5f },
		                           { 16.5f, 18.5f, 3 }, { 21.5f, 24, 2 }, { 25.5f, 27, 2 }, { 31, 31.5f, 0.5f }, { 35, 36.5f, 1.5f }, { 39.5f, 39.8f, 1 }, { 42, 42.2f, 0.5f } };
	for (int i = 0; i < (int)(sizeof(at) / sizeof(at[0])); i++)
		if (t > at[i][0] && t < at[i][1]) return at[i][2];
	return 0;
}

static void battle(World* w, Event* e, float before)
{
	float t = e->state / 70, ms = t * 1000, o11[3], o19[3], o7[3];
#define PASSED(sec) (before < (sec) * 70 && e->state >= (sec) * 70)
	g_body.shake = fmaxf(g_body.shake, battleShake(t));
	if (PASSED(35)) sfxPlay("ending/gateb/detonatingalphawarheads", 1);
	if ((t < 40 || e->state5 > 0) && eventsRoomObject(w, e->room, 11, o11)) {
		static const float speed[3][3] = { { 25, 85, 9 }, { 23, 83, 5 }, { 20, 80, 3.5f } };
		static const int who[3] = { 0, 2, 3 };
		for (int i = 0; i < 3; i++) {
			Npc* n = npcGet(e->npc[who[i]]);
			if (!n || n->state > 3) continue;
			aimHeli(e->npc[who[i]], o11, sinf(ms / speed[i][0] * DEG2RAD) * 3, cosf(ms / speed[i][1] * DEG2RAD) + speed[i][2], cosf(ms / speed[i][0] * DEG2RAD) * 3);
		}
	} else if (t > 42 && eventsRoomObject(w, e->room, 19, o19)) {
		aimHeli(e->npc[0], o19, 4, 4, 4);
		aimHeli(e->npc[2], o19, 0, 0, 0);
	}
	Npc* hit = npcGet(e->npc[3]);
	if (hit && PASSED(26.5f)) {
		s_armYaw = w->map.rooms[e->room].angle + frand(-10, 10);
		s_armRoll = 180;
		e->state3 = hit->pos[0];
		e->state2 = hit->pos[2];
	} else if (t > 26.5f && s_armRoll < 340) {
		float was = s_armRoll;
		s_armRoll += (5 + fabsf(sinf(was * DEG2RAD)) * 2) * (e->state - before);
		if (hit && was < 270 && s_armRoll >= 270) {
			sfxPlay("character/apache/crash1", 1);
			hit->state = 4;
			hit->state2 = 1;
			fxGas(hit->pos, GAS_CRASH);
			if (eventsRoomObject(w, e->room, 7, o7)) aimHeli(e->npc[3], o7, 0, -2.5f, 0);
			for (int i = 0; i < 24; i++) {
				bool big = i < 8;
				Particle* q = fxParticle(hit->pos, PART_SMOKE, big ? frand(0.5f, 1) : 0.02f, big ? -0.1f : 0.003f, 200);
				q->speed = big ? 0.01f : 0.04f;
				q->sizeChange = big ? 0.01f : 0;
				q->alphaChange = -0.005f;
				fxAim(q, frand(0, 360), frand(0, 360));
			}
		}
	}
	if (hit && hit->state >= 4 && fmodf(before, 6) > fmodf(e->state, 6)) {
		Particle* q = fxParticle(hit->pos, PART_SMOKE, 0.03f, -0.18f, 250);
		q->speed = 0.004f;
		q->sizeChange = frand(0.005f, 0.007f);
		q->alphaChange = -0.004f;
		fxAim(q, -80 + frand(-45, 45), frand(0, 360));
	}
	if (t >= 45 && t < 75 && !sfxPlaying(e->chan)) e->chan = sfxPlay("ending/gateb/siren", 1);
#undef PASSED
}

static void surrounded(World* w, Event* e, EvPlayer* p, float dt)
{
	float f = FRAMES(dt);
	bool caught = e->state3 > 0;
	for (int k = 4; k < 7 && !caught; k++) {
		Npc* n = npcGet(e->npc[k]);
		if (n && dist3(n->pos, p->pos) < 3) {
			sfxPlay("ending/gateb/playerdetect", 1);
			caught = true;
		}
	}
	for (int k = 4; k < 7; k++) {
		Npc* n = npcGet(e->npc[k]);
		if (n) npcSoldier(w, n, p->pos, caught, dt);
	}
	if (!caught) return;
	e->state3 += f;
	g_body.unableToMove = true;
	if (e->state3 > 500) {
		sfxPlay("ending/gateb/gunshot", 1);
		s_ending = "B3";
	}
}

static const char* evExit1(World* w, Event* e, EvPlayer* p, float dt)
{
	if (s_ending) return NULL;
	int d0 = worldRoomDoor(w, e->room, 0), d1 = worldRoomDoor(w, e->room, 1);
	float cab1[3], cab2[3];
	if (e->state < 2 && eventsRoomObject(w, e->room, 8, cab1) && eventsRoomObject(w, e->room, 9, cab2)) {
		cab1[1] += 0.3f;
		cab2[1] += 0.3f;
		if (!elevator096(w, e, d0, cab1, &e->state2, p, dt)) elevator(w, e, d0, d1, cab1, cab2, &e->state2, p, dt);
	}

	float local[3], at[3];
	worldWorldToRoom(w, e->room, p->pos, local);
	if (!inRoom(w, e, p) || local[1] <= 1040.0f * RSC) {
		if (e->state >= 1 && w->outdoors) indoors(w);
		return NULL;
	}
	float ra = (float)w->map.rooms[e->room].angle;
	outdoors(w, -*p->yaw, 50, 30, 45);
	blownDust(p->eye, ra - 90);
	loadGateMeshes();
	if (s_ground < 0 && eventsRoomObject(w, e->room, 0, at)) s_ground = worldAddExtra(w, &s_exit1Terrain, at[0], at[1], at[2], ra, true);

	float mid[3];
	roomCentre(w, e->room, mid);
	if (e->state == 0) {
		clearNPCs();
		e->npc[0] = npcSpawn(NPC_APACHE, mid, 0);
		setHeli(e->npc[0], 1);
		circleHeli(e->npc[0], mid, 14000 * RSC, 0);
		if (eventsRoomObject(w, e->room, 4, at)) {
			at[1] += 0.2f;
			e->npc[1] = soldier(w, NPC_GUARD, at, p->pos);
		}
		e->state = 1;
	}
	float before = e->state;
	if (e->state < 2) {
		Npc* heli = npcGet(e->npc[0]);
		if (heli && heli->state < 2) {
			e->state5 = fmodf(e->state5 + FRAMES(dt), 3600);
			circleHeli(e->npc[0], mid, 14000 * RSC, e->state5 / 10);
		}
		if (eventsRoomObject(w, e->room, 10, at) && dist3(p->pos, at) < 320 * RSC) {
			e->state = 2;
			e->state5 = 0;
			for (int k = 2; k <= 3; k++) {
				int d = worldRoomDoor(w, e->room, k);
				if (d < 0) continue;
				w->doors[d].open = false;
				w->doors[d].locked = true;
			}
			for (int k = 2; k <= 3; k++)
				if (eventsRoomObject(w, e->room, k == 2 ? 9 : 7, at)) {
					at[1] += k == 2 ? 0.5f : -2;
					e->npc[k] = npcSpawn(NPC_APACHE, at, 0);
					setHeli(e->npc[k], 3);
				}
			setHeli(e->npc[0], 3);
			sfxPlay("ending/gateb/682battle", 1);
		}
		return gateGuard(w, e, p, dt);
	}

	e->state += FRAMES(dt);
	battle(w, e, before);
	if (e->state5 == 1) {
		surrounded(w, e, p, dt);
	} else if (e->state5 == 2) {
		if (g_body.explosionTimer > 150) s_ending = "B2";
	} else if (e->state >= 75 * 70) {
		sfxStop(e->chan);
		if (s_nukeOn) {
			g_body.explosionTimer = fmaxf(g_body.explosionTimer, 0.1f);
			e->state5 = 2;
		} else {
			sfxPlay("ending/gateb/alphawarheadsfail", 1);
			float o18[3], a[3], b[3];
			if (eventsRoomObject(w, e->room, 18, o18))
				for (int i = 0; i < 2; i++) {
					float q[3] = { o18[0] + i * 0.4f, o18[1] + 0.29f, o18[2] - i * 0.4f };
					e->npc[4 + i] = soldier(w, NPC_MTF, q, p->pos);
				}
			int d2 = worldRoomDoor(w, e->room, 2), d3 = worldRoomDoor(w, e->room, 3), d5 = worldRoomDoor(w, e->room, 5);
			if (d2 >= 0 && d3 >= 0) {
				memcpy(a, &w->doors[d2].x, sizeof(a));
				memcpy(b, &w->doors[d3].x, sizeof(b));
				float q[3] = { (a[0] + b[0]) / 2, a[1] + 0.29f, (a[2] + b[2]) / 2 };
				e->npc[6] = soldier(w, NPC_MTF, q, p->pos);
			}
			worldSetDoor(w, d5, true, true);
			e->state = 85 * 70;
			e->state3 = 0;
			e->state5 = 1;
		}
	}
	return gateGuard(w, e, p, dt);
}

static int s_gateaDoor = -1;

static const char* evGateaentrance(World* w, Event* e, EvPlayer* p, float dt)
{
	int ga = findRoom(w, "gatea");
	if (ga < 0) {
		e->removed = true;
		return NULL;
	}
	if (s_gateaDoor < 0) {
		float dl[3] = { 1544 * RSC, 0, 64 * RSC };
		s_gateaDoor = worldAddRoomDoor(w, ga, dl, 90, DOOR_NORMAL);
	}
	float cab1[3], cab2[3];
	if (!eventsRoomObject(w, e->room, 0, cab1)) return NULL;
	cab1[1] += 0.3f;
	float cl[3] = { 1848 * RSC, 240 * RSC, 64 * RSC };
	worldRoomToWorld(w, ga, cl, cab2);
	int d0 = worldRoomDoor(w, e->room, 0);
	if (!elevator096(w, e, d0, cab1, &e->state, p, dt)) elevator(w, e, d0, s_gateaDoor, cab1, cab2, &e->state, p, dt);
	return NULL;
}

static void sunBurst(const float at[3], float y)
{
	for (int i = 0; i < 2; i++) {
		float c[3] = { at[0], y, at[2] };
		Particle* q = fxParticle(c, PART_SUN, 8, 0, 50);
		q->speed = 0.15f + i * 0.1f;
		q->alpha = 0.5f;
	}
}

static void oldMan(World* w, Event* e, EvPlayer* p, float before, float dt)
{
	float f = FRAMES(dt), o3[3], o4[3], eye[3];
	Npc* old = npcFind(NPC_106);
	if (!old || e->state4 >= 4 || !eventsRoomObject(w, e->room, 3, o3) || !eventsRoomObject(w, e->room, 4, o4)) return;
	if (e->state4 == 0) {
		old->scripted = old->hidden = true;
		if (e->state < 350) return;
		old->hidden = false;
		memcpy(old->pos, o3, sizeof(o3));
		old->yaw = yawTo(o3, o4);
		old->frame = 110;
		old->currSpeed = 0;
		Decal* d = fxFloorDecal(w, DECAL_CORROSION, o3, 0.05f);
		if (d) d->sizeChange = 0.001f;
		sfxPlay("horror/horror5", 1);
		sfxPlay("scp/106/decay0", 1);
		e->state4 = 1;
	}
	if (e->state4 == 1) {
		npcAnimate(old, 110, 259, 0.15f, false, dt);
		if (old->frame >= 258.5f) e->state4 = 2;
		return;
	}
	float d = distXZ(old->pos, o4);
	bool under = e->state4 == 3 ? fmodf(before, 160) <= 50 && fmodf(e->state, 160) > 50 : fmodf(before, 100) <= 50 && fmodf(e->state, 100) > 50;
	if (under) {
		Decal* q = fxFloorDecal(w, DECAL_CORROSION, old->pos, e->state4 == 3 ? 0.05f : 0.2f);
		if (q) q->sizeChange = 0.004f;
	}
	if (e->state4 == 2) {
		float speed = old->speed * 5 * d / (5 * d + 10);
		old->currSpeed += (speed - old->currSpeed) * fminf(1, f / 10);
		npcAnimate(old, 284, 333, old->currSpeed * 43, true, dt);
		npcWalkTo(w, old, o4, old->currSpeed * 70, dt);
		for (int i = 2; i < 5; i++) {
			setHeli(e->npc[i], 3);
			aimHeli(e->npc[i], old->pos, 0, 5, 0);
		}
		if (d < 15 && e->state5 == 0) {
			e->state5 = 1;
			sfxPlay("ending/gatea/franklin", 1);
		}
		if (d < 8.5f) {
			if (e->state2 == 0) sfxPlay("ending/gatea/hidturret", 1);
			float was = e->state2;
			e->state2 += f;
			float muzzle[3];
			if (was < 7.5f * 70 && e->state2 >= 7.5f * 70 && eventsRoomObject(w, e->room, 9, muzzle)) {
				float a = s_gunYaw * DEG2RAD, c = cosf(s_gunPitch * DEG2RAD);
				float chest[3] = { old->pos[0], old->pos[1] + 0.4f, old->pos[2] };
				muzzle[0] += sinf(a) * 176 * RSC - sinf(a) * c * 512 * RSC;
				muzzle[1] = w->map.rooms[e->room].y + (992 + 288 + 92 - 512 * sinf(s_gunPitch * DEG2RAD)) * RSC;
				muzzle[2] += cosf(a) * 176 * RSC - cosf(a) * c * 512 * RSC;
				fxParticle(chest, PART_SUN, 7, 0, 6.7f * 70)->speed = 0;
				fxParticle(muzzle, PART_SUN, 2, 0, 6.7f * 70)->speed = 0;
			} else if (e->state2 >= 7.5f * 70 && e->state2 < 14.3f * 70) {
				g_body.shake = fmaxf(g_body.shake, 0.5f);
				if (eventsRoomObject(w, e->room, 9, eye)) {
					float dx = eye[0] - p->pos[0], dz = eye[2] - p->pos[2], y = *p->yaw * DEG2RAD;
					g_body.lightFlash = dx * sinf(y) - dz * cosf(y) > hypotf(dx, dz) * 0.7f ? 0.8f : 0.3f;
				}
			}
			for (int i = 0; i < 1 + rand() % 4 - (int)(d / 3); i++) {
				float at[3] = { old->pos[0], old->pos[1] + frand(0.4f, 0.9f), old->pos[2] };
				Particle* q = fxParticle(at, PART_SMOKE, 0.006f, -0.002f, 40);
				q->speed = 0.005f;
				q->alpha = 0.8f;
				q->alphaChange = -0.01f;
				fxAim(q, -frand(70, 110), frand(0, 360));
			}
		}
		if (d < 0.4f) {
			e->state4 = 3;
			e->state5 = 1;
			old->frame = 259;
			playAt("ending/gatea/106retreat", old->pos, 35);
		}
		return;
	}
	npcAnimate(old, 259, 110, -0.1f, false, dt);
	e->state5 += f;
	old->pos[1] += (o3[1] - e->state5 / 4500 - old->pos[1]) * fminf(1, f / 100);
	if (e->state5 > 700) {
		old->hidden = true;
		e->state4 = 4;
		for (int i = 5; i < 9; i++) npcHunt(npcGet(e->npc[i]), p->pos);
		for (int i = 2; i < 5; i++) setHeli(e->npc[i], 2);
	}
}

static void tunnelMouth(World* w, Event* e, EvPlayer* p, float dt)
{
	float f = FRAMES(dt), o11[3], o15[3], mid[3];
	if (!eventsRoomObject(w, e->room, 11, o11)) return;
	bool level = fabsf(p->pos[1] - o11[1]) < 1;
	float d = distXZ(p->pos, o11);
	if (e->state3 == 0) {
		if (!level || d >= 12) return;
		Npc* old = npcFind(NPC_106);
		if (old) old->hidden = old->scripted = true;
		e->state4 = 4;
		if (eventsRoomObject(w, e->room, 15, o15))
			for (int i = 5; i < 9; i++) {
				Npc* n = npcGet(e->npc[i]);
				if (!n) continue;
				n->scripted = true;
				n->pos[0] = o15[0] + (i - 6) * 0.3f;
				n->pos[1] = o15[1];
				n->pos[2] = o15[2] - (i - 6) * 0.3f;
				npcSnapToFloor(w, n);
				if (i == 5) playAt("character/mtf/thereheis1", n->pos, 25);
			}
		worldSetDoor(w, worldRoomDoor(w, e->room, 2), true, true);
		for (int i = 2; i < 5; i++) {
			if (npcGet(e->npc[i])) npcRemove(e->npc[i]);
			e->npc[i] = -1;
		}
		e->state3 = 1;
	} else if (e->state3 == 1) {
		for (int i = 5; i < 9; i++) {
			Npc* n = npcGet(e->npc[i]);
			if (!n || !n->scripted) continue;
			if (dist3(n->pos, p->pos) > 4) npcSoldier(w, n, p->pos, false, dt);
			else npcHunt(n, p->pos);
		}
		if (!level || d >= 7) return;
		playAt("ending/gatea/bell1", o11, 20);
		sunBurst(o11, p->eye[1]);
		g_body.shake = g_body.lightFlash = 1;
		for (int i = 5; i < 9; i++)
			if (npcGet(e->npc[i])) npcGet(e->npc[i])->scripted = true;
		e->state3 = 2;
	} else {
		float before = e->state3, t = e->state3 += f;
		g_player.stamina = -5;
		g_body.blurTimer = sinf(t * 0.7f * DEG2RAD) * 1000;
		g_body.zoom = sinf(t * 0.8f * DEG2RAD) * 80;
		roomCentre(w, e->room, mid);
		if (dist3(p->pos, o11) < 6.5f) {
			p->pos[0] += (o11[0] - p->pos[0]) * fminf(1, f / fmaxf(d * 80, 1));
			p->pos[2] += (mid[2] - p->pos[2]) * fminf(1, f / fmaxf(d * 80, 1));
		}
		if (t > 50 && t < 230) {
			float s = sinf((t - 50) * DEG2RAD);
			g_body.shake = s * 3;
			for (int i = 0; i < 2; i++)
				if (s_wallExtra[i] >= 0) w->extras[s_wallExtra[i]].yaw += (i ? 0.85f : -0.85f) * s * f;
			int d2 = worldRoomDoor(w, e->room, 2);
			for (int i = 5; i < 9 && d2 >= 0; i++) {
				Npc* n = npcGet(e->npc[i]);
				if (!n) continue;
				n->pos[0] += (w->doors[d2].x - n->pos[0]) * fminf(1, f / 50);
				n->pos[2] += (w->doors[d2].z - n->pos[2]) * fminf(1, f / 50);
			}
		}
		if (before < 230 && t >= 230) e->chan2 = sfxPlay("ending/gatea/ci", 1);
		if (t >= 230 && !sfxPlaying(e->chan2)) {
			sfxPlay("ending/gatea/bell2", 1);
			s_ending = "A1";
		}
	}
}

static void arrest(World* w, Event* e, EvPlayer* p, float dt)
{
	float mid[3];
	roomCentre(w, e->room, mid);
	bool caught = e->state2 >= 2;
	for (int i = 5; i < 9 && !caught; i++) {
		Npc* n = npcGet(e->npc[i]);
		caught = n && !g_cheats.noTarget && dist3(n->pos, p->pos) < 6;
	}
	if (caught && e->state2 < 2) {
		e->chan2 = sfxPlay("ending/gatea/stoprightthere", 1);
		e->state2 = 2;
	}
	for (int i = 5; i < 9; i++) {
		Npc* n = npcGet(e->npc[i]);
		float to[3] = { mid[0] - 1 + 2 * (i % 2), p->pos[1], mid[2] + 2 * (i % 2) };
		if (n) npcSoldier(w, n, caught ? p->pos : to, caught || distXZ(n->pos, to) < 0.5f, dt);
	}
	if (!caught) return;
	g_body.unableToMove = true;
	if (sfxPlaying(e->chan2)) return;
	sfxPlay("room/intro/bang3", 1);
	s_ending = "A2";
}

static const char* evGatea(World* w, Event* e, EvPlayer* p, float dt)
{
	if (s_ending) return NULL;
	if (!inRoom(w, e, p)) {
		if (e->state > 0 && w->outdoors) indoors(w);
		return NULL;
	}
	outdoors(w, 90 - *p->yaw, 40, 20, 30);
	loadGateMeshes();
	float ra = (float)w->map.rooms[e->room].angle, base = w->map.rooms[e->room].y, mid[3], o3[3], at[3];
	roomCentre(w, e->room, mid);
	if (s_ground < 0) {
		s_ground = worldAddExtra(w, &s_gateaTunnel, mid[0], base, mid[2], ra, true);
		for (int i = 0; i < 2; i++)
			if (eventsRoomObject(w, e->room, 13 + i, at)) s_wallExtra[i] = worldAddExtra(w, &s_wall[i], at[0], at[1], at[2], ra, true);
	}
	if (!eventsRoomObject(w, e->room, 3, o3)) return NULL;
	bool contained = eventsContained106();

	if (e->state == 0) {
		for (int i = 0; i < MAX_NPCS; i++)
			if (npcGet(i) && npcGet(i)->type != NPC_106) npcRemove(i);
		npc173SetIdle(true);
		float far[3] = { 0, -100, 0 };
		npc173Place(far, 0);
		if (!contained && !npcFind(NPC_106)) npcSpawn(NPC_106, far, 0);
		for (int i = 0; i < 9; i++) {
			int obj = i < 2 ? i + 5 : i < 5 ? 3 : i < 7 ? i + 2 : i;
			e->npc[i] = -1;
			if (!eventsRoomObject(w, e->room, obj, at)) continue;
			if (contained && i == 5) {
				if (!eventsRoomObject(w, e->room, 15, at)) continue;
				at[0] += 0.2f;
				at[2] -= 0.2f;
			} else if (i >= 7) {
				at[0] += 0.8f;
				at[2] -= 0.8f;
			}
			if (i >= 2 && i < 5) {
				e->npc[i] = npcSpawn(NPC_APACHE, at, 0);
				setHeli(e->npc[i], !contained);
			} else {
				e->npc[i] = soldier(w, i < 2 ? NPC_GUARD : NPC_MTF, at, o3);
			}
		}
		s_gunYaw = 48;
		s_gunPitch = 40;
		if (!contained) sfxPlay("ending/gatea/106escape", 1);
		e->state = 1;
	}
	float before = e->state;
	e->state += FRAMES(dt);
	for (int i = 2; i < 5; i++) {
		Npc* n = npcGet(e->npc[i]);
		if (n && n->type == NPC_APACHE && n->state < 2) circleHeli(e->npc[i], o3, base + 11, e->state / 10 + 120 * i);
	}
	for (int i = 0; i < 2; i++)
		if (npcGet(e->npc[i])) npcAnimate(npcGet(e->npc[i]), 77, 201, 0.2f, true, dt);
	Npc* old = npcFind(NPC_106);
	bool walking = old && !old->hidden && e->state4 > 0 && e->state4 < 4;
	for (int i = 5; i < 9 && !contained && e->state3 == 0; i++) {
		Npc* n = npcGet(e->npc[i]);
		if (n && n->scripted) npcSoldier(w, n, walking ? old->pos : o3, true, dt);
	}
	if (walking && eventsRoomObject(w, e->room, 9, at)) {
		float f = FRAMES(dt), want = atan2f(base + 1280 * RSC - old->pos[1], distXZ(at, old->pos)) / DEG2RAD;
		s_gunYaw += remainderf(yawTo(at, old->pos) - s_gunYaw, 360) * fminf(1, f / 150);
		s_gunPitch += (want - s_gunPitch) * fminf(1, f / 200);
	}
	if (contained) {
		if (e->state >= 350) arrest(w, e, p, dt);
	} else {
		oldMan(w, e, p, before, dt);
		if (e->state >= 350) tunnelMouth(w, e, p, dt);
	}
	return NULL;
}

static void gatesDraw(const World* w, const Event* e, const C3D_Mtx* view, int uLoc, C3D_Tex* white)
{
	float at[3], y;
	if (e->state == 0 || !w->outdoors) return;
	lightsTint(w, g_player.pos);
	if (!strcmp(defName(e), "exit1")) {
		if (e->state > 26.5f * 70 && s_armRoll < 340) {
			float pos[3] = { e->state3, w->map.rooms[e->room].y + 12192 * RSC, e->state2 };
			if (e->state5 == 0) worldDrawModelRot(useModel(&s_arm, "romfs:/models/682arm.scr"), pos, s_armYaw, 0, s_armRoll, 1, view, uLoc, white);
		}
	} else if (eventsRoomObject(w, e->room, 9, at)) {
		at[1] = w->map.rooms[e->room].y + 992 * RSC;
		worldDrawModelRot(useModel(&s_gunBase, "romfs:/models/lightgunbase.scr"), at, s_gunYaw, 0, 0, 1, view, uLoc, white);
		at[0] += sinf(s_gunYaw * DEG2RAD) * 176 * RSC;
		at[1] += 288 * RSC;
		at[2] += cosf(s_gunYaw * DEG2RAD) * 176 * RSC;
		worldDrawModelRot(useModel(&s_gun, "romfs:/models/lightgun.scr"), at, s_gunYaw, s_gunPitch, 0, 1, view, uLoc, white);
		if (e->state3 >= 2 && eventsRoomObject(w, e->room, 11, at)) {
			y = at[1];
			worldDrawModelRot(&s_soldier, at, yawTo(at, g_player.pos), 0, 0, 1, view, uLoc, white);
			static const float others[3][2] = { { -3968, -1920 }, { -4160, -1920 }, { -4064, -2112 } };
			for (int i = 0; i < 3; i++) {
				float l[3] = { others[i][0] * RSC, 0, -others[i][1] * RSC };
				worldRoomToWorld(w, e->room, l, at);
				at[1] = y;
				worldDrawModelRot(&s_soldier, at, 0, 0, 0, 1, view, uLoc, white);
			}
		}
	}
	roomSetTint(NULL);
}
