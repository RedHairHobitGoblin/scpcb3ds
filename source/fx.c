#include "fx.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "body.h"
#include "room.h"
#include "wear.h"

#define DEG2RAD ((float)M_PI / 180.0f)
#define FRAMES(dt) ((dt) * 70.0f)
#define MAX_DECALS 320
#define MAX_PARTICLES 200
#define MAX_EMITTERS 48
#define MAX_QUADS 700
#define MAX_ROOM_DECALS 256
#define MAX_ROOM_EMITTERS 24
#define MAX_ROOM_FLAGS 64
#define EMIT_EVERY 4.0f

typedef struct {
	char room[32];
	int variant, id, blend;
	float pos[3], pitch, yaw, size, alpha;
} RoomDecal;

typedef struct {
	char room[32];
	bool vent;
	float pos[3], dir[3];
	float rand, speed, sizeChange, alphaChange, gravity, size, life;
	int image;
} RoomEmitter;

typedef struct {
	bool active;
	int def, room;
	float pos[3], dir[3];
	float timer;
	int chan;
} Emitter;

static RoomDecal s_roomDecals[MAX_ROOM_DECALS];
static int s_nroomDecals;
static RoomEmitter s_roomEmitters[MAX_ROOM_EMITTERS + 5] = {
	[MAX_ROOM_EMITTERS + GAS_CELL] = { .rand = 7, .speed = 0.03f, .sizeChange = 0.003f, .alphaChange = -0.008f, .gravity = -0.2f, .size = 0.03f, .life = 200 },
	[MAX_ROOM_EMITTERS + GAS_TESTROOM] = { .rand = 5, .speed = 0.042f, .sizeChange = 0.0025f, .alphaChange = -0.008f, .gravity = -0.2f, .size = 0.03f, .life = 200 },
	[MAX_ROOM_EMITTERS + GAS_TUNNEL] = { .rand = 10, .speed = 0.06f, .sizeChange = 0.007f, .alphaChange = -0.008f, .gravity = -0.2f, .size = 0.05f, .life = 200 },
	[MAX_ROOM_EMITTERS + GAS_CRASH] = { .rand = 45, .speed = 0.03f, .sizeChange = 0.006f, .alphaChange = -0.004f, .gravity = -0.18f, .size = 0.03f, .life = 400 },
	[MAX_ROOM_EMITTERS + GAS_035] = { .rand = 15, .speed = 0.05f, .sizeChange = 0.007f, .alphaChange = -0.006f, .gravity = -0.24f, .size = 0.03f, .life = 200 },
};
static int s_nroomEmitters;
static struct {
	char room[32];
	int noDecals;
} s_flags[MAX_ROOM_FLAGS];
static int s_nflags;

static Decal s_decals[MAX_DECALS];
static int s_nextDecal;
static Particle s_parts[MAX_PARTICLES];
static int s_nextPart;
static Emitter s_emitters[MAX_EMITTERS];
static int s_nemitters;

static float frand(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }

typedef struct {
	char key[12];
	C3D_Tex tex;
	bool ok;
} FxTex;
static FxTex s_tex[80];
static int s_ntex;
static C3D_Tex s_ramp;

typedef struct {
	C3D_Tex* tex;
	uint8_t blend;
	uint16_t first;
} Quad;

static RoomVertex* s_verts[2];
static uint16_t* s_index;
static Quad s_quads[MAX_QUADS];
static int s_buf, s_used, s_pending;

C3D_Tex* fxTexture(const char* key)
{
	for (int i = 0; i < s_ntex; i++)
		if (!strcmp(s_tex[i].key, key)) return s_tex[i].ok ? &s_tex[i].tex : NULL;
	if (s_ntex >= (int)(sizeof(s_tex) / sizeof(s_tex[0]))) return NULL;
	FxTex* t = &s_tex[s_ntex++];
	snprintf(t->key, sizeof(t->key), "%s", key);
	char path[48];
	snprintf(path, sizeof(path), "romfs:/fx/%s.t3d", key);
	t->ok = textureLoad(&t->tex, path, false);
	return t->ok ? &t->tex : NULL;
}

void fxLoad(void)
{
	for (int i = 0; i < 2; i++) s_verts[i] = linearAlloc(sizeof(RoomVertex) * 4 * MAX_QUADS);
	s_index = linearAlloc(sizeof(uint16_t) * 6 * MAX_QUADS);
	for (int q = 0; s_index && q < MAX_QUADS; q++) {
		static const uint16_t order[6] = { 0, 1, 2, 0, 2, 3 };
		for (int k = 0; k < 6; k++) s_index[q * 6 + k] = q * 4 + order[k];
	}
	if (s_index) GSPGPU_FlushDataCache(s_index, sizeof(uint16_t) * 6 * MAX_QUADS);
	if (C3D_TexInit(&s_ramp, 64, 8, GPU_A8)) {
		uint8_t* d = s_ramp.data;
		for (int tile = 0; tile < 8; tile++)
			for (int i = 0; i < 64; i++) {
				int x = (i & 1) | ((i >> 1) & 2) | ((i >> 2) & 4);
				d[tile * 64 + i] = (uint8_t)((tile * 8 + x) * 255 / 63);
			}
		C3D_TexFlush(&s_ramp);
		C3D_TexSetFilter(&s_ramp, GPU_LINEAR, GPU_LINEAR);
		C3D_TexSetWrap(&s_ramp, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	}

	FILE* f = fopen("romfs:/ents.txt", "r");
	if (!f) return;
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		if (line[0] == 'E' && s_nroomDecals < MAX_ROOM_DECALS) {
			RoomDecal* d = &s_roomDecals[s_nroomDecals];
			if (sscanf(line, "E\t%31[^\t]\t%d\t%d\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%d", d->room, &d->variant, &d->id, &d->pos[0],
			           &d->pos[1], &d->pos[2], &d->pitch, &d->yaw, &d->size, &d->alpha, &d->blend) == 11)
				s_nroomDecals++;
		} else if (line[0] == 'F' && s_nroomEmitters < MAX_ROOM_EMITTERS) {
			RoomEmitter* e = &s_roomEmitters[s_nroomEmitters];
			memset(e, 0, sizeof(*e));
			if (sscanf(line, "F\t%31[^\t]\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%f\t%d\t%f", e->room, &e->pos[0], &e->pos[1],
			           &e->pos[2], &e->dir[0], &e->dir[1], &e->dir[2], &e->rand, &e->speed, &e->sizeChange, &e->alphaChange,
			           &e->gravity, &e->size, &e->image, &e->life) == 15)
				s_nroomEmitters++;
		} else if (line[0] == 'V' && s_nroomEmitters < MAX_ROOM_EMITTERS) {
			RoomEmitter* e = &s_roomEmitters[s_nroomEmitters];
			memset(e, 0, sizeof(*e));
			if (sscanf(line, "V\t%31[^\t]\t%f\t%f\t%f", e->room, &e->pos[0], &e->pos[1], &e->pos[2]) == 4) {
				e->vent = true;
				e->dir[1] = 1;
				e->rand = 4;
				e->speed = 0.022f;
				e->size = 0.2f;
				e->sizeChange = 0.004f;
				e->alphaChange = -0.024f;
				e->life = 45;
				e->image = PART_SMOKE2;
				s_nroomEmitters++;
			}
		} else if (line[0] == 'K' && s_nflags < MAX_ROOM_FLAGS) {
			int cones;
			if (sscanf(line, "K\t%31[^\t]\t%d\t%d", s_flags[s_nflags].room, &s_flags[s_nflags].noDecals, &cones) == 3) s_nflags++;
		}
	}
	fclose(f);
}

void fxBeginFrame(void)
{
	s_buf ^= 1;
	s_used = s_pending = 0;
}

Decal* fxDecal(int id, const float pos[3], float pitch, float yaw, float size)
{
	Decal* d = NULL;
	for (int i = 0; i < MAX_DECALS && !d; i++)
		if (!s_decals[i].active) d = &s_decals[i];
	if (!d) {
		d = &s_decals[s_nextDecal];
		s_nextDecal = (s_nextDecal + 1) % MAX_DECALS;
	}
	memset(d, 0, sizeof(*d));
	d->active = true;
	d->id = id;
	memcpy(d->pos, pos, sizeof(d->pos));
	d->pitch = pitch;
	d->yaw = yaw;
	d->size = size;
	d->maxSize = 1;
	d->alpha = 1;
	d->rgb[0] = d->rgb[1] = d->rgb[2] = 150;
	return d;
}

Decal* fxFloorDecal(const World* w, int id, const float pos[3], float size)
{
	float probe[3] = { pos[0], pos[1] + 0.2f, pos[2] };
	float y = worldRayDown(w, probe, 3.0f);
	if (!isfinite(y)) return NULL;
	float at[3] = { pos[0], y + 0.006f + frand(0, 0.004f), pos[2] };
	return fxDecal(id, at, 90, frand(0, 360), size);
}

Decal* fxBloodDrip(const World* w, const float feet[3], float size)
{
	float p[3] = { feet[0] + frand(-0.05f, 0.05f), feet[1], feet[2] + frand(-0.05f, 0.05f) };
	return fxFloorDecal(w, DECAL_DRIP + rand() % 2, p, size);
}

void fxDecalsClearNear(const float pos[3], float range, int id)
{
	for (int i = 0; i < MAX_DECALS; i++) {
		Decal* d = &s_decals[i];
		float dx = d->pos[0] - pos[0], dy = d->pos[1] - pos[1], dz = d->pos[2] - pos[2];
		if (d->active && (id < 0 || d->id == id) && dx * dx + dy * dy + dz * dz < range * range) d->active = false;
	}
}

Particle* fxParticle(const float pos[3], int image, float size, float gravity, float life)
{
	Particle* p = &s_parts[s_nextPart];
	s_nextPart = (s_nextPart + 1) % MAX_PARTICLES;
	memset(p, 0, sizeof(*p));
	p->active = true;
	p->image = image;
	memcpy(p->pos, pos, sizeof(p->pos));
	p->dir[2] = -1;
	p->gravity = gravity * 0.004f;
	p->size = size;
	p->alpha = 1;
	p->life = life;
	p->spin = frand(0, 360);
	p->rgb[0] = p->rgb[1] = p->rgb[2] = 255;
	return p;
}

void fxAim(Particle* p, float pitch, float yaw)
{
	float cp = cosf(pitch * DEG2RAD);
	p->dir[0] = -sinf(yaw * DEG2RAD) * cp;
	p->dir[1] = -sinf(pitch * DEG2RAD);
	p->dir[2] = -cosf(yaw * DEG2RAD) * cp;
}

void fxBurst(const float pos[3], int image, int count, float size, float speed, float life)
{
	for (int i = 0; i < count; i++) {
		Particle* p = fxParticle(pos, image, size * frand(0.7f, 1.3f), 0.2f, life);
		p->speed = speed * frand(0.5f, 1.0f);
		p->alphaChange = -1.0f / life;
		fxAim(p, frand(-90, 90), frand(0, 360));
	}
}

void fxMuzzleFlash(const float pos[3])
{
	Particle* p = fxParticle(pos, PART_FLASH, frand(0.08f, 0.1f), 0, 5);
	p->alphaChange = -0.15f;
}

void fxSparks(const float pos[3])
{
	for (int i = 0; i < 14; i++) {
		float at[3] = { pos[0] + frand(-0.1f, 0.1f), pos[1] + frand(-0.1f, 0.1f), pos[2] + frand(-0.1f, 0.1f) };
		Particle* p = fxParticle(at, PART_ELECTRIC, frand(0.03f, 0.0625f), 0.25f, frand(20, 30));
		p->speed = frand(0.01f, 0.0375f);
		p->alphaChange = -0.035f;
		p->rgb[0] = 170;
		p->rgb[1] = 190;
		fxAim(p, frand(-90, 90), frand(0, 360));
	}
}

static bool roomHasDecals(const char* name)
{
	for (int i = 0; i < s_nflags; i++)
		if (!strcmp(s_flags[i].room, name)) return !s_flags[i].noDecals;
	return true;
}

void fxReset(const World* w)
{
	for (int i = 0; i < s_nemitters; i++) sfxStop(s_emitters[i].chan);
	memset(s_decals, 0, sizeof(s_decals));
	memset(s_parts, 0, sizeof(s_parts));
	s_nemitters = s_nextDecal = 0;
	for (int r = 0; r < w->map.nrooms; r++) {
		const char* name = w->tpl[w->map.rooms[r].tpl].info.name;
		float angle = (float)w->map.rooms[r].angle;
		int variant = worldRoomVariant(w, r);
		for (int i = 0; i < s_nroomDecals; i++) {
			const RoomDecal* d = &s_roomDecals[i];
			if (strcmp(d->room, name) || (d->variant >= 0 && d->variant != variant)) continue;
			float wp[3];
			worldRoomToWorld(w, r, d->pos, wp);
			Decal* o = fxDecal(d->id, wp, d->pitch, d->yaw + angle, d->size);
			o->alpha = d->alpha;
			if (d->blend == 2) o->blend = FX_MULTIPLY;
		}
		for (int i = 0; i < s_nroomEmitters && s_nemitters < MAX_EMITTERS; i++) {
			const RoomEmitter* d = &s_roomEmitters[i];
			if (strcmp(d->room, name)) continue;
			Emitter* e = &s_emitters[s_nemitters++];
			memset(e, 0, sizeof(*e));
			e->active = true;
			e->def = i;
			e->room = r;
			e->chan = -1;
			worldRoomToWorld(w, r, d->pos, e->pos);
			float a = angle * DEG2RAD, c = cosf(a), s = sinf(a);
			e->dir[0] = d->dir[0] * c + d->dir[2] * s;
			e->dir[1] = d->dir[1];
			e->dir[2] = -d->dir[0] * s + d->dir[2] * c;
		}
		if (w->map.rooms[r].offGrid || !roomHasDecals(name)) continue;
		float c[3] = { w->map.rooms[r].gx * 8.0f, 0, -w->map.rooms[r].gy * 8.0f };
		if (rand() % 4 == 0) {
			float p[3] = { c[0] + frand(-2, 2), 0.006f, c[2] + frand(-2, 2) };
			fxDecal(2 + rand() % 2, p, 90, frand(0, 360), frand(0.1f, 0.4f))->alpha = frand(0.85f, 0.95f);
		}
		if (rand() % 4 == 0) {
			float p[3] = { c[0] + frand(-2, 2), 0.005f, c[2] + frand(-2, 2) };
			fxDecal(DECAL_CORROSION, p, 90, frand(0, 360), frand(0.5f, 0.7f))->alpha = frand(0.7f, 0.85f);
		}
	}
}

void fxGas(const float pos[3], int kind)
{
	if (s_nemitters >= MAX_EMITTERS) return;
	Emitter* e = &s_emitters[s_nemitters++];
	memset(e, 0, sizeof(*e));
	e->active = true;
	e->def = MAX_ROOM_EMITTERS + kind;
	e->chan = -1;
	memcpy(e->pos, pos, sizeof(e->pos));
	e->dir[1] = kind == GAS_CRASH ? 1 : -1;
}

void fxGasSet(const float pos[3], int kind, bool on)
{
	for (int i = 0; i < s_nemitters; i++) {
		Emitter* e = &s_emitters[i];
		if (e->def != MAX_ROOM_EMITTERS + kind || memcmp(e->pos, pos, sizeof(e->pos))) continue;
		e->active = on;
		return;
	}
	if (on) fxGas(pos, kind);
}

static void emit(Emitter* e)
{
	const RoomEmitter* d = &s_roomEmitters[e->def];
	Particle* p = fxParticle(e->pos, d->image, d->size, d->gravity, d->life);
	float up[3] = { 0, 1, 0 };
	if (fabsf(e->dir[1]) > 0.9f) {
		up[0] = 1;
		up[1] = 0;
	}
	float u[3] = { e->dir[1] * up[2] - e->dir[2] * up[1], e->dir[2] * up[0] - e->dir[0] * up[2], e->dir[0] * up[1] - e->dir[1] * up[0] };
	float ul = sqrtf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
	for (int k = 0; k < 3; k++) u[k] /= ul;
	float v[3] = { e->dir[1] * u[2] - e->dir[2] * u[1], e->dir[2] * u[0] - e->dir[0] * u[2], e->dir[0] * u[1] - e->dir[1] * u[0] };
	float a = tanf(frand(-d->rand, d->rand) * DEG2RAD), b = tanf(frand(-d->rand, d->rand) * DEG2RAD), l = 0;
	for (int k = 0; k < 3; k++) {
		p->dir[k] = e->dir[k] + u[k] * a + v[k] * b;
		l += p->dir[k] * p->dir[k];
	}
	for (int k = 0; k < 3; k++) p->dir[k] /= sqrtf(l);
	p->speed = d->speed;
	p->sizeChange = d->sizeChange;
	p->alphaChange = d->alphaChange;
}

void fxUpdate(World* w, const float player[3], float dt)
{
	float f = FRAMES(dt);
	g_body.inSmoke = false;
	for (int i = 0; i < s_nemitters && !w->isolated; i++) {
		Emitter* e = &s_emitters[i];
		float dx = fabsf(e->pos[0] - player[0]), dz = fabsf(e->pos[2] - player[2]), dy = fabsf(e->pos[1] - player[1]);
		if (!e->active || fmaxf(dx, dz) > 9.0f || dy > 6.0f) {
			if (e->chan >= 0) sfxStop(e->chan);
			e->chan = -1;
			continue;
		}
		e->timer += f;
		if (e->timer >= EMIT_EVERY) {
			e->timer = fmodf(e->timer, EMIT_EVERY);
			emit(e);
		}
		if (s_roomEmitters[e->def].vent) continue;
		sfxLoop3D(&e->chan, "general/hiss", e->pos, 10.0f, 0.7f);
		if (dx * dx + dz * dz < 0.8f * 0.8f && dy < 5.0f && !g_wear.gasMask && !g_wear.hazmat && !g_wear.mask1499) g_body.inSmoke = true;
	}

	if (rand() % 35 == 0) {
		float a = frand(0, 2 * (float)M_PI), r = frand(0.5f, 1.0f);
		float p[3] = { player[0] + sinf(a) * r, player[1] + 0.6f + frand(-0.5f, 0.5f), player[2] + cosf(a) * r };
		Particle* q = fxParticle(p, PART_DUST, 0.002f, 0, 300);
		q->speed = 0.001f;
		q->sizeChange = -0.00001f;
		fxAim(q, frand(-20, 20), frand(0, 360));
	}

	for (int i = 0; i < MAX_PARTICLES; i++) {
		Particle* p = &s_parts[i];
		if (!p->active) continue;
		p->yspeed -= p->gravity * f;
		for (int k = 0; k < 3; k++) p->pos[k] += p->dir[k] * p->speed * f;
		p->pos[1] += p->yspeed * f;
		p->alpha = fminf(1, p->alpha + p->alphaChange * f);
		p->size += p->sizeChange * f;
		p->life -= f;
		if (p->life <= 0 || p->size < 0.00001f || p->alpha <= 0) p->active = false;
	}

	for (int i = 0; i < MAX_DECALS; i++) {
		Decal* d = &s_decals[i];
		if (!d->active) continue;
		if (d->sizeChange != 0) {
			d->size += d->sizeChange * f;
			if (d->id == DECAL_CORROSION && d->sizeChange > 0) {
				d->timer -= f;
				if (d->timer <= 0) {
					float a = frand(0, 2 * (float)M_PI), r = frand(0, d->size);
					float p[3] = { d->pos[0] + cosf(a) * r, d->pos[1] - 0.0005f, d->pos[2] + sinf(a) * r };
					fxDecal(DECAL_CORROSION_SMALL, p, d->pitch, frand(0, 360), frand(0.1f, 0.5f));
					char snd[24];
					snprintf(snd, sizeof(snd), "scp/106/decay%d", 1 + rand() % 3);
					sfxPlay3D(snd, d->pos, 10.0f, frand(0.1f, 0.5f));
					d->timer = frand(50, 100);
				}
			}
			if (d->size >= d->maxSize) {
				d->size = d->maxSize;
				d->sizeChange = 0;
			}
		}
		if (d->alphaChange != 0) d->alpha = fminf(1, d->alpha + d->alphaChange * f);
		if (d->life > 0) d->life = fmaxf(d->life - f, 5);
		if (d->size <= 0 || d->alpha <= 0 || d->life == 5) d->active = false;
	}
}

void fxQuad(C3D_Tex* tex, FxBlend blend, const float c[4][3], const float uv[4], const uint8_t rgb[3], float alpha)
{
	if (!tex || !s_verts[s_buf] || s_used + s_pending >= MAX_QUADS || alpha <= 0.004f) return;
	int q = s_used + s_pending++;
	s_quads[q] = (Quad){ tex, blend, q };
	RoomVertex* v = s_verts[s_buf] + q * 4;
	for (int i = 0; i < 4; i++) {
		memcpy(v[i].pos, c[i], sizeof(v[i].pos));
		v[i].uv0[0] = (i == 1 || i == 2) ? uv[2] : uv[0];
		v[i].uv0[1] = i >= 2 ? uv[3] : uv[1];
		v[i].uv1[0] = 0.5f / 64 + fminf(alpha, 1.0f) * 63.0f / 64;
		v[i].uv1[1] = 0.5f;
		v[i].color[0] = rgb[0];
		v[i].color[1] = rgb[1];
		v[i].color[2] = rgb[2];
		v[i].color[3] = 255;
	}
}

static const float s_uvFull[4] = { 0, 1, 1, 0 };
static float s_right[3], s_up[3];

static void corners(float c[4][3], const float pos[3], const float r[3], const float u[3], float hw, float hh)
{
	static const float sx[4] = { -1, 1, 1, -1 }, sy[4] = { 1, 1, -1, -1 };
	for (int i = 0; i < 4; i++)
		for (int k = 0; k < 3; k++) c[i][k] = pos[k] + r[k] * sx[i] * hw + u[k] * sy[i] * hh;
}

void fxSprite(C3D_Tex* tex, FxBlend blend, const float pos[3], float half, float spin, const uint8_t rgb[3], float alpha)
{
	float cs = cosf(spin * DEG2RAD), sn = sinf(spin * DEG2RAD), r[3], u[3], c[4][3];
	for (int k = 0; k < 3; k++) {
		r[k] = s_right[k] * cs + s_up[k] * sn;
		u[k] = s_up[k] * cs - s_right[k] * sn;
	}
	corners(c, pos, r, u, half, half);
	fxQuad(tex, blend, c, s_uvFull, rgb, alpha);
}

void fxPlane(C3D_Tex* tex, FxBlend blend, const float pos[3], float pitch, float yaw, float hw, float hh, const uint8_t rgb[3], float alpha)
{
	float cy = cosf(yaw * DEG2RAD), sy = sinf(yaw * DEG2RAD), cp = cosf(pitch * DEG2RAD), sp = sinf(pitch * DEG2RAD);
	float r[3] = { cy, 0, -sy }, u[3] = { -sy * sp, cp, -cy * sp }, c[4][3];
	corners(c, pos, r, u, hw, hh);
	fxQuad(tex, blend, c, s_uvFull, rgb, alpha);
}

static int quadOrder(const void* a, const void* b)
{
	const Quad *x = a, *y = b;
	if (x->blend != y->blend) return (int)x->blend - (int)y->blend;
	if (x->tex != y->tex) return x->tex < y->tex ? -1 : 1;
	return (int)x->first - (int)y->first;
}

void fxPlaneFrame(C3D_Tex* tex, FxBlend blend, const float pos[3], float yaw, float hw, float hh, int frame, int frames)
{
	static const uint8_t full[3] = { 255, 255, 255 };
	float r[3] = { cosf(yaw * DEG2RAD), 0, -sinf(yaw * DEG2RAD) }, u[3] = { 0, 1, 0 }, c[4][3];
	float uv[4] = { frame / (float)frames, 1, (frame + 1) / (float)frames, 0 };
	corners(c, pos, r, u, hw, hh);
	fxQuad(tex, blend, c, uv, full, 1);
}

void fxFlush(const C3D_Mtx* view, int uLoc, bool depthTest)
{
	if (!s_pending) return;
	Quad* q = s_quads + s_used;
	int n = s_pending;
	qsort(q, n, sizeof(Quad), quadOrder);
	GSPGPU_FlushDataCache(s_verts[s_buf] + s_used * 4, sizeof(RoomVertex) * 4 * n);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc, view);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_DepthTest(depthTest, depthTest ? GPU_GEQUAL : GPU_ALWAYS, GPU_WRITE_COLOR);
	C3D_BufInfo* bi = C3D_GetBufInfo();
	BufInfo_Init(bi);
	BufInfo_Add(bi, s_verts[s_buf], sizeof(RoomVertex), 4, 0x3210);
	C3D_TexBind(1, &s_ramp);
	for (int k = 0; k < 6; k++) C3D_TexEnvInit(C3D_GetTexEnv(k));
	C3D_TexEnv* e = C3D_GetTexEnv(0);
	C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
	C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
	C3D_TexEnvSrc(e, C3D_Alpha, GPU_TEXTURE0, GPU_TEXTURE1, 0);
	C3D_TexEnvFunc(e, C3D_Alpha, GPU_MODULATE);
	int lastBlend = -1;
	for (int i = 0; i < n;) {
		int run = i + 1;
		while (run < n && q[run].tex == q[i].tex && q[run].blend == q[i].blend) run++;
		if (q[i].blend != lastBlend) {
			lastBlend = q[i].blend;
			C3D_TexEnv* fog = C3D_GetTexEnv(1);
			C3D_TexEnvInit(fog);
			if (lastBlend == FX_ALPHA || lastBlend == FX_SMOKE) {
				C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
				if (lastBlend == FX_ALPHA) roomFogEnv(fog);
			} else if (lastBlend == FX_ADD) {
				C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
				C3D_TexEnvSrc(fog, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR, 0);
				C3D_TexEnvOpRgb(fog, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR);
				C3D_TexEnvFunc(fog, C3D_RGB, GPU_MODULATE);
			} else {
				C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_COLOR, GPU_ZERO, GPU_ZERO, GPU_ONE);
			}
		}
		C3D_TexBind(0, q[i].tex);
		for (int k = i; k < run;) {
			int span = k + 1;
			while (span < run && q[span].first == q[span - 1].first + 1) span++;
			C3D_DrawElements(GPU_TRIANGLES, (span - k) * 6, C3D_UNSIGNED_SHORT, s_index + q[k].first * 6);
			k = span;
		}
		i = run;
	}
	s_used += n;
	s_pending = 0;
	C3D_CullFace(GPU_CULL_FRONT_CCW);
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}

void fxSky(const float eye[3], float yaw, const C3D_Mtx* view, int uLoc)
{
	static const char* key[5] = { "skyback", "skyleft", "skyfront", "skyright", "skyup" };
	static const uint8_t white[3] = { 255, 255, 255 };
	static const float side[4][2] = { { -1, 1 }, { 1, 1 }, { 1, -1 }, { -1, -1 } }, uv[4] = { 0.002f, 0.998f, 0.998f, 0.002f };
	for (int f = 0; f < 5; f++) {
		float c[4][3], a = (yaw + (f < 4 ? f * 90 : 0)) * DEG2RAD, s = sinf(a), k = cosf(a);
		for (int i = 0; i < 4; i++) {
			float x = side[i][0] * 2, y = f < 4 ? side[i][1] * 2 : 2, z = f < 4 ? 2 : side[i][1] * -2;
			c[i][0] = eye[0] + x * k + z * s;
			c[i][1] = eye[1] + y;
			c[i][2] = eye[2] + z * k - x * s;
		}
		fxQuad(fxTexture(key[f]), FX_ALPHA, c, uv, white, 1);
	}
	fxFlush(view, uLoc, false);
}

void fxDraw(World* w, const C3D_Mtx* view, int uLoc, const float cam[3], float yaw, float pitch, float viewDist, bool mainView)
{
	(void)w;
	float yr = yaw * DEG2RAD, pr = pitch * DEG2RAD;
	float fwd[3] = { sinf(yr) * cosf(pr), sinf(pr), -cosf(yr) * cosf(pr) };
	s_right[0] = cosf(yr);
	s_right[1] = 0;
	s_right[2] = sinf(yr);
	s_up[0] = -sinf(yr) * sinf(pr);
	s_up[1] = cosf(pr);
	s_up[2] = cosf(yr) * sinf(pr);

	char key[8];
	for (int i = 0; i < MAX_DECALS; i++) {
		const Decal* d = &s_decals[i];
		if (!d->active) continue;
		float dx = d->pos[0] - cam[0], dy = d->pos[1] - cam[1], dz = d->pos[2] - cam[2];
		float reach = viewDist + d->size;
		if (fabsf(dy) > 5 || dx * dx + dz * dz > reach * reach || dx * fwd[0] + dy * fwd[1] + dz * fwd[2] < -d->size - 0.3f) continue;
		snprintf(key, sizeof(key), "d%d", d->id);
		fxPlane(fxTexture(key), d->blend, d->pos, d->pitch, d->yaw, d->size, d->size, d->rgb, d->alpha);
	}
	fxFlush(view, uLoc, true);

	static const bool additive[PART_COUNT] = { [PART_FLASH] = true, [PART_DUST] = true, [PART_HG] = true, [PART_SUN] = true, [PART_SPARK] = true, [PART_ELECTRIC] = true };
	for (int i = 0; i < MAX_PARTICLES; i++) {
		const Particle* p = &s_parts[i];
		if (!p->active) continue;
		float dx = p->pos[0] - cam[0], dy = p->pos[1] - cam[1], dz = p->pos[2] - cam[2];
		if (dx * dx + dz * dz > viewDist * viewDist * 2.25f || dx * fwd[0] + dy * fwd[1] + dz * fwd[2] < 0.03f) continue;
		snprintf(key, sizeof(key), "p%d", p->image);
		fxSprite(fxTexture(key), additive[p->image] ? FX_ADD : FX_SMOKE, p->pos, p->size, p->spin, p->rgb, p->alpha);
	}
	fxFlush(view, uLoc, true);
	(void)mainView;
}

void fxSave(FILE* f) { fwrite(s_decals, sizeof(s_decals), 1, f); }
bool fxRestore(FILE* f) { return fread(s_decals, sizeof(s_decals), 1, f) == 1; }
