#pragma once
#include <citro2d.h>
#include <stdbool.h>

#include "world.h"

typedef enum { HUD_TITLE, HUD_GAME, HUD_DOCUMENT, HUD_KEYPAD, HUD_PAUSE, HUD_DEAD, HUD_ENDING, HUD_CREDITS, HUD_SCREEN } HudMode;
typedef enum { TAB_ITEMS, TAB_MAP, TAB_RADIO, TAB_BOX } HudTab;
typedef enum { MENU_MAIN, MENU_NEW, MENU_LOAD, MENU_OPTIONS, MENU_CONTROLS, MENU_ACHIEVEMENTS, MENU_CONSOLE } HudMenu;

typedef enum {
	ACT_NONE,
	ACT_SELECT_SLOT,
	ACT_USE,
	ACT_DROP,
	ACT_MOVE,
	ACT_TAKE,
	ACT_RADIO,
	ACT_CLOSE,
	ACT_KEYPAD_OK,
	ACT_KEYPAD_FAILED,
	ACT_RESUME,
	ACT_NEW_GAME,
	ACT_QUIT,
	ACT_MAIN_MENU,
	ACT_SAVE,
	ACT_LOAD,
	ACT_DELETE,
	ACT_LOOK_PAD,
	ACT_PAD_USE,
	ACT_SETTINGS,
	ACT_EDIT_NAME,
	ACT_EDIT_SEED,
	ACT_CONSOLE,
	ACT_CREDITS,
} HudActionKind;

typedef struct {
	HudActionKind kind;
	int arg;
} HudAction;

#define SAVE_NAME 16
#define MAX_SAVES 40
typedef struct {
	char name[SAVE_NAME];
	char when[24];
	int difficulty;
	bool ok;
} SaveSlot;

typedef struct {
	int lookSpeed;
	int invertY;
	int music, sfx;
	int particles;
	int lights;
	int showHud;
	int popups;
	int console;
	int fps;
	int intro;
} Settings;

extern Settings g_settings;

typedef struct {
	HudMode mode;
	HudTab tab;
	HudMenu menu;
	int box, boxSlot;
	int nsaves, savePage, deleteSave;
	SaveSlot saves[MAX_SAVES];
	char saveName[SAVE_NAME];
	char seed[SAVE_NAME];
	bool lookPad, canSave;
	char message[256];
	float messageTime;
	char docTitle[48];
	char keypad[8];
	int keypadDoor;
	float keypadDenied;
	char deathMessage[400];
	float deathTime;
	char ending[4];
	float endingTime;
	float creditsTime;
	int achvPage;
	int refined;
} Hud;

extern Hud g_hud;

#define PAD_X 8
#define PAD_Y 22
#define PAD_W 304
#define PAD_H 168
#define PAD_BLINK_X 242
#define PAD_BTN_Y 196
#define PAD_BTN_W 70
#define PAD_BTN_H 38

void hudInit(void);
void begin2D(C3D_RenderTarget* target);
void hudExit(void);
void hudMessage(const char* text, float seconds);
void hudShowPage(const char* image, const char* title, const char* code, float cx, float cy, u32 codeColor);
void hudShowScreen(const char* image);
void hudUpdate(float dt);
void hudRandomSeed(void);

typedef struct {
	float blink;
	float stamina;
	float dark;
	float eyelid;
	float flash;
	const char* hand;
	const float* handAt;
	int arrow;
	bool crouch;
	bool noSignal;
	float coffin;
	int nvgBattery;
	const World* world;
	const float* pos;
	const float* eye;
	float yaw, pitch;
	float fps;
	const char* face;
	const char* debug;
} HudInfo;

void hudDrawTop(C3D_RenderTarget* top, const HudInfo* info);

void hudDrawTitleTop(C3D_RenderTarget* top);
void hudDrawCreditsTop(C3D_RenderTarget* top);
void hudStartLoading(void);
void hudDrawLoading(C3D_RenderTarget* top, C3D_RenderTarget* bottom, float percent);

void hudStartEnding(const char* code);
void hudDrawEndingTop(C3D_RenderTarget* top);
HudAction hudDrawBottom(C3D_RenderTarget* bottom, const HudInfo* info, bool touched, int tx, int ty);
