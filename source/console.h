#pragma once
#include <stdbool.h>

#include "world.h"

typedef struct {
	bool god, stamina, noTarget, used;
	bool resume;
} Cheats;

extern Cheats g_cheats;

#define CONSOLE_LINES 15

void consoleReset(void);
void consolePrint(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
const char* consoleLine(int i);
const char* consoleRun(World* w, const char* input);
void consoleScript(World* w);
