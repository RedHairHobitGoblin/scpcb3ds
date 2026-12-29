#include "wear.h"

#include <string.h>

Wear g_wear;

void wearReset(void)
{
	memset(&g_wear, 0, sizeof(g_wear));
	g_wear.staminaEffect = 1.0f;
	for (int i = 0; i < W_COUNT; i++) g_wear.slot[i] = -1;
}

bool wearIsWorn(int slot)
{
	for (int i = 0; i < W_COUNT; i++)
		if (g_wear.slot[i] == slot) return true;
	return false;
}

void wearSet(int kind, int slot, int level)
{
	g_wear.slot[kind] = level ? slot : -1;
	switch (kind) {
	case W_GASMASK: g_wear.gasMask = level; break;
	case W_HAZMAT: g_wear.hazmat = level; break;
	case W_VEST: g_wear.vest = level; break;
	case W_714: g_wear.ring714 = level != 0; break;
	case W_NVG: g_wear.nvg = level; break;
	case W_427: g_wear.locket427 = level != 0; break;
	case W_1499: g_wear.mask1499 = level; break;
	}
}

void wearClearSlot(int slot)
{
	for (int i = 0; i < W_COUNT; i++)
		if (g_wear.slot[i] == slot) wearSet(i, -1, 0);
}

void wearMoveSlot(int a, int b)
{
	for (int i = 0; i < W_COUNT; i++)
		if (g_wear.slot[i] == a) g_wear.slot[i] = b;
		else if (g_wear.slot[i] == b) g_wear.slot[i] = a;
}

bool wearFiltered(void) { return g_wear.gasMask >= 3 || g_wear.hazmat >= 3 || g_wear.ring714; }
