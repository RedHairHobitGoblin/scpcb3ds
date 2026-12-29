// Port of SCP - Containment Breach by Regalis and contributors (CC BY-SA 3.0).

#include <3ds.h>
#include <citro2d.h>
#include <citro3d.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "achv.h"
#include "audio.h"
#include "body.h"
#include "ambience.h"
#include "cams.h"
#include "console.h"
#include "difficulty.h"
#include "events.h"
#include "fx.h"
#include "hud.h"
#include "intro.h"
#include "items.h"
#include "lights.h"
#include "npc.h"
#include "npc173.h"
#include "pd.h"
#include "player.h"
#include "use.h"
#include "vshader_shbin.h"
#include "wear.h"
#include "world.h"

#define CLEAR_COLOR 0x000000FF
#define DISPLAY_TRANSFER_FLAGS \
	(GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
	 GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
	 GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

#define FOG_NEAR_DEFAULT 2.5f
#define FOG_FAR_DEFAULT  6.0f
#define FOG_NEAR (world.fogNear > 0 ? world.fogNear : FOG_NEAR_DEFAULT)
#define FOG_FAR  (world.fogFar > 0 ? world.fogFar : g_wear.nvg ? 17.0f : FOG_FAR_DEFAULT)

#define EYE_OFFSET 0.6f
#define CROUCH_EYE 0.3f

#define WALK_SPEED (0.018f * 70.0f)
#define SPRINT_MULT 2.5f
#define LOOK_SPEED 190.0f
#define GRAVITY    9.0f
#define FPS70(x)   ((x) * 70.0f)

static DVLB_s* vshader_dvlb;
static shaderProgram_s program;
static int uLoc_projection, uLoc_modelView, uLoc_fog;
static C3D_Tex whiteTex;

static World world;

Player g_player;
#define P g_player

float g_playerNoise, g_playerInjuries, g_staminaDrain;
const char* g_hurtBy;

static int usableDoor = -1, usableItem = -1;
#ifdef DEBUG_TOOLS
static int debugDoor = -1;
#endif
static bool quit;

static float frand(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }

float playerEyeHeight(void) { return P.pos[1] + EYE_OFFSET - CROUCH_EYE * P.crouchState; }

static float s_eye[3];

static float smooth(float target, float now, float amount, float dt) { return now + (target - now) * fminf(1.0f, FPS70(dt) / amount); }

static float blinkFrequency(void)
{
	static const float range[3][2] = { { 490, 700 }, { 455, 665 }, { 420, 630 } };
	return frand(range[g_difficulty.factors][0], range[g_difficulty.factors][1]);
}

static PdPlayer pdPlayer(void)
{
	return (PdPlayer){ P.pos, &P.yaw, &P.pitch, &P.blinkTimer, &P.injuries, &P.fade, &P.crouch, s_eye };
}

static void enterPocket(void)
{
	PdPlayer pp = pdPlayer();
	pdEnter(&world, &pp);
}

static IntroPlayer introPlayer(void)
{
	s_eye[0] = P.pos[0];
	s_eye[1] = playerEyeHeight();
	s_eye[2] = P.pos[2];
	IntroPlayer ip = { P.pos, &P.yaw, &P.pitch, &P.blinkTimer, &P.frozen, g_items.selected >= 0 || g_hud.mode == HUD_DOCUMENT, s_eye };
	return ip;
}

static void resetPlayer(void)
{
	memset(&P, 0, sizeof(P));
	worldSpawnPoint(&world, P.pos, &P.yaw);
	P.blinkFreq = blinkFrequency();
	P.blinkTimer = -10;
	P.blinkEffect = 1.0f;
	P.stamina = 100;
	wearReset();
	bodyReset();
	useReset();
	worldStream(&world, P.pos);
}

static uint32_t seedNumber(const char* text)
{
	uint32_t h = 2166136261u;
	for (; *text; text++) h = (h ^ (uint8_t)*text) * 16777619u;
	return h ? h : 1;
}

static C3D_RenderTarget *s_top, *s_bottom;
static C3D_RenderTarget* s_blur[2];
static C3D_Tex s_blurTex[2];
static int s_blurNow = -1;

static void loadingScreen(float percent)
{
	C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
	hudDrawLoading(s_top, s_bottom, percent);
	C2D_Flush();
	C3D_FrameEnd(0);
	audioUpdate();
}

static void waitForKey(void)
{
#ifdef DEBUG_TOOLS
	if (!access("sdmc:/3ds/scpcb3ds/autostart.txt", F_OK)) return;
#endif
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown()) return;
		loadingScreen(100);
	}
	quit = true;
}

static void buildWorld(uint32_t seed, bool intro)
{
	sfxStopAll();
	musicPlay(NULL, 0);
	npcsReset();
	pdReset(&world);
	worldGenerate(&world, seed, intro);
	loadingScreen(40);
	eventsInit(&world);
	loadingScreen(60);
	itemsSpawn(&world);
	fxReset(&world);
	camsReset(&world);
	ambienceReset(&world);
	lightsReset(&world);
	achvReset();
	loadingScreen(80);
}

static void newGame(bool intro)
{
	hudStartLoading();
	loadingScreen(0);
	buildWorld(seedNumber(g_hud.seed), intro);
	resetPlayer();
	npc173Spawn(&world, P.pos);
	consoleReset();
	g_hud.refined = 0;
	g_hud.tab = TAB_ITEMS;
	g_hud.lookPad = false;
	if (intro && world.introRoom >= 0) {
		IntroPlayer ip = introPlayer();
		introStart(&world, &ip);
		worldStream(&world, P.pos);
	} else {
		npcsSpawnFacility(&world, P.pos);
		itemsGive("class d orientation leaflet", "paper", 0);
		itemsGive("document scp-173", "paper", 0);
	}
	waitForKey();
	g_hud.mode = HUD_GAME;
}

#define SAVE_DIR "sdmc:/3ds/scpcb3ds"
#define SAVES_DIR SAVE_DIR "/saves"
#define SAVE_MAGIC 0x35535053

#define SETTINGS_PATH SAVE_DIR "/settings.txt"

static const struct {
	const char* key;
	int* value;
	int lo, hi;
} s_settings[] = {
	{ "look", &g_settings.lookSpeed, 1, 10 }, { "invert", &g_settings.invertY, 0, 1 },     { "music", &g_settings.music, 0, 10 },
	{ "sound", &g_settings.sfx, 0, 10 },      { "particles", &g_settings.particles, 0, 2 }, { "lights", &g_settings.lights, 0, 1 },
	{ "meters", &g_settings.showHud, 0, 1 },  { "popups", &g_settings.popups, 0, 1 },       { "console", &g_settings.console, 0, 1 },
	{ "fps", &g_settings.fps, 0, 1 },         { "intro", &g_settings.intro, 0, 1 },
};
#define NSETTINGS ((int)(sizeof(s_settings) / sizeof(s_settings[0])))

static void applySettings(void)
{
	audioSetVolume(g_settings.music / 10.0f, g_settings.sfx / 10.0f);
	g_achvPopups = g_settings.popups;
}

static void loadSettings(void)
{
	FILE* f = fopen(SETTINGS_PATH, "r");
	char key[24];
	int v;
	while (f && fscanf(f, " %23[^=]=%d", key, &v) == 2)
		for (int i = 0; i < NSETTINGS; i++)
			if (!strcmp(key, s_settings[i].key) && v >= s_settings[i].lo && v <= s_settings[i].hi) *s_settings[i].value = v;
	if (f) fclose(f);
	applySettings();
}

static void saveSettings(void)
{
	applySettings();
	FILE* f = fopen(SETTINGS_PATH, "w");
	if (!f) return;
	for (int i = 0; i < NSETTINGS; i++) fprintf(f, "%s=%d\n", s_settings[i].key, *s_settings[i].value);
	fclose(f);
}

typedef struct {
	uint32_t magic;
	char name[SAVE_NAME], seed[SAVE_NAME], when[24];
	int difficulty;
	Difficulty rules;
	int refined, usedConsole;
} SaveHeader;

static void savePath(char* out, size_t size, const char* name) { snprintf(out, size, SAVES_DIR "/%s.bin", name); }

static int newestFirst(const void* a, const void* b) { return strcmp(((const SaveSlot*)b)->when, ((const SaveSlot*)a)->when); }

static void listSaves(void)
{
	g_hud.nsaves = 0;
	g_hud.deleteSave = -1;
	DIR* dir = opendir(SAVES_DIR);
	if (!dir) return;
	struct dirent* entry;
	while (g_hud.nsaves < MAX_SAVES && (entry = readdir(dir))) {
		char* dot = strrchr(entry->d_name, '.');
		if (!dot || strcmp(dot, ".bin") || dot - entry->d_name >= SAVE_NAME) continue;
		*dot = 0;
		SaveSlot* slot = &g_hud.saves[g_hud.nsaves++];
		memset(slot, 0, sizeof(*slot));
		snprintf(slot->name, sizeof(slot->name), "%s", entry->d_name);
		char path[96];
		savePath(path, sizeof(path), slot->name);
		SaveHeader h;
		FILE* f = fopen(path, "rb");
		slot->ok = f && fread(&h, sizeof(h), 1, f) == 1 && h.magic == SAVE_MAGIC && h.difficulty >= 0 && h.difficulty < DIFFICULTIES;
		if (f) fclose(f);
		if (!slot->ok) continue;
		h.when[sizeof(h.when) - 1] = 0;
		snprintf(slot->when, sizeof(slot->when), "%s", h.when);
		slot->difficulty = h.difficulty;
	}
	closedir(dir);
	qsort(g_hud.saves, g_hud.nsaves, sizeof(SaveSlot), newestFirst);
}

static void freeSaveName(void)
{
	char base[SAVE_NAME], path[96];
	snprintf(base, sizeof(base), "%s", g_hud.saveName[0] ? g_hud.saveName : "untitled");
	snprintf(g_hud.saveName, sizeof(g_hud.saveName), "%s", base);
	for (int n = 2; n < 100; n++) {
		savePath(path, sizeof(path), g_hud.saveName);
		if (access(path, F_OK) != 0) return;
		snprintf(g_hud.saveName, sizeof(g_hud.saveName), "%.9s (%d)", base, n);
	}
}

static const char* saveRefusal(void)
{
	const char* room = worldRoomAt(&world, P.pos);
	if (world.introActive || events1123Playing() || !strcmp(room, "gatea") || (!strcmp(room, "exit1") && P.pos[1] > 1040 * 8.0f / 2048)) {
		return "You cannot save in this location.";
	}
	return pdActive() || P.dead || g_body.unableToMove || g_body.zombie || g_body.fallTimer < 0 ? "You cannot save at this moment." : NULL;
}

static bool saveGame(void)
{
	const char* refusal = saveRefusal();
	if (refusal) {
		hudMessage(refusal, 4);
		return false;
	}
	char path[96], temp[96];
	savePath(path, sizeof(path), g_hud.saveName);
	snprintf(temp, sizeof(temp), SAVES_DIR "/saving.tmp");
	FILE* f = fopen(temp, "wb");
	if (!f) {
		hudMessage("Saving failed: can't write to the SD card.", 4);
		return false;
	}
	SaveHeader h = { .magic = SAVE_MAGIC, .difficulty = g_difficultyIndex, .rules = g_difficulty, .refined = g_hud.refined, .usedConsole = g_cheats.used };
	snprintf(h.name, sizeof(h.name), "%s", g_hud.saveName);
	snprintf(h.seed, sizeof(h.seed), "%s", g_hud.seed);
	time_t now = time(NULL);
	strftime(h.when, sizeof(h.when), "%Y-%m-%d %H:%M:%S", localtime(&now));
	fwrite(&h, sizeof(h), 1, f);
	fwrite(&P, sizeof(P), 1, f);
	fwrite(&g_wear, sizeof(g_wear), 1, f);
	fwrite(&g_body, sizeof(g_body), 1, f);
	useSave(f);
	worldSave(&world, f);
	itemsSave(f);
	eventsSave(f);
	npc173Save(f);
	npcsSave(f);
	fxSave(f);
	achvSave(f);
	bool ok = !ferror(f);
	ok = fclose(f) == 0 && ok;
	if (ok) {
		remove(path);
		ok = rename(temp, path) == 0;
	}
	if (!ok) {
		hudMessage("Saving failed: the SD card may be full.", 4);
		return false;
	}
	listSaves();
	char snd[24];
	snprintf(snd, sizeof(snd), "general/save%d", 1 + rand() % 2);
	sfxPlay(snd, 1.0f);
	hudMessage("Game progress saved.", 4);
	return true;
}

static void toTitle(void)
{
	sfxStopAll();
	audioSetDeaf(false);
	listSaves();
	g_hud.mode = HUD_TITLE;
	g_hud.menu = MENU_MAIN;
}

static bool loadGame(int slot)
{
	if (slot < 0 || slot >= g_hud.nsaves || !g_hud.saves[slot].ok) return false;
	char path[96];
	savePath(path, sizeof(path), g_hud.saves[slot].name);
	FILE* f = fopen(path, "rb");
	SaveHeader h;
	Player player;
	Wear worn;
	Body body;
	Use use;
	uint32_t seed = 0;
	if (!f) return false;
	hudStartLoading();
	loadingScreen(0);
	bool ok = fread(&h, sizeof(h), 1, f) == 1 && h.magic == SAVE_MAGIC && fread(&player, sizeof(player), 1, f) == 1 &&
	          fread(&worn, sizeof(worn), 1, f) == 1 && fread(&body, sizeof(body), 1, f) == 1 && useRestore(f) &&
	          fread(&seed, sizeof(seed), 1, f) == 1;
	if (ok) {
		use = g_use;
		Difficulty* d = &g_difficulties[g_difficultyIndex = h.difficulty];
		if (d->customizable) {
			d->permaDeath = h.rules.permaDeath;
			d->aggressive = h.rules.aggressive;
			d->saveType = h.rules.saveType;
			d->factors = h.rules.factors;
		}
		buildWorld(seed, false);
		npcsReset();
		ok = worldRestoreDoors(&world, f) && itemsRestore(f) && eventsRestore(f);
		if (ok) {
			npc173Restore(f);
			ok = npcsRestore(f) && fxRestore(f) && achvRestore(f);
		}
	}
	fclose(f);
	if (!ok) {
		toTitle();
		hudMessage("The save file is damaged.", 4);
		return false;
	}
	resetPlayer();
	P = player;
	g_wear = worn;
	g_use = use;
	int fresh[5] = { g_body.breathChan, g_body.coughChan, g_body.vomitChan, g_body.locketChan[0], g_body.locketChan[1] };
	g_body = body;
	g_body.breathChan = fresh[0];
	g_body.coughChan = fresh[1];
	g_body.vomitChan = fresh[2];
	g_body.locketChan[0] = fresh[3];
	g_body.locketChan[1] = fresh[4];
	g_hud.refined = h.refined;
	consoleReset();
	g_cheats.used = h.usedConsole;
	h.name[SAVE_NAME - 1] = h.seed[SAVE_NAME - 1] = 0;
	snprintf(g_hud.saveName, sizeof(g_hud.saveName), "%s", h.name);
	snprintf(g_hud.seed, sizeof(g_hud.seed), "%s", h.seed);
	worldStream(&world, P.pos);
	waitForKey();
	g_hud.mode = HUD_GAME;
	g_hud.tab = TAB_ITEMS;
	return true;
}

static void die(const char* msg)
{
	if (P.dead || g_cheats.god) return;
#ifdef DEBUG_TOOLS
	if (P.noclip) return;
#endif
	P.dead = true;
	snprintf(g_hud.deathMessage, sizeof(g_hud.deathMessage), "%s", msg);
	g_hud.deathTime = 0;
	g_hud.mode = HUD_DEAD;
	g_hud.menu = MENU_MAIN;
	musicPlay(NULL, 0);
	bodyDied();
	if (g_difficulty.permaDeath) {
		char path[96];
		savePath(path, sizeof(path), g_hud.saveName);
		remove(path);
		listSaves();
	}
}

static void interact(void)
{
	EvPlayer ep = { P.pos, &P.yaw, &P.pitch, &P.blinkTimer, &P.injuries, s_eye, false, P.crouch, P.noise };
	if (introInteract(&world)) return;
	if (usableItem >= 0 && itemsFreeSlot() >= 0) {
		usePickUp(&world, usableItem);
		return;
	}
	if (eventsInteract(&world, &ep)) return;
	if (camsScreen()) {
		sfxPlay("interact/button", 1.0f);
		hudShowScreen(camsScreen());
		return;
	}
	if (usableDoor >= 0) {
		const Door* d = &world.doors[usableDoor];
		bool consumed = false;
		const char* msg = worldUseDoor(&world, usableDoor, itemsHeldTempname(), &consumed);
		if (consumed) g_items.selected = -1;
		if (msg) {
			hudMessage(msg, 6);
		} else if (d->code[0] && !d->locked && d->keycard == 0) {
			g_hud.mode = HUD_KEYPAD;
			g_hud.keypad[0] = 0;
			g_hud.keypadDenied = 0;
			g_hud.keypadDoor = usableDoor;
		}
	} else if (usableItem >= 0) {
		usePickUp(&world, usableItem);
	} else if (camsSaveMonitor() && g_difficulty.saveType == SAVE_ON_SCREENS) {
		saveGame();
	}
}

static void askText(char* text, size_t size, const char* hint, const char* banned)
{
	SwkbdState kb;
	char typed[64];
	swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, size - 1);
	swkbdSetInitialText(&kb, text);
	swkbdSetHintText(&kb, hint);
	if (swkbdInputText(&kb, typed, sizeof(typed)) != SWKBD_BUTTON_CONFIRM) return;
	int n = 0;
	for (const char* c = typed; *c && n < (int)size - 1; c++)
		if ((unsigned char)*c >= 32 && (unsigned char)*c < 127 && !strchr(banned, *c)) text[n++] = *c;
	text[n] = 0;
}

static void stopHiding(float dt)
{
	static float timer;
	const char* room = worldRoomAt(&world, P.pos);
	if (!strcmp(room, "gatea") || !strcmp(room, "exit1")) return;
	Npc* o = npcFind(NPC_106);
	if (timer == 0) {
		if (npc173Distance() < 4.0f || (o && !o->hidden && hypotf(hypotf(o->pos[0] - P.pos[0], o->pos[2] - P.pos[2]), o->pos[1] - P.pos[1]) < 4.0f)) timer = 1;
	} else if (timer < 40 && !P.dead) {
		timer += dt * 70;
		if (timer < 40) return;
		sfxPlay("horror/horror15", 1.0f);
		hudMessage("STOP HIDING", 6);
		g_hud.mode = HUD_GAME;
	}
}

static void handleHud(HudAction a)
{
	switch (a.kind) {
	case ACT_SELECT_SLOT:
		g_items.selected = g_items.selected == a.arg || g_items.inv[a.arg] < 0 ? -1 : a.arg;
		break;
	case ACT_USE:
		useSlot(&world, a.arg);
		break;
	case ACT_DROP: useDrop(&world, a.arg); break;
	case ACT_MOVE: useMove(a.arg & 255, a.arg >> 8); break;
	case ACT_TAKE: useTakeOut(g_hud.box, a.arg); break;
	case ACT_RADIO: useRadioChannel(a.arg); break;
	case ACT_CLOSE: g_hud.mode = HUD_GAME; break;
	case ACT_SETTINGS: saveSettings(); break;
	case ACT_KEYPAD_OK: {
		Door* d = &world.doors[g_hud.keypadDoor];
		if (strcmp(g_hud.keypad, d->code) == 0) {
			char access[8];
			snprintf(access, sizeof(access), "%d", world.accessCode);
			if (!strcmp(d->code, access)) achvGive(ACHV_MAYNARD);
			else if (!strcmp(d->code, "7816")) achvGive(ACHV_HARP);
			sfxPlay("interact/scanneruse1", 1.0f);
			worldToggleDoor(&world, g_hud.keypadDoor);
			g_hud.mode = HUD_GAME;
		} else {
			sfxPlay("interact/scanneruse2", 1.0f);
			g_hud.keypad[0] = 0;
			g_hud.keypadDenied = 3;
		}
		break;
	}
	case ACT_RESUME: g_hud.mode = HUD_GAME; break;
	case ACT_NEW_GAME:
		freeSaveName();
		if (!g_hud.seed[0]) hudRandomSeed();
		newGame(g_settings.intro);
		break;
	case ACT_QUIT: quit = true; break;
	case ACT_CONSOLE: {
		char typed[64] = "";
		askText(typed, sizeof(typed), "Console command, or help", "");
		const char* why = consoleRun(&world, typed);
		if (g_cheats.resume) g_hud.mode = HUD_GAME;
		g_cheats.resume = false;
		if (why) {
			g_hud.mode = HUD_GAME;
			die(why);
		}
		break;
	}
	case ACT_SAVE:
		if (saveGame()) g_hud.mode = HUD_GAME;
		break;
	case ACT_LOAD: loadGame(a.arg); break;
	case ACT_DELETE: {
		char path[96];
		savePath(path, sizeof(path), g_hud.saves[a.arg].name);
		remove(path);
		listSaves();
		break;
	}
	case ACT_MAIN_MENU:
		if (g_hud.mode == HUD_PAUSE && g_difficulty.saveType == SAVE_ON_QUIT && g_hud.canSave && !saveGame()) break;
		toTitle();
		break;
	case ACT_CREDITS:
		sfxStopAll();
		g_hud.creditsTime = 0;
		g_hud.mode = HUD_CREDITS;
		break;
	case ACT_EDIT_NAME: askText(g_hud.saveName, sizeof(g_hud.saveName), "Save name", ":./\\<>|?\"*"); break;
	case ACT_EDIT_SEED: askText(g_hud.seed, sizeof(g_hud.seed), "Map seed", "\t"); break;
	case ACT_LOOK_PAD: g_hud.lookPad = !g_hud.lookPad; break;
	case ACT_PAD_USE:
		if (g_hud.mode == HUD_GAME && !P.dead && g_body.fallTimer >= 0) interact();
		break;
	default: break;
	}
}

static void updateBlink(float dt, u32 kDown, u32 kHeld)
{
	float frames = FPS70(dt);
	if (kDown & KEY_R) P.blinkTimer = 0;
	if ((kHeld & KEY_R) && P.blinkTimer < -10) P.blinkTimer = -10;
	P.dark = 0;
	if (P.blinkTimer < 0) {
		float t = P.blinkTimer;
		if (t > -5) P.dark = sinf(fabsf(t * 18.0f) * (float)M_PI / 180.0f);
		else if (t > -15) P.dark = 1.0f;
		else P.dark = fabsf(sinf(t * 18.0f * (float)M_PI / 180.0f));
		if (P.blinkTimer <= -20) P.blinkTimer = P.blinkFreq = blinkFrequency();
		P.blinkTimer -= frames;
	} else {
		P.blinkTimer -= frames * 0.6f * P.blinkEffect;
	}
	if (P.blinkEffectTime > 0 && (P.blinkEffectTime -= dt) <= 0) P.blinkEffect = 1.0f;
}

static bool eyesClosed(void) { return P.blinkTimer <= -6 && P.blinkTimer >= -16; }

static void lookBy(float yaw, float pitch)
{
	float gain = g_settings.lookSpeed / 5.0f / (1 + g_wear.vest);
	if (g_body.invertLook) gain = -gain;
	P.yaw += yaw * gain;
	P.pitch = fmaxf(-70, fminf(70, P.pitch + pitch * gain * (g_settings.invertY ? -1 : 1)));
}

static void updatePlayer(float dt, u32 kDown, u32 kHeld)
{
#ifdef DEBUG_TOOLS
	if (kDown & KEY_SELECT) P.noclip = !P.noclip;
#endif
	if ((kDown & KEY_DDOWN) && !P.noclip) P.crouch = !P.crouch;
	if (g_body.zombie) P.crouch = false;
	P.crouchState = smooth(P.crouch, P.crouchState, 10, dt);

#ifdef DEBUG_TOOLS

	if (P.noclip && (kHeld & KEY_R) && (kDown & KEY_DUP)) {
		eventsDebug914Feed(&world, "Level 1 Key Card", "key1");
		hudMessage("Keycard placed in the intake booth.", 3);
		kDown &= ~KEY_DUP;
	}

	if (P.noclip && (kHeld & KEY_R) && (kDown & KEY_DDOWN)) {
		if (eventsDebug914(&world, P.pos, &P.yaw)) {
			P.noclip = false;
			P.pitch = -20;
			P.vel[1] = 0;
			worldStream(&world, P.pos);
		}
		kDown &= ~KEY_DDOWN;
	}

	if (P.noclip && (kHeld & KEY_R) && (kDown & (KEY_DRIGHT | KEY_DLEFT))) {
		if (eventsDebugGate(&world, (kDown & KEY_DRIGHT) ? 'b' : 'a', P.pos)) {
			P.noclip = false;
			P.vel[1] = 0;
			worldStream(&world, P.pos);
		}
		kDown &= ~(KEY_DRIGHT | KEY_DLEFT);
	}

	if (P.noclip && (kHeld & KEY_L) && (kDown & (KEY_DRIGHT | KEY_DLEFT))) {
		if (eventsDebugGate(&world, (kDown & KEY_DRIGHT) ? 'B' : 'A', P.pos)) {
			P.noclip = false;
			P.vel[1] = 0;
			worldStream(&world, P.pos);
		}
		kDown &= ~(KEY_DRIGHT | KEY_DLEFT);
	}

	static int debugArea = -1;
	if (P.noclip && (kDown & KEY_ZL)) {
		const char* label = NULL;
		for (int t = 0; t < 3 && !label; t++) label = eventsDebugArea(&world, ++debugArea, P.pos, &P.yaw);
		if (!label) hudMessage("None of the areas is on this map.", 3);
		if (label) {
			hudMessage(label, 3);
			P.noclip = false;
			P.pitch = 0;
			P.vel[1] = 0;
			worldStream(&world, P.pos);
		}
		kDown &= ~KEY_ZL;
	}

	static int debugSpot = -2;
	if (debugSpot == -2) {
		debugSpot = -1;
		FILE* f = fopen("sdmc:/3ds/scpcb3ds/spot.txt", "r");
		if (f) {
			if (fscanf(f, "%d", &debugSpot) == 1) debugSpot--;
			fclose(f);
		}
	}
	if (P.noclip && (kDown & (KEY_ZR | KEY_ZL))) {
		debugSpot += (kDown & KEY_ZR) ? ((kHeld & KEY_R) ? 5 : 1) : -1;
		const char* label = eventsDebugSpot(&world, debugSpot, P.pos, &P.yaw);
		if (label) {
			hudMessage(label, 3);
			P.noclip = false;
			P.pitch = -15;
			P.vel[1] = 0;
			worldStream(&world, P.pos);
		}
	}

	if (P.noclip && (kDown & (KEY_DRIGHT | KEY_DLEFT)) && world.ndoors > 0) {
		debugDoor = (debugDoor + ((kDown & KEY_DRIGHT) ? 1 : -1) + world.ndoors) % world.ndoors;
		worldDoorViewpoint(&world, debugDoor, P.pos, &P.yaw);
		P.pitch = 0;
		P.vel[1] = 0;
		worldStream(&world, P.pos);
	}

	if (P.noclip && (kDown & KEY_DDOWN)) {
		static const char* names[] = { "SCP-106 (rising)", "SCP-049", "SCP-096", "guard", "Class-D", "MTF", "SCP-939",
		                               "SCP-966", "SCP-049-2", "SCP-008-1", "SCP-066", "SCP-372", "SCP-513-1", "SCP-1048-A", "SCP-035", "SCP-860-2", "SCP-1499-1" };
		int t = npcDebugNext(&world, P.pos, &P.yaw, (kHeld & KEY_L) != 0);
		P.pitch = 0;
		if (t >= 0) hudMessage(names[t], 3);
		worldStream(&world, P.pos);
	}

	if (P.noclip && (kDown & KEY_DUP) && (kHeld & KEY_L)) {
		P.noclip = false;
		enterPocket();
		kDown &= ~KEY_DUP;
	}

	static int debugItem = -1;
	if (P.noclip && (kDown & KEY_DUP) && g_items.nitems > 0) {
		for (int n = 0; n < g_items.nitems; n++) {
			debugItem = (debugItem + 1) % g_items.nitems;
			if (g_items.items[debugItem].active) break;
		}
		int tpl = g_items.items[debugItem].tpl;
		if (itemsPickUp(debugItem)) {
			char msg[96];
			snprintf(msg, sizeof(msg), "Picked up %s.", g_items.tpl[tpl].display);
			hudMessage(msg, 3);
		}
	}
#endif

	updateBlink(dt, kDown, kHeld);

	circlePosition cs, cp;
	hidCstickRead(&cs);
	bool still = g_body.noControl || g_body.unableToMove;
	if (!still) lookBy(cs.dx / 156.0f * LOOK_SPEED * dt, cs.dy / 156.0f * LOOK_SPEED * 0.75f * dt);

	hidCircleRead(&cp);
	float mx = cp.dx / 156.0f, mz = cp.dy / 156.0f;
	if (fabsf(mx) < 0.15f || g_body.noControl) mx = 0;
	if (fabsf(mz) < 0.15f || g_body.noControl) mz = 0;
	float mag = sqrtf(mx * mx + mz * mz);
	if (mag > 1.0f) {
		mx /= mag;
		mz /= mag;
		mag = 1.0f;
	}
	if (g_body.forceMove > 0) {
		float a = g_body.forceAngle * (float)M_PI / 180.0f;
		mx = sinf(a);
		mz = cosf(a);
		mag = 1.0f;
	}
	bool moving = mag > 0 && !g_body.unableToMove;

	float speed = WALK_SPEED * (g_body.superman ? 3.0f : 1.0f), sprint = 1.0f;
	bool bandaging = g_use.slot >= 0 && strstr(itemsTemp(g_use.slot), "firstaid");
	P.stamina = fminf(P.stamina + FPS70(dt) * 0.15f * (P.speed > 0.05f ? 1 / 1.25f : 1.25f), 100.0f);
	bool sprinting = moving && !P.crouch && (kHeld & KEY_DUP) && P.stamina > 0 && !g_body.zombie && !bandaging;
	if (sprinting) {
		sprint = SPRINT_MULT;
		P.stamina -= FPS70(dt) * 0.4f * g_wear.staminaEffect;
		if (P.stamina <= 0) P.stamina = -20;
	}
	if (pdActive() && !pdInTrench()) {
		P.stamina = 0;
		speed = WALK_SPEED * 0.015f / 0.018f;
		sprint = 1.0f;
	}
	if (g_body.forceMove > 0) speed *= g_body.forceMove;
	speed *= introPace(P.pos);
	speed *= sprint / (1.0f + P.crouchState);
	speed /= fmaxf((P.injuries + 3) / 3, 1);
	if (P.injuries > 0.5f) speed *= fminf(sinf(P.shake / 2 * (float)M_PI / 180.0f) + 1.2f, 1);

	float yr = P.yaw * (float)M_PI / 180.0f;
	float fx = sinf(yr), fz = -cosf(yr);
	float rx = cosf(yr), rz = sinf(yr);

	if (P.noclip) {
		float pr = P.pitch * (float)M_PI / 180.0f;
		speed = WALK_SPEED * sprint * 2;
		P.pos[0] += (fx * cosf(pr) * mz + rx * mx) * speed * dt;
		P.pos[1] += sinf(pr) * mz * speed * dt;
		P.pos[2] += (fz * cosf(pr) * mz + rz * mx) * speed * dt;
		worldStream(&world, P.pos);
		return;
	}

	static float dirX, dirZ;
	if (moving) {
		P.speed = smooth(speed * mag, P.speed, 20, dt);
		dirX = (fx * mz + rx * mx) / mag;
		dirZ = (fz * mz + rz * mx) / mag;
	} else {
		P.speed = 0;
	}
	g_body.forceMove = 0;
	P.pos[0] += dirX * P.speed * dt;
	P.pos[2] += dirZ * P.speed * dt;
	P.noise = smooth(0, P.noise, 5, dt);
	P.vel[1] = fmaxf(P.vel[1] - GRAVITY * dt, -10.0f);
	P.pos[1] += P.vel[1] * dt;

	worldStream(&world, P.pos);
	if (worldCollide(&world, P.pos) && P.vel[1] < 0) {
		if (P.vel[1] < -4.9f) {
			bodyFootstep(&world, false);
			P.noise = fmaxf(3, P.noise);
		}
		P.vel[1] = 0;
	}
	if (P.pos[1] < -40.0f && !pdActive()) worldSpawnPoint(&world, P.pos, &P.yaw);

	if (moving) {
		float before = fmodf(P.shake, 360.0f);
		P.shake = fmodf(P.shake + FPS70(dt) * fminf(sprint, 1.5f) * 7.0f * mag, 720.0f);
		if (before < 180.0f && fmodf(P.shake, 360.0f) >= 180.0f) {
			P.noise = fmaxf(sprinting ? 4.0f : 2.5f - (P.crouch ? 0.6f : 0), P.noise);
			bodyFootstep(&world, sprinting);
		}
	}
}

static void updateAudio(float dt)
{
	if (g_hud.mode == HUD_GAME) consoleScript(&world);
	float eye[3] = { P.pos[0], playerEyeHeight(), P.pos[2] };
	audioSetListener(eye, P.yaw);
	static HudMode lastMode;
	static int breath = -1;
	if (g_hud.mode == HUD_TITLE && lastMode == HUD_CREDITS) breath = sfxPlay("ending/menubreath", 1.0f);
	lastMode = g_hud.mode;
	if (g_hud.mode == HUD_TITLE || g_hud.mode == HUD_CREDITS) {
		musicPlay(g_hud.mode == HUD_CREDITS ? "music/credits" : sfxPlaying(breath) ? NULL : "music/menu", 0.6f);
		return;
	}
	if (g_hud.mode == HUD_ENDING) {

		static float lastT;
		float t = g_hud.endingTime;
		if (t > 200 / 70.0f) musicPlay("music/ending", 0.6f);
		if (lastT <= 450 / 70.0f && t > 450 / 70.0f) {
			char snd[48];
			snprintf(snd, sizeof(snd), "ending/gate%c/ending%s", g_hud.ending[0] == 'A' ? 'a' : 'b', g_hud.ending);
			for (char* c = snd; *c; c++) *c = (*c >= 'A' && *c <= 'Z') ? *c + 32 : *c;
			sfxPlay(snd, 1.0f);
		}
		lastT = t;
		return;
	}
	if (P.dead) return;
	static const char* zoneMusic[4] = { NULL, "music/the dread", "music/heavycontainment", "music/entrancezone" };
	int zone = worldRoomZone(&world, P.pos);
	if (zone < 1 || zone > 3) zone = 1;
	const char* override = pdMusic() ? pdMusic() : npcsMusicOverride();
	if (!override) override = introRunning() ? introMusic() : eventsMusic(&world, P.pos);
	musicPlay(override ? override : zoneMusic[zone], 0.5f);
	if (g_hud.mode == HUD_GAME) ambienceUpdate(&world, P.pos, eye, dt);
}

static void bind3D(void)
{
	C3D_BindProgram(&program);
	C3D_AttrInfo* attrInfo = C3D_GetAttrInfo();
	AttrInfo_Init(attrInfo);
	AttrInfo_AddLoader(attrInfo, 0, GPU_FLOAT, 3);
	AttrInfo_AddLoader(attrInfo, 1, GPU_FLOAT, 2);
	AttrInfo_AddLoader(attrInfo, 2, GPU_FLOAT, 2);
	AttrInfo_AddLoader(attrInfo, 3, GPU_UNSIGNED_BYTE, 4);
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_CullFace(GPU_CULL_FRONT_CCW);
}

static void sceneInit(void)
{
	vshader_dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
	shaderProgramInit(&program);
	shaderProgramSetVsh(&program, &vshader_dvlb->DVLE[0]);
	uLoc_projection = shaderInstanceGetUniformLocation(program.vertexShader, "projection");
	uLoc_modelView  = shaderInstanceGetUniformLocation(program.vertexShader, "modelView");
	uLoc_fog        = shaderInstanceGetUniformLocation(program.vertexShader, "fogParams");

	C3D_TexInit(&whiteTex, 8, 8, GPU_RGB565);
	memset(whiteTex.data, 0xFF, 8 * 8 * 2);
	C3D_TexFlush(&whiteTex);
}

static void sceneExit(void)
{
	C3D_TexDelete(&whiteTex);
	shaderProgramFree(&program);
	DVLB_Free(vshader_dvlb);
}

static void drawScene(const C3D_Mtx* view, const float cam[3], float yaw, float pitch, float far, bool feed)
{
	roomSetAmbient(g_wear.nvg == 0 ? 20 : g_wear.nvg == 3 ? 255 : 70);
	roomSetFogColor(world.fogColor >> 16, world.fogColor >> 8, world.fogColor);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, uLoc_fog, 1.0f / (FOG_FAR - FOG_NEAR), FOG_FAR / (FOG_FAR - FOG_NEAR), 1.0f / 255.0f, 0.0f);
	int here = worldRoomIndexAt(&world, P.pos);
	if (world.outdoors && here >= 0) fxSky(cam, world.map.rooms[here].angle - (P.pos[1] > 30 ? 90 : 0), view, uLoc_modelView);
	worldDraw(&world, view, uLoc_modelView, cam, yaw, &whiteTex, far);
	C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	itemsDraw(&world, view, uLoc_modelView, cam, &whiteTex, far);
	float at173[3];
	npc173GetPos(at173);
	lightsTint(&world, at173);
	npc173Draw(view, uLoc_modelView, &whiteTex);
	npcsDraw(&world, view, uLoc_modelView, &whiteTex, cam, far);
	eventsDraw(&world, view, uLoc_modelView, &whiteTex, cam);
	lightsDraw(view, uLoc_modelView, &whiteTex, cam, !feed);
	if (!feed) fxDraw(&world, view, uLoc_modelView, cam, yaw, pitch, far, true);
	camsDraw(&world, view, uLoc_modelView, &whiteTex, cam, feed);
}

static void renderFeed(void)
{
	CamFeed f;
	if (!camsFeed(&f)) return;
	const float rad = (float)M_PI / 180.0f;
	C3D_Mtx projection, view;
	C3D_RenderTargetClear(camsTarget(), C3D_CLEAR_ALL, ((world.fogColor & 0xFFFFFF) << 8) | 0xFF, 0);
	C3D_FrameDrawOn(camsTarget());
	bind3D();
	Mtx_Persp(&projection, 2 * atanf(1 / f.zoom), 1, 0.05f, 9.0f, false);
	Mtx_Identity(&view);
	Mtx_RotateX(&view, -f.pitch * rad, true);
	Mtx_RotateY(&view, f.yaw * rad, true);
	Mtx_Translate(&view, -f.pos[0], -f.pos[1], -f.pos[2], true);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, &projection);
	drawScene(&view, f.pos, f.yaw, f.pitch, 8.0f, true);
}

static void blurFinish(float keep)
{
	static const Tex3DS_SubTexture whole = { 256, 512, 0.0f, 1.0f, 1.0f, 0.0f }, screen = { 240, 400, 0.0f, 400.0f / 512, 240.0f / 256, 0.0f };
	begin2D(s_blur[s_blurNow]);
	C3D_BlendingColor((u32)(keep * 255) << 24);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_CONSTANT_ALPHA, GPU_ONE_MINUS_CONSTANT_ALPHA, GPU_ONE, GPU_ZERO);
	if (keep > 0) C2D_DrawImageAt((C2D_Image){ &s_blurTex[!s_blurNow], &whole }, 0, 0, 0.5f, NULL, 1, 1);
	C2D_Flush();
	begin2D(s_top);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	C2D_SceneSize(240, 400, false);
	C2D_DrawImageAt((C2D_Image){ &s_blurTex[s_blurNow], &screen }, 0, 0, 0.5f, NULL, 1, 1);
	C2D_Flush();
}

static void render(float dt)
{
	bool blur = g_body.blur > 0.01f && s_blur[0] && s_blur[1], first = s_blurNow < 0;
	s_blurNow = blur ? s_blurNow == 0 : -1;
	if (blur) {
		C3D_RenderTargetClear(s_blur[s_blurNow], C3D_CLEAR_ALL, ((world.fogColor & 0xFFFFFF) << 8) | 0xFF, 0);
		C3D_FrameDrawOn(s_blur[s_blurNow]);
		C3D_SetViewport(0, 0, 240, 400);
	}
	bind3D();
	C3D_Mtx projection, view;
	BodyView v;
	bodyView(&v);
	const float rad = (float)M_PI / 180.0f;
	Mtx_PerspTilt(&projection, 2 * atanf(tanf(35 * rad) / v.zoom), C3D_AspectRatioTop, 0.05f, fmaxf(30.0f, FOG_FAR * 1.5f), false);

	float cam[3] = { P.pos[0], P.dead || g_body.fallTimer < 0 ? g_body.deadY : playerEyeHeight() + v.up, P.pos[2] };
	float yaw = P.yaw + v.yaw, pitch = P.pitch + v.pitch;
	Mtx_Identity(&view);
	Mtx_RotateZ(&view, v.roll * rad, true);
	Mtx_RotateX(&view, -pitch * rad, true);
	Mtx_RotateY(&view, yaw * rad, true);
	Mtx_Translate(&view, -cam[0], -cam[1], -cam[2], true);

	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projection, &projection);
	drawScene(&view, cam, yaw, pitch, FOG_FAR, false);
	if (blur) blurFinish(first ? 0 : powf(g_body.blur, dt * 60));
}

static const char* playerUpdate(float dt, u32 kDown, u32 kHeld)
{
	bool fallen = g_body.fallTimer < 0;
	if (fallen) {
		g_hud.mode = HUD_GAME;
		g_items.selected = g_use.slot = -1;
		g_body.fallTimer -= FPS70(dt);
		g_body.blurTimer = -g_body.fallTimer * 10;
		bodyDeadCamera(&world, dt);
	}
	if (P.frozen || fallen) updateBlink(dt, 0, 0);
	else updatePlayer(dt, kDown, kHeld);
	s_eye[0] = P.pos[0];
	s_eye[1] = playerEyeHeight();
	s_eye[2] = P.pos[2];
	int room = worldRoomIndexAt(&world, P.pos);
	if (room >= 0) world.found[room] = 1;
	usableDoor = fallen ? -1 : worldUsableDoor(&world, P.pos, P.yaw);
	usableItem = usableDoor < 0 && !fallen ? itemsPickable(s_eye, P.yaw, P.pitch) : -1;
	if ((kDown & KEY_L) && !fallen) interact();
	useUpdate(&world, dt);
	worldUpdateDoors(&world, P.pos, eventsRemoteDoorOn(), g_wear.ring714, dt);
	itemsUpdate(&world, dt);
	fxUpdate(&world, P.pos, dt);

	PlayerView pv = { P.pos, s_eye, P.yaw, P.pitch, eyesClosed(), P.dead, P.injuries };
	if ((g_wear.nvg == NVG_GREEN && useBattery("nvgoggles") <= 0) || (g_wear.nvg == NVG_SUPER && useBattery("supernv") <= 0)) pv.eyesClosed = true;
	const char* death = npc173Update(&world, &pv, dt);
	pv.eyesClosed = eyesClosed();
	g_body.dim = 0;
	const char* d = npcsUpdate(&world, &pv, dt);
	if (g_cheats.stamina) P.stamina = fminf(100, P.stamina + (100 - P.stamina) * 0.01f * dt * 70);
	if (!death) death = d;
	if (introRunning()) {
		IntroPlayer ip = introPlayer();
		d = introUpdate(&world, &ip, dt);
		if (!death) death = d;
	}
	if (npc106TakeGrab()) bodyFall();
	bool pocket = g_body.fallTimer < -250;
#ifdef DEBUG_TOOLS
	if (P.noclip) pocket = false;
#endif
	if (pocket) {
		g_body.fallTimer = 0;
		P.pitch = 0;
		enterPocket();
	}
	if (pdActive() && !death) {
		PdPlayer pp = pdPlayer();
		death = pdUpdate(&world, &pp, dt);
		if (!pdActive()) achvGive(ACHV_PD);
	}
	if (!death) {
		EvPlayer ep = { P.pos, &P.yaw, &P.pitch, &P.blinkTimer, &P.injuries, s_eye, eyesClosed(), P.crouch, P.noise };
		death = eventsUpdate(&world, &ep, dt);
		lightsUpdate(&world, s_eye, dt);
		const char* shock = camsUpdate(&world, s_eye, dt);
		if (!death) death = shock;
	}
	if (eventsTakePocketDimension() || useTakePocketDimension()) enterPocket();
	d = bodyUpdate(&world, (kHeld & KEY_DUP) != 0, dt);
	if (!death) death = d;

	g_playerNoise = P.noise;
	if (g_playerInjuries > 0) {
		P.injuries += g_playerInjuries;
		g_playerInjuries = 0;
		if (P.injuries > 4.0f && !death) death = g_hurtBy;
	}
	if (g_staminaDrain > 0) {
		g_wear.staminaEffect = g_staminaDrain;
		g_wear.staminaEffectTime = 1000 / 70.0f;
		g_staminaDrain = 0;
	}
	npcsUpdateMTF(&world, P.pos, dt);
	return death;
}

static float darkness(void)
{
	float d = fmaxf(P.fade, eventsLightBlink() * 0.95f);
	if (g_body.sanity < -200) d = fmaxf(d, fminf((-g_body.sanity - 200) / 700, 0.6f));
	if (g_body.eyeStuck > 0 && g_body.eyeStuck < 6000) d = fmaxf(d, fminf((6000 - g_body.eyeStuck) / 5000, 1));
	if (!g_wear.nvg) d = fmaxf(d, (1 - g_body.lights) * 0.9f);
	if (P.dead) d = fmaxf(d, fminf(g_body.deadTime * 0.14f, 0.85f));
	if (g_hud.mode == HUD_SCREEN || (g_hud.mode == HUD_GAME && g_hud.tab == TAB_MAP)) d = fmaxf(d, 0.5f);
	if (g_body.fallTimer < 0) d = fmaxf(d, fminf(-g_body.fallTimer / 400, 1));
	d = fmaxf(d, g_body.dim);
	return d;
}

int main(void)
{
	osSetSpeedupEnable(true);
	gfxInitDefault();
	romfsInit();
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 4);
	hudInit();
	audioInit();

	s_top = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(s_top, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
	s_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	for (int i = 0; i < 2; i++)
		if (C3D_TexInitVRAM(&s_blurTex[i], 256, 512, GPU_RGBA8))
			s_blur[i] = C3D_RenderTargetCreateFromTex(&s_blurTex[i], GPU_TEXFACE_2D, 0, GPU_RB_DEPTH24_STENCIL8);

	sceneInit();
	srand((unsigned)osGetTime());
	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	mkdir(SAVES_DIR, 0777);
	bool ok = worldLoadTemplates(&world);
	itemsLoadTemplates();
	npc173Load();
	eventsLoad();
	fxLoad();
	camsLoad();
	ambienceLoad();
	lightsLoad();
	achvLoad();
	bodyReset();
	useReset();
	wearReset();
	loadSettings();
	toTitle();
	if (!ok) hudMessage("No rooms in romfs:/rooms.txt", 1000);
#ifdef DEBUG_TOOLS
	FILE* autostart = fopen("sdmc:/3ds/scpcb3ds/autostart.txt", "r");
	if (autostart) {
		int intro = 0;
		if (fscanf(autostart, "%31s %d", g_hud.seed, &intro) >= 1) newGame(intro);
		fclose(autostart);
	}
#endif

	u64 last = osGetTime(), fpsTime = last;
	int frames = 0;
	float fps = 60;

	while (aptMainLoop() && !quit) {
		hidScanInput();
		u32 kDown = hidKeysDown(), kHeld = hidKeysHeld();
		touchPosition touch;
		hidTouchRead(&touch);

		static int padLastX = -1, padLastY = -1;
		bool padActive = g_hud.lookPad && g_hud.mode == HUD_GAME && !P.dead && !P.frozen;
		bool touching = (kHeld & KEY_TOUCH) != 0;
		if (padActive && touching && touch.px >= PAD_X && touch.px < PAD_X + PAD_W && touch.py >= PAD_Y &&
		    touch.py < PAD_Y + PAD_H) {
			if (padLastX >= 0 && !(kDown & KEY_TOUCH)) {
				lookBy((touch.px - padLastX) * 0.7f, (padLastY - touch.py) * 0.7f);
			}
			padLastX = touch.px;
			padLastY = touch.py;
		} else {
			padLastX = padLastY = -1;
		}
		if (padActive && touching && touch.px >= PAD_BLINK_X && touch.px < PAD_BLINK_X + PAD_BTN_W &&
		    touch.py >= PAD_BTN_Y && touch.py < PAD_BTN_Y + PAD_BTN_H) {
			kHeld |= KEY_R;
			if (kDown & KEY_TOUCH) kDown |= KEY_R;
		}

		u64 now = osGetTime();
		float dt = (now - last) / 1000.0f;
		if (dt > 0.1f) dt = 0.1f;
		last = now;

		if (kDown & KEY_START) {
			if (g_hud.mode == HUD_GAME) {
				g_hud.mode = HUD_PAUSE;
				g_hud.menu = MENU_MAIN;
				g_hud.canSave = !saveRefusal();
			} else if (g_hud.mode == HUD_PAUSE) {
				g_hud.mode = HUD_GAME;
			}
		}
		if (g_hud.mode == HUD_PAUSE) stopHiding(dt);
		if (g_hud.mode == HUD_CREDITS && (kDown & ~KEY_TOUCH)) toTitle();
		bool playing = g_hud.mode == HUD_GAME || g_hud.mode == HUD_DOCUMENT || g_hud.mode == HUD_KEYPAD || g_hud.mode == HUD_SCREEN;
		if (playing) {
			static const u32 alias[4][2] = { { KEY_A, KEY_L }, { KEY_B, KEY_DDOWN }, { KEY_X, KEY_R }, { KEY_Y, KEY_DUP } };
			for (int i = 0; i < 4; i++) {
				if (kDown & alias[i][0]) kDown |= alias[i][1];
				if (kHeld & alias[i][0]) kHeld |= alias[i][1];
			}
		}
		if (playing && !P.dead) {
			const char* death = playerUpdate(dt, kDown, kHeld);
			const char* ending = eventsTakeEnding();
			if (ending) {
				musicPlay(NULL, 0);
				achvGive(ACHV_055);
				if (!g_cheats.used) achvGive(ACHV_CONSOLE);
				if (g_difficultyIndex == 2) achvGive(ACHV_KETER);
				hudStartEnding(ending);
				death = NULL;
			}
			if (death) die(death);
		} else if (P.dead && g_hud.mode == HUD_DEAD) {
			PlayerView pv = { P.pos, s_eye, P.yaw, P.pitch, eyesClosed(), true, P.injuries };
			bodyDeadCamera(&world, dt);
			npcsUpdate(&world, &pv, dt);
			worldUpdateDoors(&world, P.pos, false, true, dt);
			fxUpdate(&world, P.pos, dt);
		}
		achvUpdate(dt);
		hudUpdate(dt);
		updateAudio(dt);
		audioUpdate();

		bool scene = g_hud.mode != HUD_TITLE && g_hud.mode != HUD_CREDITS && g_hud.mode != HUD_ENDING;
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		fxBeginFrame();
		if (scene) renderFeed();
		C3D_RenderTargetClear(s_top, C3D_CLEAR_ALL, scene ? ((world.fogColor & 0xFFFFFF) << 8) | 0xFF : CLEAR_COLOR, 0);
		C3D_FrameDrawOn(s_top);
		if (scene) render(dt);

		const char* nvg = g_wear.nvg == NVG_SUPER ? "supernv" : "nvgoggles";
		HudInfo info = {
			.blink = fmaxf(0.0f, P.blinkTimer) / P.blinkFreq,
			.stamina = fmaxf(0.0f, P.stamina),
			.eyelid = P.dead ? 0 : P.dark,
			.dark = darkness(),
			.flash = g_body.lightFlash,
			.hand = P.dead ? NULL : usableItem >= 0 ? "hand2" : usableDoor >= 0 || eventsHover() || introHover() || camsScreen() ||
			        (camsSaveMonitor() && g_difficulty.saveType == SAVE_ON_SCREENS) ? "hand" : NULL,
			.handAt = usableDoor >= 0 ? world.doors[usableDoor].button[world.doors[usableDoor].pressedButton] : usableItem >= 0 ? g_items.items[usableItem].pos : NULL,
			.arrow = P.dead || usableItem >= 0 || usableDoor >= 0 ? 0 : eventsArrow(),
			.crouch = P.crouch,
			.noSignal = pdActive() || !strcmp(scene ? worldRoomAt(&world, P.pos) : "", "dimension1499"),
			.coffin = eventsCoffinDistance(),
			.nvgBattery = useBattery(nvg),
			.world = &world,
			.pos = P.pos,
			.eye = s_eye,
			.yaw = P.yaw,
			.pitch = P.pitch,
			.fps = fps,
			.face = pdFace(P.blinkTimer),
		};
#ifdef DEBUG_TOOLS
		static char dbg[128];
		if (g_hud.mode == HUD_GAME) {
			char n[48], ev[48];
			npcDebugInfo(P.pos, n, sizeof(n));
			eventsDebugInfo(&world, P.pos, ev, sizeof(ev));
			snprintf(dbg, sizeof(dbg), "%.0f,%.1f,%.0f %s | %s L%luk ch%d", P.pos[0], P.pos[1], P.pos[2],
			         ev[0] ? ev : worldRoomAt(&world, P.pos), n, (unsigned long)(linearSpaceFree() / 1024),
			         audioBusyChannels());
			info.debug = dbg;
		}
#endif
		if (g_hud.mode == HUD_TITLE) hudDrawTitleTop(s_top);
		else if (g_hud.mode == HUD_CREDITS) hudDrawCreditsTop(s_top);
		else if (g_hud.mode == HUD_ENDING) hudDrawEndingTop(s_top);
		else hudDrawTop(s_top, &info);
		HudAction act = hudDrawBottom(s_bottom, &info, (kDown & KEY_TOUCH) != 0, touch.px, touch.py);
		C2D_Flush();
		C3D_FrameEnd(0);
		handleHud(act);

		frames++;
		if (now - fpsTime >= 500) {
			fps = frames * 1000.0f / (now - fpsTime);
			frames = 0;
			fpsTime = now;
		}
	}

	audioExit();
	sceneExit();
	hudExit();
	C3D_Fini();
	romfsExit();
	gfxExit();
	return 0;
}
