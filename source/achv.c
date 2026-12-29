#include "achv.h"

#include <citro2d.h>
#include <math.h>
#include <string.h>

#include "font.h"
#include "room.h"

#define POPUP_W 176
#define POPUP_H 44
#define MAX_POPUPS 4

bool g_achvPopups = true;

static struct {
	char image[24], name[48], desc[96];
	C3D_Tex tex;
	bool tried, ok;
} s_info[ACHV_COUNT];

static bool s_have[ACHV_COUNT];
static struct {
	int id;
	float x, time;
} s_popup[MAX_POPUPS];

void achvLoad(void)
{
	FILE* f = fopen("romfs:/achievements.txt", "r");
	if (!f) return;
	char line[256];
	for (int i = 0; i < ACHV_COUNT && fgets(line, sizeof(line), f);)
		if (sscanf(line, "%23[^\t]\t%47[^\t]\t%95[^\t\r\n]", s_info[i].image, s_info[i].name, s_info[i].desc) == 3) i++;
	fclose(f);
}

void achvReset(void)
{
	memset(s_have, 0, sizeof(s_have));
	memset(s_popup, 0, sizeof(s_popup));
}

void achvSave(FILE* f) { fwrite(s_have, sizeof(s_have), 1, f); }
bool achvRestore(FILE* f) { return fread(s_have, sizeof(s_have), 1, f) == 1; }

bool achvHave(int a) { return s_have[a]; }
const char* achvName(int a) { return s_info[a].name; }
const char* achvDesc(int a) { return s_info[a].desc; }

int achvCount(void)
{
	int n = 0;
	for (int i = 0; i < ACHV_COUNT; i++) n += s_have[i];
	return n;
}

void achvGive(Achievement a)
{
	if (s_have[a]) return;
	s_have[a] = true;
	if (!g_achvPopups) return;
	int slot = 0;
	for (int i = 0; i < MAX_POPUPS; i++) {
		if (s_popup[i].time <= 0) {
			slot = i;
			break;
		}
		if (s_popup[i].time < s_popup[slot].time) slot = i;
	}
	s_popup[slot].id = a;
	s_popup[slot].x = 0;
	s_popup[slot].time = 8;
}

static C3D_Tex* image(const char* name, C3D_Tex* tex, bool* tried, bool* ok)
{
	if (!*tried) {
		*tried = true;
		char path[64];
		snprintf(path, sizeof(path), "romfs:/achv/%s.t3d", name);
		*ok = textureLoad(tex, path, false);
	}
	return *ok ? tex : NULL;
}

C3D_Tex* achvImage(int a)
{
	static C3D_Tex locked;
	static bool tried, ok;
	if (!s_have[a]) return image("achvlocked", &locked, &tried, &ok);
	return image(s_info[a].image, &s_info[a].tex, &s_info[a].tried, &s_info[a].ok);
}

void achvUpdate(float dt)
{
	for (int i = 0; i < MAX_POPUPS; i++) {
		if (s_popup[i].time <= 0) continue;
		s_popup[i].time -= dt;
		float target = s_popup[i].time > 1 ? 1 : 0;
		s_popup[i].x += (target > s_popup[i].x ? 1 : -1) * fminf(dt * 2, fabsf(target - s_popup[i].x));
	}
}

void achvDrawPopup(void)
{
	static const Tex3DS_SubTexture sub = { 64, 64, 0.0f, 1.0f, 1.0f, 0.0f };
	float y = 240 - POPUP_H;
	for (int i = 0; i < MAX_POPUPS; i++) {
		if (s_popup[i].time <= 0) continue;
		float x = 400 - POPUP_W * s_popup[i].x;
		C2D_DrawRectSolid(x, y, 0.5f, POPUP_W, POPUP_H, C2D_Color32(62, 64, 70, 255));
		C2D_DrawRectSolid(x + 1, y + 1, 0.5f, POPUP_W - 2, POPUP_H - 2, C2D_Color32(10, 11, 13, 255));
		C3D_Tex* t = achvImage(s_popup[i].id);
		if (t) C2D_DrawImageAt((C2D_Image){ t, &sub }, x + 5, y + 6, 0.5f, NULL, 0.5f, 0.5f);
		fontDraw("Achievement Unlocked", x + 42, y + 7, 1, C2D_Color32(236, 172, 58, 255), 0);
		fontDraw(s_info[s_popup[i].id].name, x + 42, y + 20, 1, C2D_Color32(226, 226, 220, 255), POPUP_W - 48);
		y -= POPUP_H;
	}
}
