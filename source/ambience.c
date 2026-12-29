// SCP: Containment Breach 3DS port. Based on SCP - Containment Breach (CC BY-SA 3.0).

#include "ambience.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "events.h"

#define MAX_EMITTER_DEFS 64
#define MAX_EMITTERS 96

typedef struct {
	char room[24];
	int sound;
	float pos[3], range;
} EmitterDef;

typedef struct {
	int sound, chan;
	float pos[3], range;
} Emitter;

static EmitterDef s_defs[MAX_EMITTER_DEFS];
static Emitter s_emitters[MAX_EMITTERS];
static int s_ndefs, s_nemitters;

void ambienceLoad(void)
{
	FILE* f = fopen("romfs:/ents.txt", "r");
	if (!f) return;
	char line[256];
	while (fgets(line, sizeof(line), f) && s_ndefs < MAX_EMITTER_DEFS) {
		EmitterDef* d = &s_defs[s_ndefs];
		if (sscanf(line, "S\t%23s\t%d\t%f\t%f\t%f\t%f", d->room, &d->sound, &d->pos[0], &d->pos[1], &d->pos[2], &d->range) == 6 && d->sound >= 1 &&
		    d->sound <= 10)
			s_ndefs++;
	}
	fclose(f);
}

void ambienceReset(const World* w)
{
	for (int i = 0; i < s_nemitters; i++) sfxStop(s_emitters[i].chan);
	s_nemitters = 0;
	for (int r = 0; r < w->map.nrooms; r++)
		for (int i = 0; i < s_ndefs && s_nemitters < MAX_EMITTERS; i++) {
			if (strcmp(s_defs[i].room, w->tpl[w->map.rooms[r].tpl].info.name)) continue;
			Emitter* e = &s_emitters[s_nemitters++];
			*e = (Emitter){ .sound = s_defs[i].sound, .chan = -1, .range = s_defs[i].range };
			worldRoomToWorld(w, r, s_defs[i].pos, e->pos);
		}
}

void ambienceUpdate(const World* w, const float pos[3], const float eye[3], float dt)
{
	static const char* rooms[10] = { "ambient/room ambience/rumble", "ambient/room ambience/lowdrone", "ambient/room ambience/pulsing",
		                             "ambient/room ambience/ventilation", "ambient/room ambience/drip", "alarm/alarm",
		                             "ambient/room ambience/895", "ambient/room ambience/fuelpump", "ambient/room ambience/fan",
		                             "ambient/room ambience/servers1" };
	static const char* zones[6] = { "zone1", "zone2", "zone3", "general", "pre-breach", "forest" };
	static const int counts[6] = { 11, 11, 12, 15, 5, 10 };
	static int chan = -1;

	for (int i = 0; i < s_nemitters; i++) {
		Emitter* e = &s_emitters[i];
		float x = e->pos[0] - eye[0], y = e->pos[1] - eye[1], z = e->pos[2] - eye[2];
		if (x * x + y * y + z * z < e->range * e->range) sfxLoop3D(&e->chan, rooms[e->sound - 1], e->pos, e->range, 1);
		else if (e->chan >= 0) {
			sfxStop(e->chan);
			e->chan = -1;
		}
	}

	const char* room = worldRoomAt(w, pos);
	if (!strcmp(room, "pocketdimension") || !strcmp(room, "gatea") || (!strcmp(room, "exit1") && pos[1] > 4)) return;
	float frames = dt * 70;
	bool forest = !strcmp(room, "room860") && pos[1] > 20;
	bool intro = !strcmp(room, "173");
	if (rand() % 100000 < 100000 / 1500 * frames && !sfxPlaying(chan)) {
		int zone = worldRoomZone(w, pos) - 1;
		if (zone < 0 || zone > 2) zone = 0;
		if (rand() % 3 == 0) zone = 3;
		if (intro) zone = 4;
		if (forest) zone = 5;
		char snd[48];
		snprintf(snd, sizeof(snd), "ambient/%s/ambient%d", zones[zone], 1 + rand() % counts[zone]);
		float at[3] = { eye[0] + (rand() % 200 - 100) * 0.01f, forest ? eye[1] : pos[1], eye[2] + (rand() % 200 - 100) * 0.01f };
		chan = sfxPlay3D(snd, at, 10, 1);
	}
	if (rand() % 100000 < 2 * frames && strcmp(room, "room860") && strcmp(room, "room1123") && !intro && strcmp(room, "dimension1499")) {
		char snd[32];
		snprintf(snd, sizeof(snd), "scp/079/broadcast%d", 1 + rand() % 7);
		sfxPlay(snd, 1);
		eventsBlinkLights(1);
	}
}
