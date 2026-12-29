#pragma once
#include <stdbool.h>
#include <stdio.h>

#include "world.h"

typedef struct {
	int slot;
	int channel;
	int radio[9];
	bool heardMtf[7], heardChatter[10];
	int chan[7];
	float codeTimer;
	int codeBeep, codeDigit;
	char radioText[120];
	bool nvgDead;
	float nvgRefresh;
	float hideDrop;
	bool enterPocket;
	int mode1025;
} Use;

extern Use g_use;

void useReset(void);
void useSave(FILE* f);
bool useRestore(FILE* f);

void usePickUp(World* w, int item);
void useDrop(World* w, int slot);
void useSlot(World* w, int slot);
void useCancel(void);
void useMove(int from, int to);
void useTakeOut(int box, int k);
float useProgress(void);
void useUpdate(World* w, float dt);
bool useTakePocketDimension(void);
int useBattery(const char* tempname);
void useRadioChannel(int channel);
void useRadioVoice(const char* name);
