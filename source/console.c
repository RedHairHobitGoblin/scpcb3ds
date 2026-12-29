// SCP: Containment Breach 3DS port. Based on SCP - Containment Breach (CC BY-SA 3.0).

#include "difficulty.h"
#include "console.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achv.h"
#include "audio.h"
#include "body.h"
#include "events.h"
#include "fx.h"
#include "hud.h"
#include "intro.h"
#include "items.h"
#include "npc.h"
#include "npc173.h"
#include "pd.h"
#include "player.h"
#include "wear.h"

#ifdef DEBUG_TOOLS
char g_testDrink[16];
#endif

#define P g_player

Cheats g_cheats;
static char s_lines[CONSOLE_LINES][64];

void consoleReset(void) { memset(&g_cheats, 0, sizeof(g_cheats)); }

const char* consoleLine(int i) { return s_lines[i]; }

void consolePrint(const char* fmt, ...)
{
	memmove(s_lines[0], s_lines[1], sizeof(s_lines[0]) * (CONSOLE_LINES - 1));
	va_list a;
	va_start(a, fmt);
	vsnprintf(s_lines[CONSOLE_LINES - 1], sizeof(s_lines[0]), fmt, a);
	va_end(a);
}

static bool is(const char* cmd, const char* names)
{
	size_t n = strlen(cmd);
	for (const char* s = names; s;) {
		const char* bar = strchr(s, '|');
		size_t len = bar ? (size_t)(bar - s) : strlen(s);
		if (len == n && !strncmp(s, cmd, n)) return true;
		s = bar ? bar + 1 : NULL;
	}
	return false;
}

static bool toggled(const char* arg, bool now)
{
	if (is(arg, "on|1|true")) return true;
	if (is(arg, "off|0|false")) return false;
	return !now;
}

static int spawnItem(const char* name)
{
	float at[3] = { P.pos[0], playerEyeHeight(), P.pos[2] };
	for (int i = 0; i < g_items.ntpl; i++)
		if (!strcmp(g_items.tpl[i].name, name) || !strcmp(g_items.tpl[i].tempname, name))
			return itemsSpawnAt(g_items.tpl[i].name, g_items.tpl[i].tempname, at);
	return -1;
}

static void spawnNpc(const World* w, const char* name, const char* state)
{
	static const struct {
		const char* names;
		NpcType type;
		int state;
	} kinds[] = {
		{ "008|008zombie", NPC_SURGEON, 1 },
		{ "049|scp049|scp-049", NPC_049, 2 },
		{ "049-2|0492|scp-049-2|scp049-2|049zombie", NPC_ZOMBIE, 1 },
		{ "066|scp066|scp-066", NPC_066, 0 },
		{ "096|scp096|scp-096", NPC_096, 0 },
		{ "106|scp106|scp-106|larry", NPC_106, 1 },
		{ "372|scp372|scp-372", NPC_372, 0 },
		{ "513-1|5131|scp513-1|scp-513-1", NPC_5131, 0 },
		{ "939|scp939|scp-939", NPC_939, 0 },
		{ "966|scp966|scp-966", NPC_966, 0 },
		{ "1048-a|scp1048-a|scp-1048-a|scp1048a|scp-1048a", NPC_1048A, 0 },
		{ "class-d|classd|d", NPC_CLASSD, 0 },
		{ "guard", NPC_GUARD, 0 },
		{ "mtf", NPC_MTF, 0 },
	};
	if (is(name, "173|scp173|scp-173|statue")) {
		npc173Place(P.pos, 0);
		consolePrint("SCP-173 spawned.");
		return;
	}
	if (is(name, "860-2|8602|scp860-2|scp-860-2")) {
		consolePrint("SCP-860-2 cannot be spawned with the console. Sorry!");
		return;
	}
	for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
		if (!is(name, kinds[i].names)) continue;
		Npc* n = npcGet(npcSpawn(kinds[i].type, P.pos, 0));
		if (!n) {
			consolePrint("There are too many NPCs already.");
			return;
		}
		n->state = state[0] ? atoi(state) : kinds[i].state;
		npcSnapToFloor(w, n);
		consolePrint("%s spawned.", name);
		return;
	}
	consolePrint("NPC type not found.");
}

static void joints(void)
{
	for (int i = 1; i <= 20; i++) {
		float a = i * 18 * (float)M_PI / 180, r = 0.3f + rand() % 20 * 0.01f;
		float at[3] = { P.pos[0] + cosf(a) * r, playerEyeHeight(), P.pos[2] + sinf(a) * r };
		if (rand() % 2) itemsSpawnAt("some scp-420-j", "420", at);
		else itemsSpawnAt("joint", "420s", at);
	}
	sfxPlay("music/420j", 1.0f);
}

static bool teleport(World* w, const char* name)
{
	if (is(name, "895|scp-895")) name = "coffin";
	if (is(name, "scp-914")) name = "914";
	if (is(name, "offices|office")) name = "room2offices";
	for (int r = 0; r < w->map.nrooms; r++) {
		if (strcmp(w->tpl[w->map.rooms[r].tpl].info.name, name)) continue;
		float l[3] = { 0, 0.7f, 0 };
		worldRoomToWorld(w, r, l, P.pos);
		worldStream(w, P.pos);
		return true;
	}
	return false;
}

const char* consoleRun(World* w, const char* input)
{
	static const char* help[] = { "status, teleport [room], tele [x] [y] [z], tp, noclip",
		                          "godmode, heal, injure [n], infect [n], revive, kill",
		                          "infinitestamina, notarget, sanic, setblinkeffect [n] [t]",
		                          "spawnitem [name], spawn [npc] [state], 420",
		                          "spawnradio, spawnnvg, spawnnav, spawnparticles",
		                          "disable173, enable173, teleport173, 173state",
		                          "disable106, enable106, teleport106, 106state",
		                          "reset096, 096state, unlockexits [a/b]",
		                          "toggle_warhead_lever, seteventstate [a] [b] [c]",
		                          "ending [name], playmusic [name], stopsound",
		                          "camerafog [near] [far], showfps, 427state [n]",
		                          "giveachievement [n], halloween" };
	char line[96], *arg;
	int n = 0;
	for (; input[n] && n < (int)sizeof(line) - 1; n++) line[n] = (char)tolower((unsigned char)input[n]);
	line[n] = 0;
	if (!line[0]) return NULL;
	g_cheats.used = true;
	consolePrint("> %.60s", input);
	arg = strchr(line, ' ');
	if (arg) *arg++ = 0;
	else arg = line + n;
	const char* c = line;
	float a = 0, b = 0, d = 0;
	int given = sscanf(arg, "%f %f %f", &a, &b, &d);
	Npc* old = npcFind(NPC_106);

	if (is(c, "help|?")) {
		for (size_t i = 0; i < sizeof(help) / sizeof(help[0]); i++) consolePrint("%s", help[i]);
	} else if (is(c, "status")) {
		consolePrint("Coordinates: %.2f, %.2f, %.2f", P.pos[0], P.pos[1], -P.pos[2]);
		consolePrint("Rotation: %.1f, %.1f", -P.pitch, -P.yaw);
		consolePrint("Room: %s", worldRoomAt(w, P.pos));
		eventsConsoleStatus(w, P.pos);
		consolePrint("Stamina: %.0f  Blinktimer: %.0f", P.stamina, P.blinkTimer);
		consolePrint("Injuries: %.2f  Bloodloss: %.2f", P.injuries, P.bloodloss);
	} else if (is(c, "ending")) {
		eventsSetEnding(arg);
		g_cheats.resume = true;
	} else if (is(c, "injure")) P.injuries = a;
	else if (is(c, "infect")) g_wear.infect = a;
	else if (is(c, "heal")) P.injuries = P.bloodloss = 0;
	else if (is(c, "teleport")) {
		if (!teleport(w, arg)) consolePrint("Room not found.");
	} else if (is(c, "spawnitem")) {
		int it = spawnItem(arg);
		if (it < 0) consolePrint("Item not found.");
		else consolePrint("%s spawned.", g_items.tpl[g_items.items[it].tpl].name);
	} else if (is(c, "106speed")) {
		if (old) old->speed = a / 100;
		consolePrint("106's speed set to %s", arg);
	} else if (is(c, "173state")) {
		float at[3];
		npc173GetPos(at);
		consolePrint("SCP-173: %.1f, %.1f, %.1f  Idle: %d", at[0], at[1], -at[2], npc173IsIdle());
	} else if (is(c, "106state|096state")) {
		Npc* o = c[0] == '1' ? old : npcFind(NPC_096);
		if (o) consolePrint("SCP-%s: %.1f, %.1f, %.1f  State: %d", c[0] == '1' ? "106" : "096", o->pos[0], o->pos[1], -o->pos[2], o->state);
		else consolePrint("SCP-%s has not spawned.", c[0] == '1' ? "106" : "096");
	} else if (is(c, "reset096")) {
		Npc* o = npcFind(NPC_096);
		if (o) {
			o->state = 0;
			sfxStop(o->chan);
			sfxStop(o->chan2);
			o->chan = o->chan2 = -1;
		}
	} else if (is(c, "disable173|enable173")) npc173SetIdle(c[0] == 'd');
	else if (is(c, "disable106|enable106")) {
		eventsContain106(c[0] == 'd');
		if (old && c[0] == 'd') {
			old->state = 0;
			old->hidden = true;
		}
	} else if (is(c, "teleport173")) npc173Place(P.pos, 0);
	else if (is(c, "teleport106")) {
		if (old) {
			old->state = 0;
			old->timer = 0;
		}
	} else if (is(c, "sanic")) {
		g_body.superman = !g_body.superman;
		consolePrint(g_body.superman ? "GOTTA GO FAST" : "WHOA SLOW DOWN");
	} else if (is(c, "scp-420-j|420|weed")) joints();
	else if (is(c, "godmode|god")) {
		g_cheats.god = toggled(arg, g_cheats.god);
		consolePrint("GODMODE %s", g_cheats.god ? "ON" : "OFF");
	} else if (is(c, "revive|undead|resurrect")) {
		bodyReset();
		P.dead = P.noclip = false;
		g_body.fallTimer = 0;
		P.injuries = P.bloodloss = 0;
		g_cheats.resume = true;
	} else if (is(c, "noclip|fly")) {
		P.noclip = toggled(arg, P.noclip);
		consolePrint("NOCLIP %s", P.noclip ? "ON" : "OFF");
	} else if (is(c, "showfps")) {
		g_settings.fps = !g_settings.fps;
		consolePrint("ShowFPS: %d", g_settings.fps);
	} else if (is(c, "stopsound|stfu")) {
		sfxStopAll();
		consolePrint("Stopped all sounds.");
	} else if (is(c, "camerafog")) {
		if (given >= 2 && b > a) {
			w->fogNear = a;
			w->fogFar = b;
		}
		consolePrint("Near set to: %.1f, far set to: %.1f", w->fogNear, w->fogFar);
	} else if (is(c, "spawn")) {
		char* state = strchr(arg, ' ');
		if (state) *state++ = 0;
		spawnNpc(w, arg, state ? state : "");
	} else if (is(c, "infinitestamina|infstam")) {
		g_cheats.stamina = toggled(arg, g_cheats.stamina);
		consolePrint("INFINITE STAMINA %s", g_cheats.stamina ? "ON" : "OFF");
	} else if (is(c, "notarget")) {
		g_cheats.noTarget = toggled(arg, g_cheats.noTarget);
		consolePrint("NOTARGET %s", g_cheats.noTarget ? "ON" : "OFF");
	} else if (is(c, "halloween")) {
		npc173Halloween(!npc173Pumpkin());
		consolePrint("173 JACK-O-LANTERN %s", npc173Pumpkin() ? "ON" : "OFF");
	} else if (is(c, "asd2")) {
		g_cheats.god = g_cheats.stamina = true;
		npc173SetIdle(true);
		eventsContain106(true);
	} else if (is(c, "toggle_warhead_lever")) eventsConsoleWarhead();
	else if (is(c, "unlockexits")) {
		eventsConsoleExits(w, arg[0]);
		consolePrint(arg[0] == 'a' ? "Gate A is now unlocked." : arg[0] == 'b' ? "Gate B is now unlocked." : "Gate A and B are now unlocked.");
	} else if (is(c, "kill|suicide")) {
		static const char* why[4] = {
			"[REDACTED]",
			"Subject D-9341 found dead in Sector [REDACTED]. The subject appears to have attained no physical damage, and there is no "
			"visible indication as to what killed him. Body was sent for autopsy.",
			"EXCP_ACCESS_VIOLATION",
			"Subject D-9341 found dead in Sector [REDACTED]. No signs of physical trauma or struggle can be observed. Body was sent for "
			"autopsy.",
		};
		return why[rand() % 4];
	} else if (is(c, "playmusic")) {
		char name[48];
		snprintf(name, sizeof(name), "music/%.40s", arg);
		musicCustom(arg[0] ? name : NULL);
	} else if (is(c, "tp")) {
		Npc* m = npcFind(NPC_MTF);
		if (m) {
			memcpy(P.pos, m->pos, sizeof(P.pos));
			P.pos[1] += 0.5f;
			worldStream(w, P.pos);
		}
	} else if (is(c, "tele")) {
		P.pos[0] = a;
		P.pos[1] = b;
		P.pos[2] = -d;
		worldStream(w, P.pos);
		consolePrint("Teleported to coordinates (X|Y|Z): %.1f|%.1f|%.1f", a, b, d);
	} else if (is(c, "spawnradio|spawnnvg|spawnnav")) {
		int it = spawnItem(is(c, "spawnradio") ? "fineradio" : is(c, "spawnnvg") ? "nvgoggles" : "s-nav navigator ultimate");
		if (it >= 0) g_items.items[it].state = is(c, "spawnnvg") ? 1000 : 101;
	} else if (is(c, "spawnpumpkin|pumpkin")) consolePrint("What pumpkin?");
	else if (is(c, "seteventstate")) eventsConsoleState(w, P.pos, arg);
	else if (is(c, "spawnparticles")) {
		float at[3] = { P.pos[0], P.pos[1] + 0.5f, P.pos[2] };
		fxBurst(at, PART_SMOKE, 12, 0.2f, 0.01f, 200);
		consolePrint("Spawned particles at player's position.");
	} else if (is(c, "giveachievement")) {
		int k = atoi(arg);
		if (!isdigit((unsigned char)arg[0]) || k >= ACHV_COUNT) consolePrint("Achievement with ID %s doesn't exist.", arg);
		else {
			achvGive(k);
			consolePrint("Achievement %s unlocked.", achvName(k));
		}
	} else if (is(c, "427state")) g_wear.timer427 = a * 70;
	else if (is(c, "setblinkeffect")) {
		P.blinkEffect = a;
		P.blinkEffectTime = b;
		consolePrint("Set BlinkEffect to: %.2f and BlinkEffect timer: %.0f", a, b);
	}
#ifdef DEBUG_TOOLS
	else if (is(c, "goto")) {
		char room[24];
		float x = 0, y = 0, z = 0, yaw = 0, pitch = 0;
		if (sscanf(arg, "%23s %f %f %f %f %f", room, &x, &y, &z, &yaw, &pitch) >= 1) {
			int r = 0;
			while (r < w->map.nrooms && strcmp(w->tpl[w->map.rooms[r].tpl].info.name, room)) r++;
			if (r == w->map.nrooms) hudMessage("room not on this map", 4);
			else {
				float l[3] = { x * 8 / 2048, y * 8 / 2048 + 0.35f, -z * 8 / 2048 };
				worldRoomToWorld(w, r, l, P.pos);
				P.yaw = -(yaw + w->map.rooms[r].angle);
				P.pitch = pitch;
				P.vel[0] = P.vel[1] = P.vel[2] = 0;
				worldStream(w, P.pos);
			}
		}
	} else if (is(c, "give")) {
		int slot = itemsFreeSlot();
		for (int i = 0; i < g_items.ntpl; i++)
			if (!strcmp(g_items.tpl[i].name, arg) || !strcmp(g_items.tpl[i].tempname, arg)) {
				itemsSetSlot(slot, i, 0);
				break;
			}
	} else if (is(c, "state")) {
		if (itemsFreeSlot() != 0) g_items.invState[itemsFreeSlot() < 0 ? INV_SLOTS - 1 : itemsFreeSlot() - 1] = a;
	} else if (is(c, "door")) {
		int r = worldRoomIndexAt(w, P.pos), k = r < 0 ? -1 : worldRoomDoor(w, r, (int)a);
		if (k >= 0) worldToggleDoor(w, k);
	} else if (is(c, "event")) {
		char name[24] = "";
		float off[2] = { 0, 0 };
		sscanf(arg, "%23s %f %f", name, &off[0], &off[1]);
		const char* label;
		for (int i = 1000; (label = eventsDebugSpot(w, i, P.pos, &P.yaw)) && strcmp(label, name);) i++;
		hudMessage(label ? label : "none", 4);
		P.pos[0] += off[0];
		P.pos[2] += off[1];
		P.pitch = P.vel[1] = 0;
		worldStream(w, P.pos);
	} else if (is(c, "throne")) pdDebugThrone(P.pos);
	else if (is(c, "mtftime")) {
		float check = 0;
		sscanf(arg, "%*f %f", &check);
		npcsDebugMtf(a, check);
	} else if (is(c, "difficulty")) {
		g_difficultyIndex = (int)a;
	} else if (is(c, "drink")) {
		snprintf(g_testDrink, sizeof(g_testDrink), "%s", arg);
	} else if (is(c, "say")) hudMessage(arg, 6);
	else if (is(c, "sanity")) g_body.sanity = a;
	else if (is(c, "contain")) eventsContain106(a != 0);
	else if (is(c, "obj")) {
		int k = 0, turn = 0;
		float back = 0, o[3];
		sscanf(arg, "%d %f %d", &k, &back, &turn);
		int r = worldRoomIndexAt(w, P.pos);
		if (r >= 0 && eventsRoomObject(w, r, k, o)) {
			P.yaw = turn;
			P.pos[0] = o[0] - sinf(turn * (float)M_PI / 180) * back;
			P.pos[1] = o[1] + 0.4f;
			P.pos[2] = o[2] + cosf(turn * (float)M_PI / 180) * back;
			P.pitch = P.vel[1] = 0;
			worldStream(w, P.pos);
		}
	} else if (is(c, "spot|ev")) {
		const char* label = eventsDebugSpot(w, (int)a + (c[0] == 'e' ? 1000 : 0), P.pos, &P.yaw);
		hudMessage(label ? label : "none", 4);
		P.pitch = P.vel[1] = 0;
		worldStream(w, P.pos);
	} else if (is(c, "area")) {
		eventsDebugArea(w, (int)a, P.pos, &P.yaw);
		P.pitch = P.vel[1] = 0;
		worldStream(w, P.pos);
	} else if (is(c, "list")) {
		FILE* f = fopen("sdmc:/3ds/scpcb3ds/maps.txt", "a");
		for (int i = 0; f && i < MAX_NPCS; i++) {
			const Npc* n = npcGet(i);
			if (n && (!arg[0] || n->type == (int)a)) fprintf(f, "%d type %d state %d pos %.2f %.2f %.2f yaw %.0f hid %d scr %d frame %.1f buf %d posed %d\n", i, n->type, n->state, n->pos[0], n->pos[1],
			               n->pos[2], n->yaw, n->hidden, n->scripted, n->frame, n->skin.buf != NULL, n->skin.posed);
		}
		for (int i = 0; f && arg[0] && a < 0 && i < g_items.nitems; i++) {
			const WorldItem* it = &g_items.items[i];
			if (it->active && fabsf(it->pos[0] - P.pos[0]) < 2 && fabsf(it->pos[2] - P.pos[2]) < 2)
				fprintf(f, "item %s pos %.2f %.2f %.2f\n", g_items.tpl[it->tpl].name, it->pos[0], it->pos[1], it->pos[2]);
		}
		float s173[3];
		npc173GetPos(s173);
		if (f) fprintf(f, "player %.2f %.2f %.2f, 173 state %d at %.2f %.2f %.2f\n", P.pos[0], P.pos[1], P.pos[2], npc173State(), s173[0], s173[1], s173[2]), fclose(f);
	}
	else if (is(c, "clear")) for (int i = 0; i < MAX_NPCS; i++) npcRemove(i);
	else if (is(c, "blur")) g_body.blurTimer = a;
	else if (is(c, "nvg")) g_wear.nvg = (int)a;
	else if (is(c, "intro")) {
		IntroPlayer ip = { P.pos, &P.yaw, &P.pitch, &P.blinkTimer, &P.frozen, false, P.pos };
		introDebugSkip(w, &ip, (int)a);
	}
	else if (is(c, "maps")) {
		static RoomTemplateInfo info[MAX_TEMPLATES];
		static GeneratedMap m;
		FILE* f = fopen("sdmc:/3ds/scpcb3ds/maps.txt", "w");
		if (!f) return NULL;
		for (int i = 0; i < w->ntpl; i++) info[i] = w->tpl[i].info;
		for (int s = 1; s <= (int)a; s++) {
			char text[12];
			snprintf(text, sizeof(text), "%d", s);
			uint32_t h = 2166136261u;
			for (char* t = text; *t; t++) h = (h ^ (uint8_t)*t) * 16777619u;
			generateMap(&m, info, w->ntpl, h);
			fprintf(f, "map %d\n", s);
			for (int i = 0; i < m.nrooms; i++) {
				int k = mapOverlap(&m, info, i);
				fprintf(f, "%s %d %d %d %s\n", info[m.rooms[i].tpl].name, m.rooms[i].gx, m.rooms[i].gy, m.rooms[i].angle, k < 0 ? "-" : info[m.rooms[k].tpl].name);
			}
		}
		fclose(f);
	}
	else if (is(c, "npc")) {
		for (int pass = 0; pass < 2; pass++) {
			for (int i = 0; i < 60 && npcDebugNext(w, P.pos, &P.yaw, i == 0) != (int)a; i++) {}
			worldStream(w, P.pos);
		}
	} else if (is(c, "dead")) return "Test.";
	else if (is(c, "blink")) P.blinkTimer = a;
	else if (is(c, "look")) {
		P.yaw = -a;
		P.pitch = b;
	}
#endif
	else consolePrint("Command not found.");
	return NULL;
}

void consoleScript(World* w)
{
#ifdef DEBUG_TOOLS
	static long at;
	static u64 next;
	if (osGetTime() < next) return;
	next = osGetTime() + 150;
	FILE* f = fopen("sdmc:/3ds/scpcb3ds/cmd.txt", "r");
	if (!f) return;
	fseek(f, at, SEEK_SET);
	char line[96];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		const char* why = line[0] ? consoleRun(w, line) : NULL;
		if (why) bodyDeathMessage(why), P.bloodloss = 101;
	}
	bool ran = ftell(f) != at;
	at = ftell(f);
	fclose(f);
	if (ran && (f = fopen("sdmc:/3ds/scpcb3ds/done.txt", "w"))) {
		fprintf(f, "%ld", at);
		fclose(f);
	}
#else
	(void)w;
#endif
}
