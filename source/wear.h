#pragma once
#include <stdbool.h>

enum { W_GASMASK, W_HAZMAT, W_VEST, W_714, W_NVG, W_427, W_1499, W_COUNT };
enum { NVG_GREEN = 1, NVG_SUPER = 2, NVG_FINE = 3 };

typedef struct {
	int gasMask;
	int mask1499;
	int hazmat;
	int vest;
	bool ring714;
	int nvg;
	bool locket427;
	float timer427;
	float staminaEffect, staminaEffectTime;
	float healTimer;
	float infect;
	int slot[W_COUNT];
} Wear;

extern Wear g_wear;

void wearReset(void);
bool wearIsWorn(int slot);
void wearClearSlot(int slot);
void wearMoveSlot(int a, int b);
void wearSet(int kind, int slot, int level);
bool wearFiltered(void);
