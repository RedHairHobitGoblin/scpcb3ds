#pragma once
#include <stdbool.h>

enum { SAVE_ANYWHERE, SAVE_ON_QUIT, SAVE_ON_SCREENS };
enum { FACTORS_EASY, FACTORS_NORMAL, FACTORS_HARD };

typedef struct {
	const char* name;
	const char* description;
	bool permaDeath, aggressive, customizable;
	int saveType, factors;
	unsigned char rgb[3];
} Difficulty;

#define DIFFICULTIES 4
extern Difficulty g_difficulties[DIFFICULTIES];
extern int g_difficultyIndex;

#define g_difficulty (g_difficulties[g_difficultyIndex])
