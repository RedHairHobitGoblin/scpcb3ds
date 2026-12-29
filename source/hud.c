#include "hud.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "achv.h"
#include "console.h"
#include "audio.h"
#include "body.h"
#include "difficulty.h"
#include "font.h"
#include "fx.h"
#include "items.h"
#include "npc.h"
#include "npc173.h"
#include "player.h"
#include "room.h"
#include "use.h"
#include "wear.h"

#define W 320
#define H 240

#define COL_BG      C2D_Color32(10, 11, 13, 255)
#define COL_BG2     C2D_Color32(4, 4, 5, 255)
#define COL_PANEL   C2D_Color32(28, 29, 33, 255)
#define COL_PANEL2  C2D_Color32(17, 18, 20, 255)
#define COL_EDGE    C2D_Color32(62, 64, 70, 255)
#define COL_LIGHT   C2D_Color32(92, 95, 102, 255)
#define COL_TEXT    C2D_Color32(226, 226, 220, 255)
#define COL_DIM     C2D_Color32(128, 131, 137, 255)
#define COL_FAINT   C2D_Color32(52, 54, 58, 255)
#define COL_ACCENT  C2D_Color32(236, 172, 58, 255)
#define COL_ACCENT2 C2D_Color32(120, 82, 22, 255)
#define COL_RED     C2D_Color32(214, 58, 48, 255)
#define COL_GREEN   C2D_Color32(108, 190, 112, 255)

Hud g_hud;
Settings g_settings = { .lookSpeed = 5, .music = 10, .sfx = 10, .particles = 2, .lights = 1, .showHud = 1, .popups = 1, .intro = 1 };

static C3D_Tex s_pageTex, s_menuBack, s_endingTex, s_creditsTex, s_loadTex;
static bool s_pageOk, s_menuOk, s_endingOk, s_creditsOk, s_loadOk;
static float s_docAspect, s_docX, s_docY, s_docZoom, s_codeX, s_codeY;
static char s_code[8];
static u32 s_codeColor;
static int s_dragX = -1, s_dragY = -1;
static int s_dragSlot = -1, s_downX, s_downY;
static bool s_dragging;

static Tex3DS_SubTexture s_sub64 = { 64, 64, 0.0f, 1.0f, 1.0f, 0.0f };
static Tex3DS_SubTexture s_subPage = { 256, 256, 0.0f, 1.0f, 1.0f, 0.0f };
static const Tex3DS_SubTexture s_subOverlay = { 256, 128, 0.0f, 1.0f, 1.0f, 0.0f };
static const Tex3DS_SubTexture s_subEnding = { 240, 240, 0.0f, 1.0f, 240.0f / 256, 1.0f - 240.0f / 256 };
static const Tex3DS_SubTexture s_subBack = { 400, 240, 0.0f, 1.0f, 400.0f / 512, 1.0f - 240.0f / 256 };

static float rnd(float lo, float hi) { return lo + (hi - lo) * (rand() / (float)RAND_MAX); }
static bool blinkOn(int period, int on) { return (int)(osGetTime() % period) < on; }

void hudInit(void)
{
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);
	C2D_Prepare();
	fontInit();
	s_menuOk = textureLoad(&s_menuBack, "romfs:/menu/back.t3d", false);
	memset(&g_hud, 0, sizeof(g_hud));
	g_hud.deleteSave = -1;
	g_hud.keypadDoor = -1;
}

void hudExit(void)
{
	if (s_pageOk) C3D_TexDelete(&s_pageTex);
	fontExit();
	if (s_menuOk) C3D_TexDelete(&s_menuBack);
	if (s_endingOk) C3D_TexDelete(&s_endingTex);
	if (s_creditsOk) C3D_TexDelete(&s_creditsTex);
	if (s_loadOk) C3D_TexDelete(&s_loadTex);
	C2D_Fini();
}

void hudMessage(const char* text, float seconds)
{
	snprintf(g_hud.message, sizeof(g_hud.message), "%s", text);
	g_hud.messageTime = seconds;
}

static void loadPage(const char* path, const char* title)
{
	if (s_pageOk) C3D_TexDelete(&s_pageTex);
	snprintf(g_hud.docTitle, sizeof(g_hud.docTitle), "%s", title);
	s_docX = s_docY = 0;
	s_docZoom = 1;
	s_code[0] = 0;
	s_pageOk = textureLoad(&s_pageTex, path, false);
	if (!s_pageOk) return;
	s_subPage.width = s_pageTex.width;
	s_subPage.height = s_pageTex.height;
	uint8_t hdr[12] = { 0 };
	FILE* f = fopen(path, "rb");
	if (f) {
		fread(hdr, 1, 12, f);
		fclose(f);
	}
	int a = hdr[10] | (hdr[11] << 8);
	s_docAspect = a ? a / 1000.0f : (float)s_pageTex.height / s_pageTex.width;
}

void hudShowPage(const char* image, const char* title, const char* code, float cx, float cy, u32 codeColor)
{
	char path[64];
	snprintf(path, sizeof(path), "romfs:/docs/%s.t3d", image);
	loadPage(path, title);
	if (code) snprintf(s_code, sizeof(s_code), "%s", code);
	s_codeX = cx;
	s_codeY = cy;
	s_codeColor = codeColor;
	g_hud.mode = HUD_DOCUMENT;
}

void hudShowScreen(const char* image)
{
	char path[64];
	snprintf(path, sizeof(path), "romfs:/screens/%s.t3d", image);
	loadPage(path, "");
	g_hud.mode = HUD_SCREEN;
}

void hudUpdate(float dt)
{
	if (g_hud.messageTime > 0) g_hud.messageTime -= dt;
	if (g_hud.mode == HUD_DEAD) g_hud.deathTime += dt;
	if (g_hud.mode == HUD_ENDING) {
		if (g_hud.endingTime < 200 / 70.0f && g_hud.endingTime + dt >= 200 / 70.0f) sfxStopAll();
		g_hud.endingTime += dt;
	}
	if (g_hud.mode == HUD_CREDITS) g_hud.creditsTime += dt;
	if (g_hud.keypadDenied > 0) g_hud.keypadDenied -= dt;
}

void hudRandomSeed(void)
{
	static const char* special[13] = { "NIL", "NO", "d9341", "5CP_I73", "DONTBLINK", "CRUNCH", "die", "HTAED", "rustledjim", "larry",
	                                   "JORGE", "dirtymetal", "whatpumpkin" };
	if (rand() % 15 == 0) {
		snprintf(g_hud.seed, sizeof(g_hud.seed), "%s", special[rand() % 13]);
		return;
	}
	int n = 4 + rand() % 5;
	for (int i = 0; i < n; i++) g_hud.seed[i] = rand() % 3 == 0 ? '0' + rand() % 10 : 'a' + rand() % 26;
	g_hud.seed[n] = 0;
}

static float pixelScale(float scale) { return scale >= 0.75f ? 2.0f : 1.0f; }

static void text(const char* str, float x, float y, float scale, u32 color, float wrap)
{
	fontDraw(str, x, y, pixelScale(scale), color, wrap);
}

static void textCentered(const char* str, float cx, float y, float scale, u32 color)
{
	float s = pixelScale(scale);
	fontDraw(str, cx - fontWidth(str, s) / 2, y, s, color, 0);
}

static void frame(float x, float y, float w, float h, u32 fill, u32 edge)
{
	C2D_DrawRectSolid(x, y, 0.5f, w, h, edge);
	C2D_DrawRectSolid(x + 1, y + 1, 0.5f, w - 2, h - 2, fill);
}

static void panel(float x, float y, float w, float h)
{
	C2D_DrawRectSolid(x, y, 0.5f, w, h, COL_EDGE);
	C2D_DrawRectangle(x + 1, y + 1, 0.5f, w - 2, h - 2, COL_PANEL, COL_PANEL, COL_PANEL2, COL_PANEL2);
	C2D_DrawRectSolid(x + 1, y + 1, 0.5f, w - 2, 1, COL_LIGHT);
}

static void label(const char* str, float x, float y)
{
	C2D_DrawRectSolid(x, y + 1, 0.5f, 2, 6, COL_ACCENT);
	text(str, x + 5, y, 0.4f, COL_DIM, 0);
}

static void backdrop(void)
{
	C2D_DrawRectangle(0, 0, 0.5f, W, H, COL_BG, COL_BG, COL_BG2, COL_BG2);
	for (int y = 0; y < H; y += 3) C2D_DrawRectSolid(0, y, 0.5f, W, 1, C2D_Color32(255, 255, 255, 6));
}

static bool buttonEx(const char* str, float x, float y, float w, float h, bool touched, int tx, int ty, bool on)
{
	bool hit = touched && tx >= x && tx < x + w && ty >= y && ty < y + h;
	bool lit = hit || on;
	C2D_DrawRectSolid(x, y, 0.5f, w, h, lit ? COL_ACCENT : COL_EDGE);
	u32 top = lit ? C2D_Color32(70, 52, 20, 255) : C2D_Color32(44, 46, 51, 255);
	u32 bot = lit ? C2D_Color32(40, 30, 12, 255) : C2D_Color32(24, 25, 28, 255);
	C2D_DrawRectangle(x + 1, y + 1, 0.5f, w - 2, h - 2, top, top, bot, bot);
	C2D_DrawRectSolid(x + 1, y + 1, 0.5f, w - 2, 1, lit ? COL_ACCENT : COL_LIGHT);
	textCentered(str, x + w / 2, y + h / 2 - 4, 0.55f, lit ? COL_ACCENT : COL_TEXT);
	if (hit) sfxPlay("interact/button", 0.6f);
	return hit;
}

static bool button(const char* str, float x, float y, float w, float h, bool touched, int tx, int ty)
{
	return buttonEx(str, x, y, w, h, touched, tx, ty, false);
}

static void meter(const char* name, float x, float y, float w, float value)
{
	panel(x, y, w, 18);
	text(name, x + 5, y + 5, 0.4f, name[0] == 'B' && g_body.eyeIrritation > 0 ? COL_RED : COL_DIM, 0);
	const int blocks = 16;
	float bx = x + 52, bw = (w - 58) / blocks;
	int lit = (int)ceilf(fmaxf(0, fminf(1, value)) * blocks);
	u32 c = value < 0.2f ? COL_RED : value < 0.45f ? COL_ACCENT : COL_TEXT;
	for (int i = 0; i < blocks; i++)
		C2D_DrawRectSolid(bx + i * bw, y + 5, 0.5f, bw - 1.5f, 8, i < lit ? c : COL_FAINT);
}

static float tag(const char* str, float right, float y, u32 color)
{
	float w = fontWidth(str, 1) + 8;
	C2D_DrawRectSolid(right - w, y, 0.5f, w, 12, color);
	C2D_DrawRectSolid(right - w + 1, y + 1, 0.5f, w - 2, 10, COL_BG2);
	text(str, right - w + 4, y + 2, 0.4f, color, 0);
	return right - w - 4;
}

static void ring(float x, float y, float r, u32 c)
{
	float px = x + r, py = y;
	for (int i = 1; i <= 28; i++) {
		float a = i * 2 * (float)M_PI / 28, nx = x + cosf(a) * r, ny = y + sinf(a) * r;
		C2D_DrawLine(px, py, c, nx, ny, c, 1, 0.5f);
		px = nx;
		py = ny;
	}
}

#define NAV_X 8
#define NAV_Y 46
#define NAV_W 304
#define NAV_H 122

static void navLine(float x0, float y0, float x1, float y1, u32 c)
{
	x0 = fmaxf(NAV_X + 1, fminf(NAV_X + NAV_W - 1, x0));
	x1 = fmaxf(NAV_X + 1, fminf(NAV_X + NAV_W - 1, x1));
	y0 = fmaxf(NAV_Y + 1, fminf(NAV_Y + NAV_H - 1, y0));
	y1 = fmaxf(NAV_Y + 1, fminf(NAV_Y + NAV_H - 1, y1));
	if (fabsf(x0 - x1) + fabsf(y0 - y1) > 0.5f) C2D_DrawLine(x0, y0, c, x1, y1, c, 1.5f, 0.5f);
}

static void drawMap(const HudInfo* info)
{
	const World* w = info->world;
	const char* name = itemsName(g_items.selected);
	bool full = !strcmp(name, "s-nav 310 navigator") || !strcmp(name, "s-nav navigator ultimate");
	bool ultimate = !strcmp(name, "s-nav navigator ultimate"), basic = !strcmp(name, "s-nav navigator");
	float charge = g_items.selected >= 0 ? g_items.invState[g_items.selected] : 0;
	u32 ink = basic ? C2D_Color32(110, 24, 20, 255) : C2D_Color32(34, 38, 34, 255), red = C2D_Color32(130, 10, 10, 255);
	panel(6, 44, 308, 124);
	C2D_DrawRectSolid(NAV_X, NAV_Y, 0.5f, NAV_W, NAV_H, charge > 0 ? C2D_Color32(146, 158, 142, 255) : C2D_Color32(40, 44, 40, 255));
	if (charge <= 0) return;
	if (info->noSignal) {
		if (!blinkOn(1000, 700)) return;
		textCentered("ERROR 06", W / 2, 92, 0.8f, red);
		textCentered("LOCATION UNKNOWN", W / 2, 116, 0.4f, red);
		return;
	}
	if (!strcmp(worldRoomAt(w, info->pos), "coffin") && rnd(0, info->coffin + 15) <= 1) return;

	const float cell = 24, cx = NAV_X + NAV_W / 2.0f, cy = NAV_Y + NAV_H / 2.0f;
	float gx = info->pos[0] / 8.0f, gz = -info->pos[2] / 8.0f;
	int px = (int)floorf(gx + 0.5f), py = (int)floorf(gz + 0.5f);
	for (int y = py - 4; y <= py + 4; y++)
		for (int x = px - 7; x <= px + 7; x++) {
			if (x < 0 || y < 0 || x > MAP_SIZE || y > MAP_SIZE || !w->map.grid[x][y]) continue;
			if (!full && !w->found[w->map.grid[x][y] - 1]) continue;
			if (info->coffin <= 16 && rnd(0, 16) >= info->coffin) continue;
			float sx = cx + (x - gx) * cell, sy = cy - (y - gz) * cell, h = cell / 2;
			if (sx + h < NAV_X || sx - h > NAV_X + NAV_W || sy + h < NAV_Y || sy - h > NAV_Y + NAV_H) continue;
			bool left = x > 0 && w->map.grid[x - 1][y], right = x < MAP_SIZE && w->map.grid[x + 1][y];
			bool up = y < MAP_SIZE && w->map.grid[x][y + 1], down = y > 0 && w->map.grid[x][y - 1];
			if (!left) navLine(sx - h, sy - h, sx - h, sy + h, ink);
			if (!right) navLine(sx + h, sy - h, sx + h, sy + h, ink);
			if (!up) navLine(sx - h, sy - h, sx + h, sy - h, ink);
			if (!down) navLine(sx - h, sy + h, sx + h, sy + h, ink);
		}
	if (blinkOn(1000, 700)) {
		if (!full) text("MAP DATABASE OFFLINE", NAV_X + 5, NAV_Y + 5, 0.4f, ink, 0);
		float a = info->yaw * (float)M_PI / 180.0f;
		C2D_DrawTriangle(cx + sinf(a) * 7, cy - cosf(a) * 7, red, cx + sinf(a + 2.45f) * 5, cy - cosf(a + 2.45f) * 5, red,
		                 cx + sinf(a - 2.45f) * 5, cy - cosf(a - 2.45f) * 5, red, 0.5f);
	}
	if (ultimate && blinkOn(600, 400)) {
		static const struct {
			int type;
			const char* label;
		} seen[4] = { { -1, "SCP-173" }, { NPC_106, "SCP-106" }, { NPC_096, "SCP-096" }, { NPC_049, "SCP-049" } };
		float ly = NAV_Y + 5;
		for (int i = 0; i < 4; i++) {
			float at[3];
			if (seen[i].type < 0) npc173GetPos(at);
			else {
				const Npc* n = npcFind(seen[i].type);
				if (!n || (n->hidden && n->type == NPC_049)) continue;
				memcpy(at, n->pos, sizeof(at));
			}
			float dx = at[0] - info->pos[0], dy = at[1] - info->pos[1], dz = at[2] - info->pos[2], d = sqrtf(dx * dx + dy * dy + dz * dz);
			if (i == 0) d = ceilf(d / 8) * 8;
			if (d >= 32) continue;
			if (d * 1.5f < NAV_H / 2 - 2) ring(cx, cy, d * 1.5f, red);
			text(seen[i].label, NAV_X + 5, ly, 0.4f, red, 0);
			ly += 10;
		}
		if (!strcmp(worldRoomAt(w, info->pos), "coffin") && info->coffin < 8) {
			ring(cx, cy, rnd(6, 12), red);
			text("SCP-895", NAV_X + 5, ly, 0.4f, red, 0);
		}
	}
	if (charge <= 100) {
		int bars = (int)ceilf(charge / 10);
		for (int i = 0; i < 10; i++)
			C2D_DrawRectSolid(NAV_X + NAV_W - 56 + i * 5, NAV_Y + NAV_H - 10, 0.5f, 3, 6, i < bars ? ink : C2D_Color32(120, 130, 118, 255));
	}
}

static const char* zoneName(const HudInfo* info)
{
	switch (worldRoomZone(info->world, info->pos)) {
	case 2: return "HEAVY CONTAINMENT ZONE";
	case 3: return "ENTRANCE ZONE";
	default: return "LIGHT CONTAINMENT ZONE";
	}
}

static void header(const HudInfo* info)
{
	C2D_DrawRectangle(0, 0, 0.5f, W, 18, C2D_Color32(30, 31, 35, 255), C2D_Color32(30, 31, 35, 255), COL_BG,
	                  COL_BG);
	C2D_DrawRectSolid(0, 18, 0.5f, W, 1, COL_EDGE);
	C2D_DrawRectSolid(6, 5, 0.5f, 8, 8, COL_ACCENT);
	C2D_DrawRectSolid(8, 7, 0.5f, 4, 4, COL_BG2);
	text(zoneName(info), 18, 5, 0.4f, COL_TEXT, 0);
	float right = W - 6;
	if (g_player.injuries > 0.5f) right = tag(g_player.bloodloss > 0 ? "BLEEDING" : "INJURED", right, 3, COL_RED);
	if (info->crouch) right = tag("CROUCHING", right, 3, COL_ACCENT);
	if (g_wear.nvg) right = tag("NVG", right, 3, COL_GREEN);
	if (g_wear.infect > 20) tag("INFECTED", right, 3, COL_GREEN);
}

static HudAction drawLookPad(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	panel(PAD_X, PAD_Y, PAD_W, PAD_H);

	for (float x = PAD_X + 19; x < PAD_X + PAD_W; x += 19) C2D_DrawRectSolid(x, PAD_Y + 2, 0.5f, 1, PAD_H - 4, C2D_Color32(255, 255, 255, 10));
	for (float y = PAD_Y + 21; y < PAD_Y + PAD_H; y += 21) C2D_DrawRectSolid(PAD_X + 2, y, 0.5f, PAD_W - 4, 1, C2D_Color32(255, 255, 255, 10));
	float cx = W / 2, cy = PAD_Y + PAD_H / 2;
	C2D_DrawRectSolid(cx - 18, cy - 1, 0.5f, 12, 2, COL_ACCENT);
	C2D_DrawRectSolid(cx + 6, cy - 1, 0.5f, 12, 2, COL_ACCENT);
	C2D_DrawRectSolid(cx - 1, cy - 18, 0.5f, 2, 12, COL_ACCENT);
	C2D_DrawRectSolid(cx - 1, cy + 6, 0.5f, 2, 12, COL_ACCENT);
	textCentered("DRAG TO LOOK", cx, PAD_Y + PAD_H - 16, 0.45f, COL_DIM);
	if (button("ITEMS", PAD_X, PAD_BTN_Y, PAD_BTN_W, PAD_BTN_H, touched, tx, ty)) act.kind = ACT_LOOK_PAD;
	if (button("USE", W / 2 - PAD_BTN_W / 2, PAD_BTN_Y, PAD_BTN_W, PAD_BTN_H, touched, tx, ty)) act.kind = ACT_PAD_USE;
	button("BLINK", PAD_BLINK_X, PAD_BTN_Y, PAD_BTN_W, PAD_BTN_H, touched, tx, ty);
	return act;
}

static void slotBox(float x, float y, bool sel)
{
	C2D_DrawRectSolid(x, y, 0.5f, 56, 50, sel ? COL_ACCENT : C2D_Color32(8, 8, 9, 255));
	C2D_DrawRectangle(x + 1, y + 1, 0.5f, 54, 48, C2D_Color32(14, 14, 16, 255), C2D_Color32(14, 14, 16, 255), C2D_Color32(22, 23, 26, 255),
	                  C2D_Color32(22, 23, 26, 255));
	C2D_DrawRectSolid(x + 1, y + 48, 0.5f, 54, 1, COL_EDGE);
	if (sel) C2D_DrawRectSolid(x + 1, y + 1, 0.5f, 54, 48, C2D_Color32(236, 172, 58, 28));
}

static void itemPicture(int tpl, float x, float y)
{
	C3D_Tex* icon = itemsIcon(tpl);
	if (icon) C2D_DrawImageAt((C2D_Image){ icon, &s_sub64 }, x + 6, y + 3, 0.5f, NULL, 44.0f / 64, 44.0f / 64);
	else text(g_items.tpl[tpl].display, x + 3, y + 3, 0.35f, COL_TEXT, 50);
}

static float slotX(int i) { return 12 + (i % 5) * 60; }
static float slotY(int i) { return 61 + (i / 5) * 53; }

static int slotAt(int tx, int ty)
{
	for (int i = 0; i < INV_SLOTS; i++)
		if (tx >= slotX(i) && tx < slotX(i) + 56 && ty >= slotY(i) && ty < slotY(i) + 50) return i;
	return -1;
}

static HudAction drawInventory(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	panel(6, 44, 308, 124);
	int held = 0;
	for (int i = 0; i < INV_SLOTS; i++) held += g_items.inv[i] >= 0;
	label("INVENTORY", 12, 49);
	char count[16];
	snprintf(count, sizeof(count), "%d/%d", held, INV_SLOTS);
	text(count, 308 - fontWidth(count, 1), 49, 0.4f, COL_DIM, 0);

	static int lastX, lastY, lastTap = -1;
	static u64 lastTapTime;
	bool down = (hidKeysHeld() & KEY_TOUCH) != 0;
	if (down) {
		lastX = tx;
		lastY = ty;
	}
	if (touched) {
		s_dragSlot = slotAt(tx, ty);
		if (s_dragSlot >= 0 && g_items.inv[s_dragSlot] < 0) s_dragSlot = -1;
		s_downX = tx;
		s_downY = ty;
		s_dragging = false;
	}
	if (down && s_dragSlot >= 0 && abs(tx - s_downX) + abs(ty - s_downY) > 14) s_dragging = true;
	if (!down && s_dragSlot >= 0) {
		int over = slotAt(lastX, lastY);
		if (!s_dragging) {
			bool twice = lastTap == s_dragSlot && osGetTime() - lastTapTime < 450;
			act.kind = twice ? ACT_USE : ACT_SELECT_SLOT;
			act.arg = s_dragSlot;
			lastTap = twice ? -1 : s_dragSlot;
			lastTapTime = osGetTime();
		} else if (over >= 0 && over != s_dragSlot) {
			act.kind = ACT_MOVE;
			act.arg = s_dragSlot | (over << 8);
		}
		s_dragSlot = -1;
		s_dragging = false;
	}
	if (s_dragSlot >= 0 && g_items.inv[s_dragSlot] < 0) s_dragSlot = -1;

	for (int i = 0; i < INV_SLOTS; i++) {
		float x = slotX(i), y = slotY(i);
		int tpl = g_items.inv[i];
		slotBox(x, y, (g_items.selected == i && tpl >= 0) || (s_dragging && slotAt(lastX, lastY) == i));
		if (tpl >= 0 && !(s_dragging && s_dragSlot == i)) {
			itemPicture(tpl, x, y);
		} else if (tpl < 0) {
			char n[4];
			snprintf(n, sizeof(n), "%d", i + 1);
			text(n, x + 4, y + 3, 0.4f, COL_FAINT, 0);
		}
		if (wearIsWorn(i)) {
			C2D_DrawRectSolid(x + 28, y + 39, 0.5f, 27, 10, COL_GREEN);
			text("WORN", x + 30, y + 40, 0.4f, COL_BG2, 0);
		}
	}
	if (s_dragging && s_dragSlot >= 0) itemPicture(g_items.inv[s_dragSlot], lastX - 28, lastY - 28);
	return act;
}

static HudAction drawBox(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	panel(6, 44, 308, 124);
	label(!strcmp(itemsTemp(g_hud.boxSlot), "wallet") ? "WALLET" : "CLIPBOARD", 12, 49);
	const char* hint = "Tap an item to take it out";
	text(hint, 308 - fontWidth(hint, 1), 49, 0.4f, COL_DIM, 0);
	for (int i = 0; i < BOX_SLOTS; i++) {
		int tpl = g_items.box[g_hud.box][i].tpl;
		slotBox(slotX(i), slotY(i), false);
		if (tpl >= 0) itemPicture(tpl, slotX(i), slotY(i));
	}
	int hit = touched ? slotAt(tx, ty) : -1;
	if (hit >= 0 && g_items.box[g_hud.box][hit].tpl >= 0) {
		act.kind = ACT_TAKE;
		act.arg = hit;
	}
	return act;
}

static HudAction drawRadio(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	panel(6, 44, 308, 124);
	label(itemsSlotName(g_items.selected), 12, 49);
	float charge = g_items.selected >= 0 ? g_items.invState[g_items.selected] : 0;
	bool code = !strcmp(itemsTemp(g_items.selected), "veryfineradio");
	u32 ink = C2D_Color32(24, 34, 24, 255);
	C2D_DrawRectSolid(14, 62, 0.5f, 292, 44, charge > 0 ? C2D_Color32(140, 156, 134, 255) : C2D_Color32(38, 42, 38, 255));
	if (charge > 0) {
		char ch[16];
		snprintf(ch, sizeof(ch), "CHN %d", code ? rand() % 10 : g_use.channel + 1);
		text(ch, 20, 66, 0.8f, ink, 0);
		if (charge <= 100)
			for (int i = 0; i < 10; i++) C2D_DrawRectSolid(250 + i * 5, 68, 0.5f, 3, 10, i * 10 < charge ? ink : C2D_Color32(116, 130, 112, 255));
		int len = strlen(g_use.radioText);
		if (len) {
			char shown[48];
			int at = (int)(osGetTime() / 160 % len);
			for (int i = 0; i < 46; i++) shown[i] = code ? (i < len ? g_use.radioText[i] : ' ') : g_use.radioText[(at + i) % len];
			shown[46] = 0;
			text(shown, 20, 90, 0.4f, ink, 0);
		}
	}
	for (int i = 0; i < 5; i++) {
		char n[2] = { '1' + i, 0 };
		if (buttonEx(n, 14 + i * 59, 118, 54, 38, touched, tx, ty, !code && g_use.channel == i)) {
			act.kind = ACT_RADIO;
			act.arg = i;
		}
	}
	return act;
}

static HudAction drawGame(const HudInfo* info, bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	if (g_hud.lookPad) {
		if (g_settings.showHud) {
			meter("BLINK", 6, 2, 152, info->blink);
			meter("STAMINA", 162, 2, 152, info->stamina / 100.0f);
		}
		return drawLookPad(touched, tx, ty);
	}
	header(info);
	if (g_settings.showHud) {
		meter("BLINK", 6, 22, 152, info->blink);
		meter("STAMINA", 162, 22, 152, info->stamina / 100.0f);
	}
	if (g_hud.tab == TAB_MAP) drawMap(info);
	else if (g_hud.tab == TAB_RADIO) act = drawRadio(touched, tx, ty);
	else if (g_hud.tab == TAB_BOX) act = drawBox(touched, tx, ty);
	else act = drawInventory(touched, tx, ty);

	panel(6, 172, 308, 26);
	int sel = g_items.selected;
	if (g_hud.tab != TAB_ITEMS) {
		if (g_hud.tab == TAB_BOX) text("Drag papers and cards onto it to store them", 12, 180, 0.4f, COL_DIM, 0);
		else text(itemsSlotName(sel), 12, 180, 0.45f, COL_TEXT, 180);
	} else if (sel >= 0 && g_items.inv[sel] >= 0) {
		C2D_DrawRectSolid(12, 181, 0.5f, 6, 6, COL_ACCENT);
		text(itemsSlotName(sel), 22, 180, 0.45f, COL_TEXT, 180);
		if (buttonEx("USE", 206, 175, 50, 20, touched, tx, ty, g_use.slot == sel)) act = (HudAction){ ACT_USE, sel };
		if (buttonEx("DROP", 260, 175, 50, 20, touched, tx, ty, false)) act = (HudAction){ ACT_DROP, sel };
	} else {
		text("Tap to hold, tap twice to use, drag to combine", 12, 180, 0.4f, COL_DIM, 0);
	}

	float top = g_hud.messageTime > 0 ? fminf(202, 229 - (fontDraw(g_hud.message, 13, -400, 1, 0, 234) + 400)) : 202;
	panel(6, top, 244, 236 - top);
	if (g_hud.messageTime > 0) {
		C2D_DrawRectSolid(7, top + 1, 0.5f, 2, 234 - top, COL_ACCENT);
		u8 a = (u8)(fminf(1.0f, g_hud.messageTime) * 255);
		text(g_hud.message, 13, top + 3, 0.4f, C2D_Color32(226, 226, 220, a), 234);
	} else if (info->debug) {
		text(info->debug, 12, 206, 0.4f, COL_DIM, 234);
	} else {
		text("A USE   X BLINK   Y SPRINT", 12, 207, 0.4f, COL_DIM, 0);
		text("B CROUCH   START PAUSE", 12, 220, 0.4f, COL_DIM, 0);
	}
	bool back = g_hud.tab != TAB_ITEMS;
	if (buttonEx("LOOK", 254, 202, 60, back ? 16 : 34, touched, tx, ty, false)) act.kind = ACT_LOOK_PAD;
	if (back && buttonEx("ITEMS", 254, 220, 60, 16, touched, tx, ty, false)) g_hud.tab = TAB_ITEMS;
	return act;
}

static HudAction drawDocument(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	bool onButtons = ty >= 210 && tx >= 196;
	if (s_pageOk) {
		float pw = 312 * s_docZoom, ph = pw * s_docAspect;
		if ((hidKeysHeld() & KEY_TOUCH) && !(touched && onButtons)) {
			if (s_dragX >= 0) {
				s_docX += tx - s_dragX;
				s_docY += ty - s_dragY;
			}
			s_dragX = tx;
			s_dragY = ty;
		} else {
			s_dragX = s_dragY = -1;
		}
		float minX = fminf(0, W - 4 - pw), minY = fminf(0, 236 - ph);
		s_docX = fmaxf(minX, fminf(0, s_docX));
		s_docY = fmaxf(minY, fminf(0, s_docY));
		C2D_DrawImageAt((C2D_Image){ &s_pageTex, &s_subPage }, 4 + s_docX, 2 + s_docY, 0.5f, NULL, pw / s_subPage.width, ph / s_subPage.height);
		if (s_code[0]) {
			float s = s_docZoom > 1 ? 4 : 2;
			fontDraw(s_code, 4 + s_docX + s_codeX * pw - fontWidth(s_code, s) / 2, 2 + s_docY + s_codeY * ph - 4 * s, s, s_codeColor, 0);
		}
		if (buttonEx("ZOOM", 196, 212, 58, 24, touched, tx, ty, s_docZoom > 1)) {
			float cx = (160 - 4 - s_docX) / s_docZoom, cy = (120 - 2 - s_docY) / s_docZoom;
			s_docZoom = s_docZoom > 1 ? 1 : 2.2f;
			s_docX = 156 - cx * s_docZoom;
			s_docY = 118 - cy * s_docZoom;
		}
		if (ph > 240 && s_docZoom == 1) text("Drag to scroll", 8, 222, 0.4f, COL_DIM, 0);
	} else {
		textCentered(g_hud.docTitle, W / 2, 100, 0.6f, COL_TEXT);
	}
	if (button("CLOSE", 258, 212, 58, 24, touched, tx, ty)) act.kind = ACT_CLOSE;
	return act;
}

static HudAction drawScreen(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	if (s_pageOk) {
		float s = fminf(W / (float)s_subPage.width, 206 / (s_subPage.width * s_docAspect));
		float pw = s_subPage.width * s, ph = pw * s_docAspect;
		C2D_DrawImageAt((C2D_Image){ &s_pageTex, &s_subPage }, (W - pw) / 2, (206 - ph) / 2, 0.5f, NULL, s, ph / s_subPage.height);
	}
	if (g_difficulty.saveType == SAVE_ON_SCREENS && button("SAVE", 166, 210, 72, 26, touched, tx, ty)) act.kind = ACT_SAVE;
	if (button("CLOSE", 242, 210, 72, 26, touched, tx, ty)) act.kind = ACT_CLOSE;
	if (g_hud.messageTime > 0) text(g_hud.message, 6, 214, 0.4f, COL_TEXT, 156);
	return act;
}

static HudAction drawKeypad(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	frame(90, 6, 140, 34, COL_BG, COL_EDGE);
	if (g_hud.keypadDenied > 0) {
		if (fmodf(g_hud.keypadDenied, 1) < 0.5f) textCentered("ACCESS DENIED", W / 2, 19, 0.4f, COL_RED);
		if (g_hud.keypadDenied < 0.05f) act.kind = ACT_CLOSE;
		touched = false;
	} else {
		textCentered("ACCESS CODE:", W / 2, 10, 0.4f, COL_DIM);
		textCentered(g_hud.keypad[0] ? g_hud.keypad : "____", W / 2, 21, 0.8f, COL_TEXT);
	}
	static const char* keys = "123456789C0E";
	for (int i = 0; i < 12; i++) {
		char label[2] = { keys[i], 0 };
		float x = 90 + (i % 3) * 48, y = 46 + (i / 3) * 44;
		if (!button(label, x, y, 44, 40, touched, tx, ty)) continue;
		size_t n = strlen(g_hud.keypad);
		if (keys[i] == 'C') g_hud.keypad[0] = 0;
		else if (keys[i] == 'E') act.kind = ACT_KEYPAD_OK;
		else if (n < 4) {
			g_hud.keypad[n] = keys[i];
			g_hud.keypad[n + 1] = 0;
		}
	}
	if (button("BACK", 250, 210, 64, 24, touched, tx, ty)) act.kind = ACT_CLOSE;
	return act;
}

static bool tick(const char* str, float x, float y, int* on, bool touched, int tx, int ty)
{
	bool hit = touched && tx >= x && tx < x + 24 + fontWidth(str, 1) && ty >= y - 3 && ty < y + 17;
	frame(x, y, 14, 14, COL_BG2, *on ? COL_ACCENT : COL_EDGE);
	if (*on) C2D_DrawRectSolid(x + 4, y + 4, 0.5f, 6, 6, COL_ACCENT);
	text(str, x + 20, y + 4, 0.4f, COL_TEXT, 0);
	if (hit) {
		*on = !*on;
		sfxPlay("interact/button", 0.6f);
	}
	return hit;
}

static bool slider(const char* str, float y, int* v, int lo, int hi, bool touched, int tx, int ty)
{
	text(str, 14, y + 6, 0.4f, COL_TEXT, 0);
	int before = *v;
	if (button("-", 158, y, 26, 20, touched, tx, ty) && *v > lo) --*v;
	if (button("+", 284, y, 26, 20, touched, tx, ty) && *v < hi) ++*v;
	for (int i = 0; i < hi - lo; i++)
		C2D_DrawRectSolid(190 + i * 90.0f / (hi - lo), y + 5, 0.5f, 90.0f / (hi - lo) - 1.5f, 10, i < *v - lo ? COL_ACCENT : COL_FAINT);
	return *v != before;
}

static HudAction drawOptions(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	textCentered("OPTIONS", W / 2, 6, 0.8f, COL_ACCENT);
	panel(6, 28, 308, 176);
	bool c = slider("Music volume", 32, &g_settings.music, 0, 10, touched, tx, ty);
	c |= slider("Sound volume", 55, &g_settings.sfx, 0, 10, touched, tx, ty);
	c |= slider("Look speed", 78, &g_settings.lookSpeed, 1, 10, touched, tx, ty);
	c |= slider("Particle amount", 101, &g_settings.particles, 0, 2, touched, tx, ty);
	c |= tick("Invert look", 14, 128, &g_settings.invertY, touched, tx, ty);
	c |= tick("Room lights", 164, 128, &g_settings.lights, touched, tx, ty);
	c |= tick("Show meters", 14, 153, &g_settings.showHud, touched, tx, ty);
	c |= tick("Achievement popups", 164, 153, &g_settings.popups, touched, tx, ty);
	c |= tick("Enable console", 14, 178, &g_settings.console, touched, tx, ty);
	c |= tick("Show FPS", 164, 178, &g_settings.fps, touched, tx, ty);
	if (c) act.kind = ACT_SETTINGS;
	if (button("CONTROLS", 6, 208, 150, 28, touched, tx, ty)) g_hud.menu = MENU_CONTROLS;
	if (button("BACK", 164, 208, 150, 28, touched, tx, ty)) g_hud.menu = MENU_MAIN;
	return act;
}

static void drawControls(bool touched, int tx, int ty)
{
	textCentered("CONTROLS", W / 2, 6, 0.8f, COL_ACCENT);
	static const char* rows[][2] = {
		{ "Circle Pad", "Move" },
		{ "C-Stick", "Look (or tap LOOK and drag)" },
		{ "A / L", "Use: doors, items, buttons" },
		{ "X / R", "Blink (hold to keep eyes shut)" },
		{ "Y / D-Up", "Sprint" },
		{ "B / D-Down", "Crouch" },
		{ "Tap item", "Hold it. Tap twice to use it" },
		{ "Drag item", "Move it, or combine it" },
		{ "START", "Pause, save, options" },
	};
	panel(6, 30, 308, 168);
	for (int i = 0; i < 9; i++) {
		text(rows[i][0], 14, 38 + i * 17.5f, 0.45f, COL_ACCENT, 0);
		text(rows[i][1], 104, 38 + i * 17.5f, 0.45f, COL_TEXT, 0);
	}
	if (button("BACK", 80, 206, 160, 28, touched, tx, ty)) g_hud.menu = MENU_OPTIONS;
}

static void drawAchievements(bool touched, int tx, int ty)
{
	static int shown = -1;
	const int perPage = 12, pages = (ACHV_COUNT + perPage - 1) / perPage;
	char line[48];
	snprintf(line, sizeof(line), "ACHIEVEMENTS  %d/%d", achvCount(), ACHV_COUNT);
	textCentered(line, W / 2, 5, 0.5f, COL_ACCENT);
	for (int i = 0; i < perPage; i++) {
		int a = g_hud.achvPage * perPage + i;
		if (a >= ACHV_COUNT) break;
		float x = 10 + (i % 6) * 51, y = 18 + (i / 6) * 62;
		C2D_DrawRectSolid(x - 1, y - 1, 0.5f, 47, 47, shown == a ? COL_ACCENT : COL_EDGE);
		C3D_Tex* t = achvImage(a);
		if (t) C2D_DrawImageAt((C2D_Image){ t, &s_sub64 }, x, y, 0.5f, NULL, 45.0f / 64, 45.0f / 64);
		if (touched && tx >= x && tx < x + 45 && ty >= y && ty < y + 45) shown = a;
	}
	panel(6, 142, 308, 58);
	if (shown >= 0) {
		text(achvName(shown), 14, 150, 0.45f, achvHave(shown) ? COL_ACCENT : COL_DIM, 0);
		text(achvHave(shown) ? achvDesc(shown) : "Not unlocked yet.", 14, 166, 0.4f, COL_TEXT, 292);
	} else {
		text("Tap an achievement to read it.", 14, 166, 0.4f, COL_DIM, 0);
	}
	if (button("<", 6, 206, 50, 28, touched, tx, ty)) g_hud.achvPage = (g_hud.achvPage + pages - 1) % pages;
	if (button(">", 264, 206, 50, 28, touched, tx, ty)) g_hud.achvPage = (g_hud.achvPage + 1) % pages;
	if (button("BACK", 80, 206, 160, 28, touched, tx, ty)) g_hud.menu = MENU_MAIN;
}

static HudAction drawSaves(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	const int perPage = 4, pages = g_hud.nsaves ? (g_hud.nsaves + perPage - 1) / perPage : 1;
	if (g_hud.savePage >= pages) g_hud.savePage = pages - 1;
	textCentered("LOAD GAME", W / 2, 4, 0.8f, COL_ACCENT);
	if (g_hud.deleteSave >= 0 && g_hud.deleteSave < g_hud.nsaves) {
		panel(30, 60, 260, 100);
		textCentered("Are you sure you want to delete this save?", W / 2, 76, 0.4f, COL_TEXT);
		textCentered(g_hud.saves[g_hud.deleteSave].name, W / 2, 94, 0.4f, COL_ACCENT);
		if (button("YES", 50, 118, 100, 28, touched, tx, ty)) act = (HudAction){ ACT_DELETE, g_hud.deleteSave };
		if (button("NO", 170, 118, 100, 28, touched, tx, ty)) g_hud.deleteSave = -1;
		return act;
	}
	if (!g_hud.nsaves) textCentered("No saved games.", W / 2, 100, 0.4f, COL_DIM);
	for (int i = 0; i < perPage; i++) {
		int k = g_hud.savePage * perPage + i;
		if (k >= g_hud.nsaves) break;
		const SaveSlot* s = &g_hud.saves[k];
		float y = 25 + i * 44;
		panel(6, y, 308, 41);
		text(s->name, 14, y + 7, 0.45f, s->ok ? COL_TEXT : COL_RED, 0);
		text(s->ok ? s->when : "Made by another version", 14, y + 18, 0.4f, COL_DIM, 0);
		if (s->ok) {
			const Difficulty* d = &g_difficulties[s->difficulty];
			text(d->name, 14, y + 29, 0.4f, C2D_Color32(d->rgb[0], d->rgb[1], d->rgb[2], 255), 0);
			if (button("LOAD", 172, y + 7, 64, 27, touched, tx, ty)) act = (HudAction){ ACT_LOAD, k };
		}
		if (button("DELETE", 242, y + 7, 64, 27, touched, tx, ty)) g_hud.deleteSave = k;
	}
	if (button("<", 6, 208, 50, 28, touched, tx, ty) && g_hud.savePage > 0) g_hud.savePage--;
	if (button(">", 264, 208, 50, 28, touched, tx, ty) && g_hud.savePage < pages - 1) g_hud.savePage++;
	char page[24];
	snprintf(page, sizeof(page), "BACK  (%d/%d)", g_hud.savePage + 1, pages);
	if (button(page, 80, 208, 160, 28, touched, tx, ty)) g_hud.menu = MENU_MAIN;
	return act;
}

static HudAction drawNewGame(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	textCentered("NEW GAME", W / 2, 4, 0.8f, COL_ACCENT);
	text("Name", 10, 32, 0.4f, COL_DIM, 0);
	if (button(g_hud.saveName[0] ? g_hud.saveName : "untitled", 70, 25, 116, 22, touched, tx, ty)) act.kind = ACT_EDIT_NAME;
	text("Map seed", 10, 58, 0.4f, COL_DIM, 0);
	if (button(g_hud.seed[0] ? g_hud.seed : "-", 70, 51, 116, 22, touched, tx, ty)) act.kind = ACT_EDIT_SEED;
	if (tick("Intro sequence", 196, 29, &g_settings.intro, touched, tx, ty)) act.kind = ACT_SETTINGS;
	if (button("RANDOM SEED", 194, 51, 120, 22, touched, tx, ty)) hudRandomSeed();

	for (int i = 0; i < DIFFICULTIES; i++) {
		const Difficulty* d = &g_difficulties[i];
		float x = 6 + i * 78;
		if (buttonEx("", x, 78, 74, 24, touched, tx, ty, g_difficultyIndex == i)) g_difficultyIndex = i;
		textCentered(d->name, x + 37, 86, 0.4f, C2D_Color32(d->rgb[0], d->rgb[1], d->rgb[2], 255));
	}
	panel(6, 106, 308, 92);
	Difficulty* d = &g_difficulty;
	if (d->customizable) {
		int perma = d->permaDeath, any = d->saveType == SAVE_ANYWHERE && !d->permaDeath, mean = d->aggressive;
		tick("Permadeath", 14, 114, &perma, touched, tx, ty);
		if (tick("Save anywhere", 14, 136, &any, touched, tx, ty) && perma) any = 0;
		tick("Aggressive NPCs", 14, 158, &mean, touched, tx, ty);
		d->permaDeath = perma;
		d->aggressive = mean;
		d->saveType = any && !perma ? SAVE_ANYWHERE : SAVE_ON_SCREENS;
		static const char* factors[3] = { "Easy", "Normal", "Hard" };
		text("Other factors", 170, 116, 0.4f, COL_TEXT, 0);
		if (button(factors[d->factors], 170, 130, 130, 26, touched, tx, ty)) d->factors = (d->factors + 1) % 3;
	} else {
		text(d->description, 14, 114, 0.4f, COL_TEXT, 292);
	}
	if (button("BACK", 6, 204, 100, 32, touched, tx, ty)) g_hud.menu = MENU_MAIN;
	if (buttonEx("START", 114, 204, 200, 32, touched, tx, ty, true) && touched && tx >= 114 && ty >= 204) act.kind = ACT_NEW_GAME;
	return act;
}

static HudAction drawTitle(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	switch (g_hud.menu) {
	case MENU_NEW: return drawNewGame(touched, tx, ty);
	case MENU_LOAD: return drawSaves(touched, tx, ty);
	case MENU_OPTIONS: return drawOptions(touched, tx, ty);
	case MENU_CONTROLS: drawControls(touched, tx, ty); return act;
	default: break;
	}
	label("MAIN MENU", 80, 8);
	if (button("NEW GAME", 80, 22, 160, 36, touched, tx, ty)) {
		g_hud.menu = MENU_NEW;
		hudRandomSeed();
	}
	if (button("LOAD GAME", 80, 64, 160, 36, touched, tx, ty)) g_hud.menu = MENU_LOAD;
	if (button("OPTIONS", 80, 106, 160, 36, touched, tx, ty)) g_hud.menu = MENU_OPTIONS;
	if (button("CREDITS", 80, 148, 76, 32, touched, tx, ty)) act.kind = ACT_CREDITS;
	if (button("QUIT", 164, 148, 76, 32, touched, tx, ty)) act.kind = ACT_QUIT;
	text("Based on SCP - Containment Breach by Regalis and contributors, and the SCP Foundation "
	     "(scp-wiki.net). CC BY-SA 3.0.", 12, 196, 0.4f, COL_DIM, 296);
	return act;
}

void begin2D(C3D_RenderTarget* target)
{
	for (int i = 0; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_CullFace(GPU_CULL_NONE);
	C2D_Prepare();
	C2D_SceneBegin(target);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
}

void hudStartEnding(const char* code)
{
	if (!s_endingOk) s_endingOk = textureLoad(&s_endingTex, "romfs:/menu/ending.t3d", false);
	snprintf(g_hud.ending, sizeof(g_hud.ending), "%s", code);
	g_hud.endingTime = 0;
	g_hud.menu = MENU_MAIN;
	g_hud.mode = HUD_ENDING;
}

void hudDrawEndingTop(C3D_RenderTarget* top)
{
	begin2D(top);
	float t = g_hud.endingTime * 70;
	bool white = !strcmp(g_hud.ending, "A1") || !strcmp(g_hud.ending, "B2");
	u8 v = white ? (u8)fmaxf(255 - t * 2.8f, 0) : 0;
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(v, v, v, 255));
	if (t > 200 && s_endingOk && (t > 700 || 1 + rand() % 150 < fminf(t - 200, 155)))
		C2D_DrawImageAt((C2D_Image){ &s_endingTex, &s_subEnding }, 80, 0, 0.5f, NULL, 1, 1);
}

static HudAction drawEnding(const HudInfo* info, bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	if (g_hud.menu == MENU_ACHIEVEMENTS) {
		drawAchievements(touched, tx, ty);
		return act;
	}
	if (g_hud.endingTime < 1000 / 70.0f) return act;
	textCentered("THE END", W / 2, 14, 0.9f, COL_TEXT);
	int scps = 1, rooms = 0, docs = 0, docsFound = 0;
	for (int i = 0; i <= 24; i++) scps += achvHave(i);
	for (int i = 0; i < info->world->map.nrooms; i++) rooms += info->world->found[i];
	for (int i = 0; i < g_items.ntpl; i++) {
		if (strcmp(g_items.tpl[i].tempname, "paper")) continue;
		docs++;
		docsFound += g_items.tpl[i].found;
	}
	panel(20, 44, 280, 100);
	char line[64];
	snprintf(line, sizeof(line), "SCPs encountered: %d", scps);
	text(line, 32, 54, 0.45f, COL_TEXT, 0);
	snprintf(line, sizeof(line), "Achievements unlocked: %d/%d", achvCount(), ACHV_COUNT);
	text(line, 32, 71, 0.45f, COL_TEXT, 0);
	snprintf(line, sizeof(line), "Rooms found: %d/%d", rooms, info->world->map.nrooms);
	text(line, 32, 88, 0.45f, COL_TEXT, 0);
	snprintf(line, sizeof(line), "Documents discovered: %d/%d", docsFound, docs);
	text(line, 32, 105, 0.45f, COL_TEXT, 0);
	snprintf(line, sizeof(line), "Items refined in SCP-914: %d", g_hud.refined);
	text(line, 32, 122, 0.45f, COL_TEXT, 0);
	if (button("ACHIEVEMENTS", 80, 154, 160, 34, touched, tx, ty)) g_hud.menu = MENU_ACHIEVEMENTS;
	if (button("MAIN MENU", 80, 196, 160, 34, touched, tx, ty)) act.kind = ACT_CREDITS;
	return act;
}

static char* s_credits;
static int s_creditLines;

void hudDrawCreditsTop(C3D_RenderTarget* top)
{
	begin2D(top);
	if (!s_credits) {
		s_creditsOk = textureLoad(&s_creditsTex, "romfs:/menu/credits.t3d", false);
		FILE* f = fopen("romfs:/credits.txt", "rb");
		s_credits = calloc(1, 16384);
		if (f && s_credits) fread(s_credits, 1, 16383, f);
		if (f) fclose(f);
		for (const char* p = s_credits; p && *p; p++) s_creditLines += *p == '\n';
	}
	C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 255));
	if (s_creditsOk && rand() % 300) C2D_DrawImageAt((C2D_Image){ &s_creditsTex, &s_subEnding }, 80, 0, 0.5f, NULL, 1, 1);
	float y = 250 - g_hud.creditsTime * 22;
	bool stay = false;
	float end = 100;
	for (const char* p = s_credits; p && *p;) {
		const char* e = strchr(p, '\n');
		int n = e ? (int)(e - p) : (int)strlen(p);
		char line[96];
		snprintf(line, sizeof(line), "%.*s", n > 95 ? 95 : n, p);
		line[strcspn(line, "\r")] = 0;
		if (line[0] == '/') stay = true;
		if (!stay) {
			bool title = line[0] == '*';
			if (y > -20 && y < 240) textCentered(line + title, 200, y, title ? 0.8f : 0.4f, title ? COL_ACCENT : COL_TEXT);
			y += title ? 22 : 12;
		} else if (y < 0) {
			float k = fminf(1, -y / 40);
			textCentered(line + (line[0] == '/'), 200, end, 0.4f, C2D_Color32(226, 226, 220, (u8)(k * 255)));
			end += 14;
		}
		p = e ? e + 1 : p + n;
	}
}

static HudAction drawCredits(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	textCentered("CREDITS", W / 2, 60, 0.9f, COL_ACCENT);
	if (button("MAIN MENU", 80, 120, 160, 40, touched, tx, ty)) act.kind = ACT_MAIN_MENU;
	return act;
}

static HudAction drawPause(const HudInfo* info, bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	switch (g_hud.menu) {
	case MENU_OPTIONS: return drawOptions(touched, tx, ty);
	case MENU_CONTROLS: drawControls(touched, tx, ty); return act;
	case MENU_ACHIEVEMENTS: drawAchievements(touched, tx, ty); return act;
	case MENU_LOAD: return drawSaves(touched, tx, ty);
	case MENU_CONSOLE:
		for (int i = 0; i < CONSOLE_LINES; i++) text(consoleLine(i), 6, 4 + i * 13, 0.38f, consoleLine(i)[0] == '>' ? COL_ACCENT : COL_TEXT, 0);
		if (button("TYPE COMMAND", 84, 206, 152, 30, touched, tx, ty)) act.kind = ACT_CONSOLE;
		if (button("BACK", 6, 206, 72, 30, touched, tx, ty)) g_hud.menu = MENU_MAIN;
		return act;
	default: break;
	}
	textCentered("PAUSED", W / 2, 6, 0.9f, COL_ACCENT);
	char line[80];
	snprintf(line, sizeof(line), "%s   Save: %s   Seed: %s", g_difficulty.name, g_hud.saveName, g_hud.seed);
	textCentered(line, W / 2, 28, 0.4f, COL_DIM);
	float y = 42;
	if (button("RESUME", 80, y, 160, 27, touched, tx, ty)) act.kind = ACT_RESUME;
	if (g_difficulty.saveType == SAVE_ANYWHERE && button("SAVE", 80, y += 31, 78, 27, touched, tx, ty)) act.kind = ACT_SAVE;
	if (g_difficulty.saveType != SAVE_ANYWHERE) y += 31;
	if (!g_difficulty.permaDeath && g_hud.nsaves &&
	    button("LOAD", g_difficulty.saveType == SAVE_ANYWHERE ? 162 : 80, y, g_difficulty.saveType == SAVE_ANYWHERE ? 78 : 160, 27, touched, tx, ty))
		g_hud.menu = MENU_LOAD;
	if (button("ACHIEVEMENTS", 80, y += 31, 160, 27, touched, tx, ty)) g_hud.menu = MENU_ACHIEVEMENTS;
	if (button("OPTIONS", 80, y += 31, 160, 27, touched, tx, ty)) g_hud.menu = MENU_OPTIONS;
	if (g_settings.console && button("CONSOLE", 80, y += 31, 160, 27, touched, tx, ty)) g_hud.menu = MENU_CONSOLE;
	if (button(g_difficulty.saveType == SAVE_ON_QUIT && g_hud.canSave ? "SAVE & QUIT TO MENU" : "QUIT TO MENU", 80, y += 31, 160, 27, touched, tx, ty)) act.kind = ACT_MAIN_MENU;
	if (g_hud.messageTime > 0) textCentered(g_hud.message, W / 2, 230, 0.4f, COL_TEXT);
	(void)info;
	return act;
}

static HudAction drawDead(bool touched, int tx, int ty)
{
	HudAction act = { ACT_NONE, 0 };
	if (g_hud.menu == MENU_LOAD) return drawSaves(touched, tx, ty);
	textCentered("YOU DIED", W / 2, 12, 1.0f, COL_RED);
	if (g_hud.deathMessage[0]) {
		panel(6, 38, 308, 156);
		label("INCIDENT REPORT", 12, 44);
		text(g_hud.deathMessage, 12, 57, 0.4f, COL_TEXT, 296);
	}
	if (g_hud.deathTime > 2.0f) {
		bool can = !g_difficulty.permaDeath && g_hud.nsaves > 0;
		if (can && button("LOAD GAME", 10, 200, 146, 32, touched, tx, ty)) g_hud.menu = MENU_LOAD;
		if (button("MAIN MENU", can ? 164 : 80, 200, can ? 146 : 160, 32, touched, tx, ty)) act.kind = ACT_MAIN_MENU;
	}
	return act;
}

static void overlay(const char* key, FxBlend blend, u32 tint, bool tinted)
{
	C3D_Tex* t = fxTexture(key);
	if (!t) return;
	C2D_Flush();
	if (blend == FX_MULTIPLY) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_DST_COLOR, GPU_ZERO, GPU_ZERO, GPU_ONE);
	else if (blend == FX_ADD) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_ZERO, GPU_ONE);
	C2D_ImageTint it;
	C2D_PlainImageTint(&it, tint, 1.0f);
	if (tinted) C2D_SetTintMode(C2D_TintMult);
	C2D_DrawImageAt((C2D_Image){ t, &s_subOverlay }, 0, 0, 0.5f, tinted ? &it : NULL, 400.0f / 256, 240.0f / 128);
	C2D_Flush();
	C2D_SetTintMode(C2D_TintSolid);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

static float wrap180(float a) { return a - 360 * floorf((a + 180) / 360); }

static void gogglesHud(const HudInfo* info)
{
	if (g_wear.nvg != NVG_GREEN && g_wear.nvg != NVG_SUPER) return;
	bool blue = g_wear.nvg == NVG_SUPER;
	bool low = info->nvgBattery <= 100;
	if (blue) {
		float refresh = g_use.nvgRefresh;
		textCentered("REFRESHING DATA IN", 200, low ? 18 : 6, 0.4f, 0xFFFFFFFF);
		char t[16];
		snprintf(t, sizeof(t), "%.1f SECONDS", fmaxf(refresh / 60, 0));
		textCentered(t, 200, low ? 29 : 17, 0.4f, 0xFFFFFFFF);
		static struct {
			float pos[3];
			char name[16];
		} seen[MAX_NPCS + 1];
		static int nseen;
		if (refresh <= 0) {
			nseen = 0;
			npc173GetPos(seen[nseen].pos);
			snprintf(seen[nseen++].name, 16, "SCP-173");
			for (int i = 0; i < MAX_NPCS; i++) {
				const Npc* n = npcGet(i);
				const char* name = n ? npcGogglesName(n) : "";
				if (!name[0]) continue;
				memcpy(seen[nseen].pos, n->pos, sizeof(seen[nseen].pos));
				snprintf(seen[nseen++].name, 16, "%s", name);
			}
		} else {
			for (int i = 0; i < nseen; i++) {
				float d[3] = { seen[i].pos[0] - info->eye[0], seen[i].pos[1] + 0.4f - info->eye[1], seen[i].pos[2] - info->eye[2] };
				float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
				if (dist >= 23.5f) continue;
				float yaw = wrap180(atan2f(d[0], -d[2]) * 180 / (float)M_PI - info->yaw);
				float pitch = wrap180(atan2f(d[1], sqrtf(d[0] * d[0] + d[2] * d[2])) * 180 / (float)M_PI - info->pitch);
				float x = 200 + (fabsf(yaw) > 90 ? copysignf(1, yaw) : sinf(yaw * (float)M_PI / 180)) * 180;
				float y = 120 - sinf(fmaxf(-90, fminf(90, pitch)) * (float)M_PI / 180) * 110;
				textCentered(seen[i].name, x, y, 0.4f, 0xFFFFFFFF);
				snprintf(t, sizeof(t), "%.1f m", dist);
				textCentered(t, x, y + 10, 0.4f, 0xFFFFFFFF);
			}
		}
	}
	int bars = (info->nvgBattery + 50) / 100;
	for (int k = 0; k <= 10; k++) {
		u8 v = k <= bars ? 255 : 55;
		C2D_DrawRectSolid(14, 120 - k * 7, 0.5f, 18, 4, blue ? C2D_Color32(0, 0, v, 255) : C2D_Color32(0, v, 0, 255));
	}
	if (low && blinkOn(800, 400)) textCentered("WARNING: LOW BATTERY", 200, 6, 0.4f, C2D_Color32(255, 0, 0, 255));
}

void hudDrawTop(C3D_RenderTarget* top, const HudInfo* info)
{
	begin2D(top);
	bool open = g_player.blinkTimer < -16 || g_player.blinkTimer > -6;
	if (g_use.nvgDead) C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, 255));
	if (g_wear.nvg) {
		static const u32 tint[4] = { 0, 0xFF00FF00, 0xFFFF6400, 0xFF0000FF };
		overlay("nvg", FX_MULTIPLY, tint[g_wear.nvg], true);
	}
	if (g_wear.gasMask || g_wear.hazmat || g_wear.mask1499) overlay("gasmask", FX_MULTIPLY, 0, false);
	if (g_wear.infect > 0) {
		float t = (float)(osGetTime() % 100000), wave = sinf(t / 8 * (float)M_PI / 180) + 2;
		float a = g_wear.infect < 93 ? fminf(powf(g_wear.infect * 0.2f, 2) / 1000, 0.5f) * wave : 0.5f * wave;
		overlay("infect", FX_ADD, C2D_Color32(255, 255, 255, (u8)(fminf(a, 1) * 255)), true);
	}
	if (open && !g_player.dead) gogglesHud(info);
	C3D_Tex* hand = info->hand ? fxTexture(info->hand) : NULL;
	if (hand) {
		float x = 200, y = 120;
		if (info->handAt) {
			float d[3] = { info->handAt[0] - info->eye[0], info->handAt[1] - info->eye[1], info->handAt[2] - info->eye[2] };
			float yaw = wrap180(atan2f(d[0], -d[2]) * 180 / (float)M_PI - info->yaw);
			float pitch = atan2f(d[1], sqrtf(d[0] * d[0] + d[2] * d[2])) * 180 / (float)M_PI - info->pitch;
			x += sinf(fmaxf(-90, fminf(90, yaw)) * (float)M_PI / 180) * 400 / 3;
			y -= sinf(fmaxf(-90, fminf(90, pitch)) * (float)M_PI / 180) * 240 / 3;
		}
		static const Tex3DS_SubTexture whole = { 64, 64, 0.0f, 1.0f, 1.0f, 0.0f };
		C2D_DrawImageAt((C2D_Image){ hand, &whole }, x - 16, y - 16, 0.5f, NULL, 0.5f, 0.5f);
	}
	if (info->arrow) {
		static const float dir[3][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 } };
		const float *d = dir[info->arrow - 1], x = 200 + d[0] * 34, y = 120 + d[1] * 34;
		u32 white = C2D_Color32(255, 255, 255, 255);
		frame(x - 16, y - 16, 32, 32, C2D_Color32(0, 0, 0, 255), white);
		C2D_DrawTriangle(x + d[0] * 7, y + d[1] * 7, white, x - d[0] * 5 + d[1] * 7, y - d[1] * 5 + d[0] * 7, white,
		                 x - d[0] * 5 - d[1] * 7, y - d[1] * 5 - d[0] * 7, white, 0.5f);
	}
	if (info->eyelid > 0.001f) {
		float k = fminf(info->eyelid, 1.0f);
		float lid = k * 132.0f, soft = 26.0f;
		u32 black = C2D_Color32(0, 0, 0, 255), clear = C2D_Color32(0, 0, 0, 0);
		C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, (u8)(k * 90)));
		C2D_DrawRectSolid(0, 0, 0.5f, 400, lid - soft > 0 ? lid - soft : 0, black);
		C2D_DrawRectangle(0, fmaxf(0, lid - soft), 0.5f, 400, soft, black, black, clear, clear);
		C2D_DrawRectSolid(0, 240 - fmaxf(0, lid - soft), 0.5f, 400, fmaxf(0, lid - soft), black);
		C2D_DrawRectangle(0, 240 - lid, 0.5f, 400, soft, clear, clear, black, black);
	}
	if (info->dark > 0.001f) C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(0, 0, 0, (u8)(fminf(info->dark, 1.0f) * 255)));
	if (info->flash > 0.001f) C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, C2D_Color32(255, 255, 255, (u8)(fminf(info->flash, 1.0f) * 255)));
	if (info->face) {
		C3D_Tex* t = fxTexture(info->face);
		static Tex3DS_SubTexture sub = { 0, 0, 0.0f, 1.0f, 1.0f, 0.0f };
		if (t) {
			sub.width = t->width;
			sub.height = t->height;
			C2D_DrawImageAt((C2D_Image){ t, &sub }, 80 + rnd(-12, 12), rnd(-4, 4), 0.5f, NULL, 240.0f / t->width, 240.0f / t->height);
		}
	}
	float progress = useProgress();
	if (progress >= 0 && !g_player.dead) {
		itemPicture(g_items.inv[g_use.slot], 172, 96);
		frame(125, 160, 150, 12, C2D_Color32(0, 0, 0, 200), 0xFFFFFFFF);
		for (int i = 0; i < (int)(progress * 20); i++) C2D_DrawRectSolid(128 + i * 7.25f, 163, 0.5f, 5.5f, 6, COL_TEXT);
	}
	if (g_hud.mode == HUD_GAME && g_hud.lookPad && g_hud.messageTime > 0) {
		float x = 200 - fminf(fontWidth(g_hud.message, 1), 380) / 2;
		text(g_hud.message, x + 1, 205, 0.4f, C2D_Color32(0, 0, 0, 255), 380);
		text(g_hud.message, x, 204, 0.4f, COL_TEXT, 380);
	}
	if (g_settings.fps) {
		char fps[16];
		snprintf(fps, sizeof(fps), "FPS: %d", (int)(info->fps + 0.5f));
		text(fps, 6, 6, 0.4f, COL_TEXT, 0);
	}
	achvDrawPopup();
}

static const struct {
	const char* str;
	int weight;
} s_flicker[] = {
	{ "DON'T BLINK", 3 }, { "Secure. Contain. Protect.", 2 }, { "You want happy endings? Fuck you.", 3 },
	{ "Sometimes we would have had time to scream.", 3 }, { "NIL", 2 }, { "NO", 1 }, { "black white black white black white gray", 1 },
	{ "Stone does not care", 1 }, { "9341", 1 }, { "It controls the doors", 1 }, { "e8m106]af173o+079m895w914", 1 },
	{ "It has taken over everything", 1 }, { "The spiral is growing", 1 },
	{ "\"Some kind of gestalt effect due to massive reality damage.\"", 1 },
};

void hudDrawTitleTop(C3D_RenderTarget* top)
{
	begin2D(top);
	if (s_menuOk) C2D_DrawImageAt((C2D_Image){ &s_menuBack, &s_subBack }, 0, 0, 0.5f, NULL, 1, 1);
	static u64 next, until;
	static const char* str = "";
	static float x, y;
	u64 now = osGetTime();
	if (now >= next) {
		next = now + 10000 + rand() % 1500;
		until = now + 150 + rand() % 350;
		int pick = rand() % 22;
		for (size_t i = 0; i < sizeof(s_flicker) / sizeof(s_flicker[0]); i++)
			if ((pick -= s_flicker[i].weight) < 0) {
				str = s_flicker[i].str;
				break;
			}
		x = rnd(60, 390 - fontWidth(str, 1));
		if (x < 4) x = 4;
		y = rnd(80, 190);
	}
	if (now < until) text(str, x + rnd(-2, 2), y + rnd(-2, 2), 0.4f, C2D_Color32(90, 90, 90, 255), 392 - x);
}

static struct {
	char title[48];
	char text[5][520];
	int ntext;
	float aspect;
	bool cwm;
} s_loading;

void hudStartLoading(void)
{
	static char line[4096];
	FILE* f = fopen("romfs:/loading.txt", "r");
	if (!f) return;
	int n = 0;
	while (fgets(line, sizeof(line), f)) n++;
	rewind(f);
	int pick = n ? rand() % n : 0;
	while (fgets(line, sizeof(line), f) && pick-- > 0) {}
	fclose(f);
	memset(&s_loading, 0, sizeof(s_loading));
	line[strcspn(line, "\r\n")] = 0;
	char* field = line;
	char key[24] = "";
	for (int i = 0; field; i++) {
		char* tab = strchr(field, '\t');
		if (tab) *tab = 0;
		if (i == 0) snprintf(key, sizeof(key), "%s", field);
		else if (i == 1) s_loading.aspect = atoi(field) / 1000.0f;
		else if (i == 2) snprintf(s_loading.title, sizeof(s_loading.title), "%s", field);
		else if (s_loading.ntext < 5) snprintf(s_loading.text[s_loading.ntext++], sizeof(s_loading.text[0]), "%s", field);
		field = tab ? tab + 1 : NULL;
	}
	if (s_loadOk) C3D_TexDelete(&s_loadTex);
	char path[64];
	snprintf(path, sizeof(path), "romfs:/loading/%s.t3d", key);
	s_loadOk = textureLoad(&s_loadTex, path, false);
	if (!strcmp(key, "cwm")) {
		static const char* cwm[] = { "A very fine radio might prove to be useful.", "ThIS PLaCE WiLL BUrN", "You cannot control it.",
			"eof9nsd3jue4iwe1fgj", "YOU NEED TO TRUST IT", "Look my friend in the eye when you address him, isn't that the way of the gentleman?",
			"Jorge has been expecting you.", "Make her a member of the midnight crew.",
			"oncluded that coming here was a mistake. We have to turn back.", "This alloy contains the essence of my life." };
		time_t now = time(NULL);
		if (rand() % 5) snprintf(s_loading.text[0], sizeof(s_loading.text[0]), "%s", cwm[rand() % 10]);
		else strftime(s_loading.text[0], sizeof(s_loading.text[0]), rand() % 2 ? "It will happen on %d %b %Y." : "%H:%M:%S", localtime(&now));
		s_loading.ntext = 1;
		s_loading.cwm = true;
		sfxPlay("scp/990/cwm1", 1.0f);
	}
}

void hudDrawLoading(C3D_RenderTarget* top, C3D_RenderTarget* bottom, float percent)
{
	static float last;
	if (percent >= 100 && last < 100 && s_loading.cwm) sfxPlay("scp/990/cwm2", 1.0f);
	last = percent;
	C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
	begin2D(top);
	if (s_loadOk) {
		Tex3DS_SubTexture sub = { s_loadTex.width, s_loadTex.height, 0.0f, 1.0f, 1.0f, 0.0f };
		float h = 240, w = s_loading.aspect > 0 ? h / s_loading.aspect : h;
		if (w > 400) {
			w = 400;
			h = w * s_loading.aspect;
		}
		C2D_DrawImageAt((C2D_Image){ &s_loadTex, &sub }, 200 - w / 2, 120 - h / 2, 0.5f, NULL, w / sub.width, h / sub.height);
	}
	C2D_TargetClear(bottom, COL_BG);
	C2D_SceneBegin(bottom);
	backdrop();
	textCentered(s_loading.title, W / 2, 34, 0.8f, COL_ACCENT);
	int i = (int)(percent / 100 * s_loading.ntext);
	if (i >= s_loading.ntext) i = s_loading.ntext - 1;
	if (i >= 0) text(s_loading.text[i], 16, 62, 0.4f, COL_TEXT, 288);
	frame(60, 176, 200, 14, COL_BG2, COL_LIGHT);
	for (int k = 0; k < (int)(percent / 5); k++) C2D_DrawRectSolid(63 + k * 9.75f, 179, 0.5f, 8, 8, COL_TEXT);
	char line[32];
	snprintf(line, sizeof(line), "LOADING - %d %%", (int)percent);
	textCentered(percent < 100 ? line : "PRESS ANY KEY TO CONTINUE", W / 2, 200, 0.4f, COL_TEXT);
}

HudAction hudDrawBottom(C3D_RenderTarget* bottom, const HudInfo* info, bool touched, int tx, int ty)
{
	C2D_TargetClear(bottom, COL_BG);
	C2D_SceneBegin(bottom);
	if (g_hud.mode != HUD_DOCUMENT) backdrop();
	HudMenu menu = g_hud.menu;
	HudAction act;
	switch (g_hud.mode) {
	case HUD_TITLE: act = drawTitle(touched, tx, ty); break;
	case HUD_ENDING: act = drawEnding(info, touched, tx, ty); break;
	case HUD_CREDITS: act = drawCredits(touched, tx, ty); break;
	case HUD_DOCUMENT: act = drawDocument(touched, tx, ty); break;
	case HUD_SCREEN: act = drawScreen(touched, tx, ty); break;
	case HUD_KEYPAD: act = drawKeypad(touched, tx, ty); break;
	case HUD_PAUSE: act = drawPause(info, touched, tx, ty); break;
	case HUD_DEAD: act = drawDead(touched, tx, ty); break;
	default: act = drawGame(info, touched, tx, ty); break;
	}
	if (menu != g_hud.menu) act.kind = ACT_NONE;
	return act;
}
