#include "items.h"
#include "lights.h"
#include "npc.h"
#include "scp294.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "fx.h"
#include "hud.h"
#include "wear.h"

#define DEG2RAD ((float)M_PI / 180.0f)
#define PICK_RANGE 1.2f

Items g_items;

void itemsLoadTemplates(void)
{
	memset(&g_items, 0, sizeof(g_items));
	for (int i = 0; i < INV_SLOTS; i++) g_items.inv[i] = -1;
	g_items.selected = -1;
	FILE* f = fopen("romfs:/items.txt", "r");
	if (!f) return;
	char line[256];
	while (g_items.ntpl < MAX_ITEM_TEMPLATES && fgets(line, sizeof(line), f)) {
		ItemTemplate* t = &g_items.tpl[g_items.ntpl];
		memset(t, 0, sizeof(*t));
		if (sscanf(line, "%47[^\t]\t%19[^\t]\t%47[^\t]\t%31[^\t]\t%31[^\t]\t%47[^\t\r\n]\t%d", t->name, t->tempname,
		           t->model, t->inv, t->doc, t->display, &t->sound) >= 6) {
			if (strcmp(t->doc, "-") == 0) t->doc[0] = 0;
			if (strcmp(t->model, "-") == 0) t->model[0] = 0;
			g_items.ntpl++;
		}
	}
	fclose(f);
}

int itemsFindTemplate(const char* name, const char* tempname)
{
	for (int i = 0; i < g_items.ntpl; i++)
		if (strcmp(g_items.tpl[i].name, name) == 0 && (!tempname || strcmp(g_items.tpl[i].tempname, tempname) == 0))
			return i;
	return -1;
}

static WorldItem* addItem(int tpl, const float pos[3])
{
	if (tpl < 0) return NULL;
	int slot = 0;
	while (slot < g_items.nitems && g_items.items[slot].active) slot++;
	if (slot >= MAX_WORLD_ITEMS) return NULL;
	if (slot == g_items.nitems) g_items.nitems++;
	WorldItem* it = &g_items.items[slot];
	memset(it, 0, sizeof(*it));
	it->tpl = tpl;
	memcpy(it->pos, pos, sizeof(it->pos));
	it->yaw = (float)(rand() % 360);
	it->active = true;
	if (!strcmp(g_items.tpl[tpl].tempname, "clipboard") || !strcmp(g_items.tpl[tpl].tempname, "wallet")) it->box = itemsNewBox();
	return it;
}

int itemsNewBox(void)
{
	for (int b = 1; b < MAX_BOXES; b++) {
		bool used = false;
		for (int i = 0; i < g_items.nitems; i++) used |= g_items.items[i].active && g_items.items[i].box == b;
		for (int s = 0; s < INV_SLOTS; s++) used |= g_items.inv[s] >= 0 && g_items.invBox[s] == b;
		if (used) continue;
		for (int k = 0; k < BOX_SLOTS; k++) g_items.box[b][k] = (BoxedItem){ -1, 0 };
		return b;
	}
	return 0;
}

const char* itemsTemp(int slot)
{
	return slot < 0 || slot >= INV_SLOTS || g_items.inv[slot] < 0 ? "" : g_items.tpl[g_items.inv[slot]].tempname;
}

const char* itemsName(int slot)
{
	return slot < 0 || slot >= INV_SLOTS || g_items.inv[slot] < 0 ? "" : g_items.tpl[g_items.inv[slot]].name;
}

void itemsPickSound(int tpl)
{
	if (tpl < 0 || g_items.tpl[tpl].sound > 3) return;
	char snd[24];
	snprintf(snd, sizeof(snd), "interact/pickitem%d", g_items.tpl[tpl].sound);
	sfxPlay(snd, 1.0f);
}

void itemsClearSlot(int slot)
{
	if (slot < 0 || slot >= INV_SLOTS) return;
	g_items.inv[slot] = -1;
	g_items.invNote[slot][0] = 0;
	g_items.invState[slot] = 0;
	g_items.invBox[slot] = 0;
	if (g_items.selected == slot) g_items.selected = -1;
	wearClearSlot(slot);
}

void itemsSetSlot(int slot, int tpl, float state)
{
	itemsClearSlot(slot);
	if (tpl < 0 || slot < 0 || slot >= INV_SLOTS) return;
	g_items.inv[slot] = tpl;
	g_items.invState[slot] = state;
	if (!strcmp(g_items.tpl[tpl].tempname, "clipboard") || !strcmp(g_items.tpl[tpl].tempname, "wallet")) g_items.invBox[slot] = itemsNewBox();
}

int itemsFreeSlot(void)
{
	for (int s = 0; s < INV_SLOTS; s++)
		if (g_items.inv[s] < 0) return s;
	return -1;
}

int itemsGive(const char* name, const char* tempname, float state)
{
	int slot = itemsFreeSlot(), tpl = itemsFindTemplate(name, tempname);
	if (slot < 0 || tpl < 0) return -1;
	itemsSetSlot(slot, tpl, state);
	g_items.tpl[tpl].found = true;
	return slot;
}

void itemsSpawn(const World* w)
{
	g_items.nitems = 0;
	for (int i = 0; i < g_items.ntpl; i++) g_items.tpl[i].found = false;
	for (int i = 0; i < INV_SLOTS; i++) g_items.inv[i] = -1;
	memset(g_items.invNote, 0, sizeof(g_items.invNote));
	memset(g_items.invState, 0, sizeof(g_items.invState));
	memset(g_items.invBox, 0, sizeof(g_items.invBox));
	g_items.selected = -1;

	FILE* f = fopen("romfs:/fill.txt", "r");
	if (!f) return;
	char line[256];
	while (fgets(line, sizeof(line), f)) {
		if (line[0] != 'I') continue;
		char room[32], name[48], tempname[20];
		float local[3], state;
		int variant;
		if (sscanf(line, "I\t%31[^\t]\t%d\t%f\t%f\t%f\t%47[^\t]\t%19[^\t]\t%f", room, &variant, &local[0], &local[1],
		           &local[2], name, tempname, &state) != 8)
			continue;
		const char* drink = !strncmp(name, "cup of ", 7) ? name + 7 : NULL;
		int tpl = itemsFindTemplate(drink ? "cup" : name, tempname);
		if (tpl < 0) continue;
		for (int r = 0; r < w->map.nrooms; r++) {
			if (strcmp(w->tpl[w->map.rooms[r].tpl].info.name, room) != 0 || (variant >= 0 && variant != worldRoomVariant(w, r))) continue;
			float wp[3];
			worldRoomToWorld(w, r, local, wp);
			WorldItem* it = addItem(tpl, wp);
			if (!it) continue;
			it->state = state;
			if (drink) snprintf(it->note, sizeof(it->note), "%s", drink);
		}
	}
	fclose(f);
}

void itemsUpdate(const World* w, float dt)
{
	(void)dt;

	for (int i = 0; i < g_items.nitems; i++) {
		WorldItem* it = &g_items.items[i];
		if (!it->active || it->settled) continue;
		float probe[3] = { it->pos[0], it->pos[1] + 0.05f, it->pos[2] };
		float y = worldRayDown(w, probe, 4.0f);
		if (isfinite(y)) {
			it->pos[1] = y + 0.01f;
			it->settled = true;
		}
	}
}

static Room* itemMesh(int tpl)
{
	ItemTemplate* t = &g_items.tpl[tpl];
	if (!t->meshTried) {
		t->meshTried = true;
		if (t->model[0]) {
			char path[96];
			snprintf(path, sizeof(path), "romfs:/models/%s.scr", t->model);
			t->meshOk = roomLoad(&t->mesh, path);
		}
	}
	return t->meshOk ? &t->mesh : NULL;
}

static void liquidDraw(const World* w, const WorldItem* it, const C3D_Mtx* view, int uLoc, C3D_Tex* white)
{
	static Room mesh;
	static int tried;
	int d = scp294Find(it->note), rgb[3];
	if (!tried) tried = roomLoad(&mesh, "romfs:/models/cupliquid.scr") ? 1 : -1;
	if (d < 0 || tried < 0 || sscanf(scp294Get(d, "color"), "%d , %d , %d", &rgb[0], &rgb[1], &rgb[2]) != 3) return;
	const char* alpha = scp294Get(d, "alpha");
	float a = alpha[0] ? strtof(alpha, NULL) : 1, tint[3];
	bool glow = !strcasecmp(scp294Get(d, "glow"), "true");
	for (int k = 0; k < 3; k++) tint[k] = rgb[k] / 255.0f;
	if (!glow) {
		float light[3];
		lightsAt(w, it->pos, light);
		for (int k = 0; k < 3; k++) tint[k] *= light[k];
	}
	roomSetTint(tint);
	C3D_BlendingColor((u32)(a * 255) << 24);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_ALPHA, GPU_ONE_MINUS_CONSTANT_ALPHA, GPU_ONE, GPU_ZERO);
	worldDrawModel(&mesh, it->pos[0], it->pos[1], it->pos[2], it->yaw, view, uLoc, white);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}

void itemsDraw(const World* w, const C3D_Mtx* view, int uLoc, const float cam[3], C3D_Tex* white, float viewDist)
{
	for (int i = 0; i < g_items.nitems; i++) {
		WorldItem* it = &g_items.items[i];
		if (!it->active || !it->settled) continue;
		float dx = it->pos[0] - cam[0], dz = it->pos[2] - cam[2];
		if (dx * dx + dz * dz > viewDist * viewDist || fabsf(it->pos[1] - cam[1]) > 4.0f) continue;
		Room* m = itemMesh(it->tpl);
		if (!m) continue;
		lightsTint(w, it->pos);
		worldDrawModel(m, it->pos[0], it->pos[1], it->pos[2], it->yaw, view, uLoc, white);
		if (it->note[0]) liquidDraw(w, it, view, uLoc, white);
	}
	roomSetTint(NULL);
}

int itemsPickable(const float eye[3], float yaw, float pitch)
{
	float cp = cosf(pitch * DEG2RAD);
	float f[3] = { sinf(yaw * DEG2RAD) * cp, sinf(pitch * DEG2RAD), -cosf(yaw * DEG2RAD) * cp };
	int best = -1;
	float bestScore = 0.0f;
	for (int i = 0; i < g_items.nitems; i++) {
		WorldItem* it = &g_items.items[i];
		if (!it->active || !it->settled) continue;
		float d[3] = { it->pos[0] - eye[0], it->pos[1] + 0.03f - eye[1], it->pos[2] - eye[2] };
		float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (dist > PICK_RANGE || dist < 1e-3f) continue;
		float facing = (d[0] * f[0] + d[1] * f[1] + d[2] * f[2]) / dist;
		if (facing < 0.88f) continue;
		float score = facing - dist * 0.05f;
		if (score > bestScore) {
			bestScore = score;
			best = i;
		}
	}
	return best;
}

bool itemsPickUp(int item)
{
	int s = itemsFreeSlot();
	if (item < 0 || item >= g_items.nitems || !g_items.items[item].active || s < 0) return false;
	WorldItem* it = &g_items.items[item];
	g_items.inv[s] = it->tpl;
	g_items.tpl[it->tpl].found = true;
	memcpy(g_items.invNote[s], it->note, sizeof(g_items.invNote[s]));
	g_items.invState[s] = it->state;
	g_items.invBox[s] = it->box;
	it->active = false;
	itemsPickSound(it->tpl);
	return true;
}

void itemsDrop(int slot, const float pos[3], float yaw)
{
	if (slot < 0 || slot >= INV_SLOTS || g_items.inv[slot] < 0) return;
	float p[3] = { pos[0] + sinf(yaw * DEG2RAD) * 0.4f, pos[1], pos[2] - cosf(yaw * DEG2RAD) * 0.4f };
	WorldItem* it = addItem(g_items.inv[slot], p);
	if (!it) return;
	memcpy(it->note, g_items.invNote[slot], sizeof(it->note));
	it->state = g_items.invState[slot];
	it->box = g_items.invBox[slot];
	itemsPickSound(it->tpl);
	itemsClearSlot(slot);
}

const char* itemsHeldTempname(void)
{
	if (g_items.selected < 0 || g_items.inv[g_items.selected] < 0) return "";
	return g_items.tpl[g_items.inv[g_items.selected]].tempname;
}

bool itemsHave(const char* prefix)
{
	size_t n = strlen(prefix);
	for (int s = 0; s < INV_SLOTS; s++)
		if (g_items.inv[s] >= 0 && strncmp(g_items.tpl[g_items.inv[s]].tempname, prefix, n) == 0) return true;
	return false;
}

C3D_Tex* itemsIcon(int tpl)
{
	if (tpl < 0 || tpl >= g_items.ntpl) return NULL;
	ItemTemplate* t = &g_items.tpl[tpl];
	if (!t->iconTried) {
		t->iconTried = true;
		char path[96];
		snprintf(path, sizeof(path), "romfs:/inv/%s.t3d", t->inv);
		t->iconOk = textureLoad(&t->icon, path, false);
	}
	return t->iconOk ? &t->icon : NULL;
}

void itemsDebugNearest(const float eye[3], float yaw, float pitch, char* out, int size)
{
	float cp = cosf(pitch * DEG2RAD);
	float f[3] = { sinf(yaw * DEG2RAD) * cp, sinf(pitch * DEG2RAD), -cosf(yaw * DEG2RAD) * cp };
	int best = -1;
	float bestDist = 1e9f, bestFacing = 0;
	for (int i = 0; i < g_items.nitems; i++) {
		WorldItem* it = &g_items.items[i];
		if (!it->active) continue;
		float d[3] = { it->pos[0] - eye[0], it->pos[1] + 0.03f - eye[1], it->pos[2] - eye[2] };
		float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		if (dist < bestDist) {
			bestDist = dist;
			best = i;
			bestFacing = dist > 1e-3f ? (d[0] * f[0] + d[1] * f[1] + d[2] * f[2]) / dist : 0;
		}
	}
	if (best < 0) snprintf(out, size, "no items");
	else snprintf(out, size, "%.12s d%.2f f%.2f %s", g_items.tpl[g_items.items[best].tpl].display, bestDist,
	              bestFacing, g_items.items[best].settled ? "ok" : "unsettled");
}

typedef struct {
	char kind;
	char key[48];
	char setting[12];
	char outcome[200];
} Recipe;

static Recipe* s_recipes;
static int s_nrecipes;

static void loadRecipes(void)
{
	if (s_recipes) return;
	FILE* f = fopen("romfs:/914.txt", "r");
	if (!f) return;
	s_recipes = calloc(300, sizeof(Recipe));
	char line[320];
	while (s_nrecipes < 300 && fgets(line, sizeof(line), f)) {
		Recipe* r = &s_recipes[s_nrecipes];
		if (sscanf(line, "%c\t%47[^\t]\t%11[^\t]\t%199[^\r\n]", &r->kind, r->key, r->setting, r->outcome) == 4) s_nrecipes++;
	}
	fclose(f);
}

const char* itemsSlotName(int slot)
{
	static char buf[64];
	if (slot < 0 || slot >= INV_SLOTS || g_items.inv[slot] < 0) return "";
	const ItemTemplate* t = &g_items.tpl[g_items.inv[slot]];
	if (!g_items.invNote[slot][0]) return t->display;
	snprintf(buf, sizeof(buf), "Cup of %s", g_items.invNote[slot]);
	return buf;
}

int itemsSpawnAt(const char* name, const char* tempname, const float pos[3])
{
	char low[48];
	snprintf(low, sizeof(low), "%s", name);
	for (char* c = low; *c; c++) *c = (*c >= 'A' && *c <= 'Z') ? *c + 32 : *c;
	int tpl = itemsFindTemplate(low, tempname);
	if (tpl < 0) tpl = itemsFindTemplate(low, NULL);
	if (tpl < 0) return -1;
	WorldItem* it = addItem(tpl, pos);
	if (!it) return -1;
	it->settled = false;
	return (int)(it - g_items.items);
}

static const char* keycardResult(int level, const char* setting)
{
	if (!strcmp(setting, "rough") || !strcmp(setting, "coarse")) return NULL;
	if (!strcmp(setting, "1:1")) return "Playing Card|misc";
	bool fine = !strcmp(setting, "fine");
	if (!fine || level >= 5)
		return rand() % 40 == 0 ? "Key Card Omni|key6" : "Mastercard|misc";
	switch (level) {
	case 1: return rand() % 5 == 0 ? "Mastercard|misc" : "Level 2 Key Card|key2";
	case 2: return rand() % 4 == 0 ? "Mastercard|misc" : "Level 3 Key Card|key3";
	case 3: return rand() % 15 == 0 ? "Level 4 Key Card|key4" : "Playing Card|misc";
	default: return rand() % 4 == 0 ? "Mastercard|misc" : "Level 5 Key Card|key5";
	}
}

static void remains914(const ItemTemplate* t, const float out[3])
{
	static const char* const small[] = { "key", "playing card", "coin", "quarter", "mastercard", "syringe" };
	static const char* const medium[] = { "gasmask", "1499", "vest", "nvg", "supernv", "firstaid", "hand", "paper", "clipboard" };
	int id = strstr(t->tempname, "hand") ? DECAL_BLOOD_POOL : !strcmp(t->tempname, "paper") || !strcmp(t->tempname, "clipboard") ? DECAL_PAPER : DECAL_CORROSION;
	float size = 0.2f;
	for (int i = 0; i < 9; i++)
		if (strstr(t->tempname, medium[i])) size = 0.12f;
	for (int i = 0; i < 6; i++)
		if (!strcmp(t->name, small[i]) || strstr(t->tempname, small[i])) size = 0.07f;
	fxDecal(id, (float[3]){ out[0], 8 * 8.0f / 2048 + 0.005f, out[2] }, 90, (float)(rand() % 360), size)->alpha = size == 0.2f ? 0.8f : 1;
}

void items914(int item, const char* setting, const float out[3])
{
	loadRecipes();
	if (item < 0 || item >= g_items.nitems || !g_items.items[item].active) return;
	WorldItem* it = &g_items.items[item];
	const ItemTemplate* t = &g_items.tpl[it->tpl];
	const char* outcome = NULL;

	if (!strncmp(t->tempname, "key", 3) && t->tempname[3] >= '1' && t->tempname[3] <= '5' && !t->tempname[4]) {
		outcome = keycardResult(t->tempname[3] - '0', setting);
		if (!outcome) outcome = "destroy";
	}
	for (int pass = 0; pass < 2 && !outcome; pass++)
		for (int i = 0; i < s_nrecipes; i++) {
			const Recipe* r = &s_recipes[i];
			if (r->kind != (pass == 0 ? 'N' : 'T') || strcmp(r->setting, setting) != 0) continue;
			if (strcmp(r->key, pass == 0 ? t->name : t->tempname) == 0) {
				outcome = r->outcome;
				break;
			}
		}
	if (!outcome) outcome = "keep";

	if (!strcmp(outcome, "keep")) {
		memcpy(it->pos, out, sizeof(it->pos));
		it->settled = false;
		return;
	}
	it->active = false;
	if (!strcmp(t->tempname, "scp513") && (!strcmp(setting, "rough") || !strcmp(setting, "coarse"))) {
		sfxPlay("scp/513/914refine", 1);
		for (int i = 0; i < MAX_NPCS; i++)
			if (npcGet(i) && npcGet(i)->type == NPC_5131) npcRemove(i);
	}
	if (!strcmp(outcome, "destroy")) {
		if (strcmp(setting, "very fine")) remains914(t, out);
		return;
	}

	char buf[200];
	snprintf(buf, sizeof(buf), "%s", outcome);
	char* alts[12];
	int n = 0;
	for (char* tok = strtok(buf, ";"); tok && n < 12; tok = strtok(NULL, ";")) alts[n++] = tok;
	char* pick = alts[rand() % n];
	char* bar = strchr(pick, '|');
	if (!bar) return;
	*bar = 0;
	itemsSpawnAt(pick, bar + 1, out);
#ifdef DEBUG_TOOLS
	char msg[120];
	snprintf(msg, sizeof(msg), "914 (%s): %s -> %s", setting, t->display, pick);
	hudMessage(msg, 8);
#endif
}

void itemsSave(FILE* f)
{
	fwrite(&g_items.nitems, sizeof(g_items.nitems), 1, f);
	fwrite(g_items.items, sizeof(WorldItem), g_items.nitems, f);
	fwrite(g_items.inv, sizeof(g_items.inv), 1, f);
	fwrite(g_items.invNote, sizeof(g_items.invNote), 1, f);
	fwrite(g_items.invState, sizeof(g_items.invState), 1, f);
	fwrite(g_items.invBox, sizeof(g_items.invBox), 1, f);
	fwrite(g_items.box, sizeof(g_items.box), 1, f);
	fwrite(&g_items.selected, sizeof(g_items.selected), 1, f);
	for (int i = 0; i < g_items.ntpl; i++) fwrite(&g_items.tpl[i].found, sizeof(bool), 1, f);
}

bool itemsRestore(FILE* f)
{
	int n;
	if (fread(&n, sizeof(n), 1, f) != 1 || n < 0 || n > MAX_WORLD_ITEMS) return false;
	if ((int)fread(g_items.items, sizeof(WorldItem), n, f) != n) return false;
	g_items.nitems = n;
	fread(g_items.inv, sizeof(g_items.inv), 1, f);
	fread(g_items.invNote, sizeof(g_items.invNote), 1, f);
	fread(g_items.invState, sizeof(g_items.invState), 1, f);
	fread(g_items.invBox, sizeof(g_items.invBox), 1, f);
	fread(g_items.box, sizeof(g_items.box), 1, f);
	fread(&g_items.selected, sizeof(g_items.selected), 1, f);
	for (int i = 0; i < g_items.ntpl; i++) fread(&g_items.tpl[i].found, sizeof(bool), 1, f);
	return true;
}
