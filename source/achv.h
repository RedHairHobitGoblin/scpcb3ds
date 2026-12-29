#pragma once
#include <citro3d.h>
#include <stdbool.h>
#include <stdio.h>

typedef enum {
	ACHV_008, ACHV_012, ACHV_035, ACHV_049, ACHV_055, ACHV_079, ACHV_096, ACHV_106, ACHV_148, ACHV_205, ACHV_294, ACHV_372,
	ACHV_420, ACHV_427, ACHV_500, ACHV_513, ACHV_714, ACHV_789, ACHV_860, ACHV_895, ACHV_914, ACHV_939, ACHV_966, ACHV_970,
	ACHV_1025, ACHV_1048, ACHV_1123, ACHV_MAYNARD, ACHV_HARP, ACHV_SNAV, ACHV_OMNI, ACHV_CONSOLE, ACHV_TESLA, ACHV_PD,
	ACHV_1162, ACHV_1499, ACHV_KETER, ACHV_COUNT
} Achievement;

void achvLoad(void);
void achvReset(void);
void achvSave(FILE* f);
bool achvRestore(FILE* f);
void achvGive(Achievement a);
bool achvHave(int a);
int achvCount(void);
const char* achvName(int a);
const char* achvDesc(int a);
C3D_Tex* achvImage(int a);
void achvUpdate(float dt);
void achvDrawPopup(void);

extern bool g_achvPopups;
